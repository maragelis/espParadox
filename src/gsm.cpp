#include "gsm.h"

#include <time.h>

#include "alarmlock.h"
#include "events.h"
#include "settings.h"
#include "sim800.h"
#include "zones.h"

namespace {

paradox::Panel* panel = nullptr;
Sim800 modem;
bool started = false;
std::deque<std::string> numbers;

constexpr uint32_t kRepeatMs = 5UL * 60 * 1000;       // same alert not repeated within 5 min
constexpr int kMaxAlertsPerHour = 30;                 // all alerts except alarms (SMS cost)
constexpr uint32_t kHourMs = 3600UL * 1000;
constexpr int kMaxWrongPins = 5;                      // then SMS control is locked for an hour
constexpr long kMaxCommandAgeSec = 10 * 60;           // ignore arm / disarm texts delivered late
constexpr uint32_t kConfirmMs = 25000;

// ---- alerts ------------------------------------------------------------------------

struct Recent {
  uint8_t group = 0, sub = 0;
  uint32_t ms = 0;
  bool used = false;
};
Recent recent[24];
int recentNext = 0;
uint32_t lastCallMs = 0;

bool repeated(const paradox::Event& e) {
  for (const auto& r : recent)
    if (r.used && r.group == e.group && r.sub == e.sub && millis() - r.ms < kRepeatMs) return true;
  recent[recentNext].group = e.group;
  recent[recentNext].sub = e.sub;
  recent[recentNext].ms = millis();
  recent[recentNext].used = true;
  recentNext = (recentNext + 1) % (int)(sizeof(recent) / sizeof(recent[0]));
  return false;
}

bool overHourlyLimit() {
  static uint32_t windowMs = 0;
  static int count = 0;
  if (millis() - windowMs > kHourMs) {
    windowMs = millis();
    count = 0;
  }
  return ++count > kMaxAlertsPerHour;
}

void smsAll(const String& text) {
  for (const auto& n : numbers) modem.sendSms(n, text.c_str(), millis());
}

enum class Alert : uint8_t { None, Alarm, AlarmNoCall, Info };

constexpr uint8_t kSubDuress = 5;

Alert classify(const paradox::Event& e) {
  switch (e.group) {
    case 36:  // zone alarm
    case 37:  // fire alarm
    case 57:  // paramedic alarm
      return Alert::Alarm;
    case 40:  // special alarm: panic, duress, ...
      if (e.sub <= 2) return Alert::Alarm;
      // Duress: the user is being forced to disarm. A ringing phone could give that away.
      return Alert::AlarmNoCall;
    case 42:  // zone tamper
      return Alert::AlarmNoCall;
    case 44:  // new trouble / trouble restored: AC failure, battery
    case 45:
      return e.sub == 1 || e.sub == 2 ? Alert::Info : Alert::None;
    case 29:  // armed / disarmed by ...
    case 30:
    case 31:
    case 32:
    case 33:
    case 34:
      return cfg.gsmArmEvents ? Alert::Info : Alert::None;
    default:
      return Alert::None;
  }
}

// ---- commands ----------------------------------------------------------------------

int wrongPins = 0;
uint32_t lockedAtMs = 0;
bool locked = false;

// Waiting for the panel to carry out an SMS command, then answer with the new state.
struct Confirm {
  bool active = false;
  std::string to;
  uint8_t areas = 0;  // bit 0 = area 1
  SmsCommand::Kind kind = SmsCommand::None;
  uint32_t sentMs = 0;
} confirm;

bool panelOnline() {
  return panel->state() == paradox::LinkState::Online && (panel->system().pagesSeen & 0x07) == 0x07;
}

bool areaReached(const paradox::Partition& a, SmsCommand::Kind k) {
  if (k != SmsCommand::Disarm && a.exitDelay()) return true;  // arming, exit delay running
  switch (k) {
    case SmsCommand::Disarm: return !a.armed() && !a.exitDelay();
    case SmsCommand::ArmStay: return a.armed() && a.stayArmed();
    case SmsCommand::ArmSleep: return a.armed() && a.sleepArmed();
    default: return a.armed() && !a.stayArmed() && !a.sleepArmed();
  }
}

String areaText() {
  String s;
  for (int i = 0; i < paradox::kPartitions; i++) {
    if (!partitionInUse(i)) continue;
    const auto& a = panel->partition(i);
    if (s.length()) s += "\n";
    s += String(a.label) + ": " + a.modeName();
    if (a.inAlarm()) s += " ALARM";
    else if (a.changing()) s += String(" (exit delay, changing to ") + a.targetName() + ")";
    else if (a.exitDelay()) s += " (exit delay)";
    else if (!a.armed() && !a.ready()) s += ", not ready";
  }
  return s;
}

String statusText() {
  if (!panelOnline()) return String("Panel not connected: ") + panel->lastError();
  String s = areaText();
  const auto& sys = panel->system();
  s += String("\nPower: ") + (sys.acFailure() ? "AC FAILURE" : "OK") + ", battery " + (sys.batteryLow() ? "LOW" : "OK");
  String open;
  int more = 0;
  for (int z = 0; z < paradox::kZones; z++) {
    if (!zoneEnabled(z) || !panel->zone(z).open) continue;
    String name = smsPlainText(zoneName(z)).c_str();
    if (s.length() + open.length() + name.length() > 135) more++;
    else open += (open.length() ? ", " : "") + name;
  }
  s += "\nOpen: " + (open.length() || more ? open : String("none"));
  if (more) s += " +" + String(more);
  return s;
}

void reply(const std::string& to, const String& text) { modem.sendSms(to, text.c_str(), millis()); }

void controlCommand(const std::string& from, const SmsCommand& c, const std::string& stamp) {
  if (!cfg.gsmControl) return reply(from, "Arming by SMS is turned off on the bridge.");
  if (locked) return;  // silent: no answers to somebody guessing
  int64_t sentAt = smsTimestamp(stamp);
  time_t now = time(nullptr);
  if (now > 1700000000 && sentAt && (long)(now - sentAt) > kMaxCommandAgeSec) {
    Serial.println("[gsm] command ignored: the SMS was delivered too late");
    return reply(from, "Ignored: your message arrived more than 10 minutes late. Send it again.");
  }
  if (c.pin != std::string(cfg.gsmPin.c_str())) {
    Serial.println("[gsm] command refused: wrong PIN");
    if (++wrongPins >= kMaxWrongPins) {
      locked = true;
      lockedAtMs = millis();
      smsAll("Paradox bridge: SMS control locked for 1 hour after 5 wrong PINs.");
      return;
    }
    return reply(from, "Wrong PIN. Example: DISARM 1234");
  }
  wrongPins = 0;
  if (!panelOnline()) return reply(from, "Not done: the panel is not connected.");
  uint8_t areas = 0;
  for (int i = 0; i < paradox::kPartitions; i++)
    if (c.area ? c.area == i + 1 : partitionInUse(i)) areas |= 1 << i;
  bool ok = true;
  for (int i = 0; i < paradox::kPartitions; i++) {
    if (!(areas & (1 << i))) continue;
    ok &= c.kind == SmsCommand::Disarm    ? panel->disarm(i)
          : c.kind == SmsCommand::ArmStay ? panel->armStay(i)
          : c.kind == SmsCommand::ArmSleep ? panel->armSleep(i)
                                           : panel->armFull(i);
  }
  if (!ok) return reply(from, "Not done: the panel is busy. Try again.");
  Serial.printf("[gsm] SMS command from %s sent to the panel\n", from.c_str());
  confirm.active = true;
  confirm.to = from;
  confirm.areas = areas;
  confirm.kind = c.kind;
  confirm.sentMs = millis();
}

void onSms(const std::string& from, const std::string& text, const std::string& stamp) {
  const std::string* number = nullptr;
  for (const auto& n : numbers)
    if (phoneSame(n, from)) number = &n;
  if (!number) {
    Serial.printf("[gsm] SMS from %s ignored (not in the list)\n", from.c_str());
    return;
  }
  SmsCommand c = smsParse(text);  // never logged: it may hold the PIN
  switch (c.kind) {
    case SmsCommand::None:
      return;  // operator messages, normal texts, ...
    case SmsCommand::Status:
      if (cfg.gsmStatusCmd) reply(*number, statusText());
      return;
    case SmsCommand::Help:
      return reply(*number, "STATUS\nARM pin\nSTAY pin\nSLEEP pin\nDISARM pin\nAdd 1 or 2 for one area: ARM pin 2");
    default:
      return controlCommand(*number, c, stamp);
  }
}

void confirmLoop() {
  if (!confirm.active || millis() - confirm.sentMs < 3000) return;  // let a fresh status arrive
  bool done = panelOnline();
  for (int i = 0; i < paradox::kPartitions; i++)
    if ((confirm.areas & (1 << i)) && !areaReached(panel->partition(i), confirm.kind)) done = false;
  if (!done && millis() - confirm.sentMs < kConfirmMs) return;
  confirm.active = false;
  if (done) reply(confirm.to, "Done.\n" + areaText());
  else reply(confirm.to, "NOT confirmed by the panel (open zone?).\n" + statusText());
}

}  // namespace

