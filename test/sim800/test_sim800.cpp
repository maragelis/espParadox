// PC test of src/sim800.cpp against a simulated modem (no hardware, no Arduino).
//   Windows:  cl /std:c++17 /EHsc /utf-8 /I src test\sim800\test_sim800.cpp src\sim800.cpp
//   Linux:    g++ -std=c++17 -Isrc test/sim800/test_sim800.cpp src/sim800.cpp -o t && ./t
#include <cstdio>
#include <map>
#include <vector>

#include "sim800.h"

static int failures = 0, checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { failures++; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

struct Sim {
  Sim800 m;
  uint32_t now;
  std::string in, out;            // to / from the modem
  bool dead = false, echo = true, sim = true, pin = false, reg = true, textMode = false, busy = false;
  int failSms = 0, silentSms = 0;
  bool rejectCall = false, escaped = false;
  std::map<int, std::string> box;  // index -> raw +CMGR answer body
  std::vector<std::pair<std::string, std::string>> sent, received;
  std::vector<std::string> dialed, cmds;
  int hangups = 0;
  std::string smsTo;

  explicit Sim(uint32_t start = 1000) : now(start) {
    m.write = [this](const char* d, size_t n) { onBytes(std::string(d, n)); };
    m.onSms = [this](const std::string& f, const std::string& t, const std::string&) { received.push_back({f, t}); };
    m.begin(now);
  }
  void say(const std::string& s) { out += "\r\n" + s + "\r\n"; }
  void onBytes(const std::string& s) {
    if (dead) return;
    for (char c : s) {
      if (textMode) {
        if (c == 0x1B) { textMode = false; escaped = true; in.clear(); }
        else if (c == 0x1A) {
          textMode = false;
          if (silentSms) silentSms--;
          else if (failSms) { failSms--; say("+CMS ERROR: network timeout"); }
          else { sent.push_back({smsTo, in}); say("+CMGS: 12"); say("OK"); }
          in.clear();
        } else in += c;
        continue;
      }
      if (c == 0x1B) continue;
      if (c != '\r') { in += c; continue; }
      std::string l; l.swap(in);
      cmds.push_back(l);
      if (echo) out += l + "\r";
      handle(l);
    }
  }
  void handle(const std::string& l) {
    auto is = [&](const char* p) { return l.rfind(p, 0) == 0; };
    if (l == "ATE0") { echo = false; say("OK"); }
    else if (l == "AT+CPIN?") { if (!sim) say("+CME ERROR: SIM not inserted"); else { say(pin ? "+CPIN: SIM PIN" : "+CPIN: READY"); say("OK"); } }
    else if (l == "AT+CMGD=1,4") { box.clear(); say("OK"); }
    else if (is("AT+CMGD=")) { box.erase(atoi(l.c_str() + 8)); say("OK"); }
    else if (is("AT+CREG?")) { say(reg ? "+CREG: 0,1" : "+CREG: 0,2"); say("OK"); }
    else if (is("AT+CSQ")) { say("+CSQ: 20,0"); say("OK"); }
    else if (is("AT+CMGS=\"")) { smsTo = l.substr(9, l.size() - 10); textMode = true; out += "\r\n> "; }
    else if (is("AT+CMGR=")) { auto it = box.find(atoi(l.c_str() + 8)); if (it != box.end()) out += it->second; say("OK"); }
    else if (is("ATD")) { dialed.push_back(l.substr(3, l.size() - 4)); say("OK"); if (rejectCall) say("BUSY"); }
    else if (l == "ATH") { hangups++; say("OK"); }
    else if (is("AT")) say("OK");
    else say("ERROR");
  }
  void receive(int i, const std::string& from, const std::string& text) {
    box[i] = "\r\n+CMGR: \"REC UNREAD\",\"" + from + "\",\"\",\"26/12/28,21:05:00+08\"\r\n" + text + "\r\n";
    say("+CMTI: \"SM\"," + std::to_string(i));
  }
  void run(uint32_t ms) {  // 5 ms steps, the modem answers at the next step
    for (uint32_t t = 0; t < ms; t += 5) {
      std::string o; o.swap(out);
      for (char c : o) m.feed(c, now);
      m.tick(now);
      now += 5;
    }
  }
};

int main() {
  { // start-up, SMS, order of SMS and calls
    Sim s; s.run(10000);
    CHECK(s.m.ready() && s.m.registered() && s.m.signalPercent() == 64);
    s.m.call("+301", s.now); s.m.sendSms("+302", "Alarm: \xCE\x9A\xCE\xBF\xCF\x85\xCE\xB6\xCE\xAF\xCE\xBD\xCE\xB1", s.now);
    s.run(5000);
    CHECK(s.sent.size() == 1 && s.sent[0].first == "+302" && s.sent[0].second == "Alarm: Koyzina");
    CHECK(s.dialed.size() == 1 && s.hangups == 0);
    s.run(30000);
    CHECK(s.hangups == 1 && s.m.queued() == 0);
  }
  { // rejected call goes on to the next number without hanging up
    Sim s; s.run(10000); s.rejectCall = true;
    s.m.call("+301", s.now); s.m.call("+302", s.now); s.run(3000);
    CHECK(s.dialed.size() == 2 && s.hangups == 0 && s.m.queued() == 0);
  }
  { // disarm while ringing: hang up at once, no further calls, SMS kept
    Sim s; s.run(10000);
    s.m.call("+301", s.now); s.m.call("+302", s.now); s.run(3000);
    s.m.sendSms("+303", "x", s.now); s.m.cancelCalls(s.now); s.run(3000);
    CHECK(s.dialed.size() == 1 && s.hangups == 1 && s.sent.size() == 1 && s.m.queued() == 0);
  }
  { // failed SMS is retried and then sent once
    Sim s; s.run(10000); s.failSms = 2; s.m.sendSms("+301", "a", s.now); s.run(70000);
    CHECK(s.sent.size() == 1 && s.m.smsSent() == 1 && s.m.smsFailed() == 0);
  }
  { // given up after 4 tries, others not blocked
    Sim s; s.run(10000); s.failSms = 1; s.m.sendSms("+301", "a", s.now); s.m.sendSms("+302", "b", s.now); s.run(3000);
    CHECK(s.sent.size() == 1 && s.sent[0].second == "b");
    s.failSms = 9; s.run(200000);
    CHECK(s.m.smsFailed() == 1 && s.m.queued() == 0);
  }
  { // no answer after the text: recovers and sends
    Sim s; s.run(10000); s.silentSms = 1; s.m.sendSms("+301", "a", s.now); s.run(100000);
    CHECK(s.sent.size() == 1 && s.m.ready());
  }
  { // receiving: text that looks like a result code, then deleted from the SIM
    Sim s; s.run(10000);
    s.receive(3, "+306912345678", "OK"); s.receive(4, "+306912345678", "STATUS\r\nsecond line"); s.run(3000);
    CHECK(s.received.size() == 2 && s.received[0].second == "OK" && s.received[1].second == "STATUS" && s.box.empty());
  }
  { // messages that arrived while the bridge was off are deleted, never run
    Sim s; s.box[1] = "\r\n+CMGR: \"REC UNREAD\",\"+306912345678\",\"\",\"\"\r\nDISARM 1234\r\n"; s.run(12000);
    CHECK(s.m.ready() && s.received.empty() && s.box.empty());
  }
  { // SIM problems, then fixed
    Sim s; s.sim = false; s.run(10000); CHECK(!s.m.ready() && s.m.lastError() == "no SIM card found");
    s.sim = true; s.pin = true; s.run(12000); CHECK(!s.m.ready() && s.m.lastError().find("PIN") != std::string::npos);
    s.pin = false; s.run(12000); CHECK(s.m.ready());
  }
  { // no network: the alert waits and goes out later
    Sim s; s.reg = false; s.run(10000); s.m.sendSms("+301", "a", s.now); s.run(60000);
    CHECK(s.sent.empty() && s.m.queued() == 1);
    s.reg = true; s.run(10000); CHECK(s.sent.size() == 1);
  }
  { // 15 minutes without network: modem restarted
    Sim s; s.reg = false; s.run(17 * 60000); bool r = false;
    for (auto& c : s.cmds) r |= c == "AT+CFUN=1,1";
    CHECK(r);
  }
  { // modem disappears and comes back; it also restarts by itself during an SMS
    Sim s; s.run(10000); s.dead = true; s.run(90000); CHECK(!s.m.ready());
    s.dead = false; s.echo = true; s.run(15000); CHECK(s.m.ready());
    s.silentSms = 1; s.m.sendSms("+301", "a", s.now); s.run(1000); s.say("RDY"); s.run(1000); CHECK(!s.m.ready());
    s.run(20000); CHECK(s.m.ready() && s.sent.size() == 1);
  }
  { // millis() overflow
    Sim s(0xFFFFFFFFu - 20000); s.run(15000); s.m.sendSms("+301", "a", s.now); s.m.call("+301", s.now); s.run(60000);
    CHECK(s.sent.size() == 1 && s.hangups == 1 && s.m.registered());
  }
  { // full queue
    Sim s; bool ok = true; for (int i = 0; i < 40; i++) ok &= s.m.sendSms("+301", "a", s.now);
    CHECK(!ok && s.m.queued() == Sim800::kMaxJobs);
  }
  // helpers
  CHECK(phoneNormalize("+30 691-234 5678") == "+306912345678");
  CHECK(phoneNormalize("0030 6912345678") == "+306912345678");
  CHECK(phoneNormalize("6912345678").empty() && phoneNormalize("+30x").empty() && phoneNormalize("").empty());
  std::deque<std::string> l;
  CHECK(phoneList("+306912345678, +306987654321;", l) && l.size() == 2);
  CHECK(!phoneList("+306912345678, 123", l));
  CHECK(phoneSame("+306912345678", "+306912345678") && phoneSame("+306912345678", "6912345678") && phoneSame("+306912345678", "00306912345678"));
  CHECK(!phoneSame("+306912345678", "+446912345678") && !phoneSame("+306912345678", "5678") && !phoneSame("+306912345678", "COSMOTE") && !phoneSame("+306912345678", ""));
  CHECK(smsTimestamp("26/12/28,21:05:00+08") == 1798484700LL);
  CHECK(smsTimestamp("garbage") == 0);
  CHECK(smsPlainText(std::string(300, 'a')).size() == 160);
  CHECK(smsPlainText("a\x1A\x1B[b]") == "a???b?");
  CHECK(smsParse("status ").kind == SmsCommand::Status);
  SmsCommand c = smsParse(" Disarm 1234 2");
  CHECK(c.kind == SmsCommand::Disarm && c.pin == "1234" && c.area == 2);
  CHECK(smsParse("arm 1234").kind == SmsCommand::ArmFull && smsParse("arm 1234").area == 0);
  CHECK(smsParse("disarm").kind == SmsCommand::Disarm && smsParse("disarm").pin.empty());
  CHECK(smsParse("disarm 1234 3").kind == SmsCommand::None && smsParse("arm 1234 1 2").kind == SmsCommand::None);
  CHECK(smsParse("please disarm").kind == SmsCommand::None && smsParse("").kind == SmsCommand::None);
  printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