String gsmNormalizeNumbers(const String& list, bool& ok) {
  std::deque<std::string> n;
  ok = phoneList(list.c_str(), n) && n.size() <= (size_t)kGsmMaxNumbers;
  String s;
  if (!ok) return s;
  for (const auto& x : n) s += (s.length() ? ", " : "") + String(x.c_str());
  return s;
}

void gsmBegin(paradox::Panel& p) {
  panel = &p;
  if (!cfg.gsmEnabled) return;
  phoneList(cfg.gsmNumbers.c_str(), numbers);
  Serial1.setRxBufferSize(1024);
  Serial1.setTxBufferSize(512);  // a whole SMS: writing it never waits
  Serial1.begin(9600, SERIAL_8N1, cfg.gsmRxPin, cfg.gsmTxPin);
  modem.write = [](const char* d, size_t n) { Serial1.write((const uint8_t*)d, n); };
  modem.log = [](const char* t) { Serial.printf("[gsm] %s\n", t); };
  modem.onSms = onSms;
  modem.begin(millis());
  started = true;
  Serial.printf("[gsm] SIM800L on RX GPIO%u / TX GPIO%u, %u number(s)\n", cfg.gsmRxPin, cfg.gsmTxPin,
                (unsigned)numbers.size());
}

void gsmLoop() {
  if (!started) return;
  while (Serial1.available()) modem.feed((char)Serial1.read(), millis());
  modem.tick(millis());
  confirmLoop();
  if (locked && millis() - lockedAtMs > kHourMs) {
    locked = false;
    wrongPins = 0;
  }
}

void gsmEvent(const paradox::Event& e) {
  if (!started) return;
  if (e.group >= 31 && e.group <= 34) {  // disarmed: stop ringing, and report a new alarm in full
    modem.cancelCalls(millis());
    lastCallMs = 0;
    for (auto& r : recent)
      if (r.group == 36 || r.group == 37 || r.group == 40 || r.group == 42 || r.group == 57) r.used = false;
  }
  Alert a = classify(e);
  if (a == Alert::None || repeated(e)) return;
  if (a == Alert::Info && overHourlyLimit()) return;
  char text[96];
  describeEvent(*panel, e, text, sizeof text);
  char when[8];
  snprintf(when, sizeof when, "%02u:%02u", e.hour, e.minute);
  smsAll(String(a == Alert::Info ? "Paradox: " : "ALARM! ") + text + " (" + when + ")");
  if (a == Alert::Alarm && cfg.gsmCall) {
    if (lastCallMs && millis() - lastCallMs < kRepeatMs) return;  // one round of calls per alarm
    lastCallMs = millis() | 1;
    for (const auto& n : numbers) modem.call(n, millis());
  }
}

bool gsmTest(bool call, String& message) {
  AlarmLock lock;
  if (!started) {
    message = "SMS is off - turn it on and save first";
    return false;
  }
  if (!modem.registered()) {
    message = "The modem isn't on the mobile network: " + gsmInfo().status;
    return false;
  }
  bool ok = true;
  for (const auto& n : numbers) ok &= call ? modem.call(n, millis()) : modem.sendSms(n, "Paradox bridge: test message.", millis());
  message = !ok ? "The modem is busy - try again later" : call ? "Test call started" : "Test SMS queued for " + String(numbers.size()) + " number(s)";
  return ok;
}

GsmInfo gsmInfo() {
  AlarmLock lock;
  GsmInfo i;
  i.enabled = cfg.gsmEnabled;
  if (!started) {
    i.status = "off";
    return i;
  }
  i.ready = modem.ready();
  i.registered = modem.registered();
  i.signal = modem.signalPercent();
  i.queued = modem.queued();
  i.sent = modem.smsSent();
  i.failed = modem.smsFailed();
  i.locked = locked;
  const String err = modem.lastError().c_str();
  if (!i.ready) i.status = err.length() ? err : String("starting");
  else if (!i.registered) i.status = err.length() ? err : String("looking for the mobile network");
  else i.status = "connected" + (i.signal >= 0 ? ", signal " + String(i.signal) + "%" : String()) + (err.length() ? " - last problem: " + err : String());
  return i;
}
