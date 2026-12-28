#include "sim800.h"

#include <cctype>
#include <cstdlib>
#include <cstring>

namespace {

// Messages waiting in the modem are deleted at start-up on purpose (AT+CMGD=1,4): an old
// "disarm" must never run after a power cut.
const char* const kInit[] = {"AT", "ATE0", "AT+CMEE=2", "AT+CPIN?", "AT+CMGF=1", "AT+CSCS=\"IRA\"",
                             "AT+CNMI=2,1,0,0,0", "AT+CMGD=1,4", "AT+GSMBUSY=1"};
constexpr int kInitSteps = sizeof(kInit) / sizeof(kInit[0]);
constexpr int kStepPin = 3, kStepOptional = 8;  // GSMBUSY (refuse incoming calls): nice to have

constexpr uint32_t kInitRetryMs = 10000, kPollMs = 15000;
constexpr uint32_t kUnregisteredRestartMs = 15UL * 60 * 1000;
constexpr uint32_t kSmsMaxAgeMs = 12UL * 3600 * 1000, kCallMaxAgeMs = 5UL * 60 * 1000;
constexpr uint8_t kSmsTries = 4, kCallTries = 2;

bool due(uint32_t now, uint32_t at) { return (int32_t)(now - at) >= 0; }
bool starts(const std::string& s, const char* p) { return s.compare(0, strlen(p), p) == 0; }

// n-th "quoted" field of a response line.
std::string quoted(const std::string& s, int n) {
  size_t pos = 0;
  for (int i = 0;; i++) {
    size_t a = s.find('"', pos);
    if (a == std::string::npos) return "";
    size_t b = s.find('"', a + 1);
    if (b == std::string::npos) return "";
    if (i == n) return s.substr(a + 1, b - a - 1);
    pos = b + 1;
  }
}

}  // namespace

void Sim800::begin(uint32_t now) {
  nextInit_ = now + 3000;  // the modem needs a few seconds after power-on
}

int Sim800::signalPercent() const { return (csq_ < 0 || csq_ > 31) ? -1 : csq_ * 100 / 31; }

bool Sim800::sendSms(const std::string& to, const std::string& text, uint32_t now) {
  if (jobs_.size() >= kMaxJobs) return false;
  jobs_.push_back({false, to, smsPlainText(text), 0, now, now});
  return true;
}

bool Sim800::call(const std::string& to, uint32_t now) {
  if (jobs_.size() >= kMaxJobs) return false;
  jobs_.push_back({true, to, "", 0, now, now});
  return true;
}

void Sim800::cancelCalls(uint32_t now) {
  bool dialing = cmd_ == Cmd::Dial || cmd_ == Cmd::Ringing || cmd_ == Cmd::Hangup;
  for (size_t i = jobs_.size(); i-- > 0;) {
    if (!jobs_[i].isCall || (dialing && i == current_)) continue;
    jobs_.erase(jobs_.begin() + i);
    if (i < current_) current_--;
  }
  if (cmd_ == Cmd::Ringing) deadline_ = now;  // tick() hangs up
  if (cmd_ == Cmd::Dial) cancelRinging_ = true;
}

void Sim800::command(Cmd kind, const std::string& l, uint32_t timeoutMs, uint32_t now) {
  cmd_ = kind;
  deadline_ = now + timeoutMs;
  std::string out = l + "\r";
  if (write) write(out.data(), out.size());
}

void Sim800::feed(char c, uint32_t now) {
  if (c == '\n') {
    std::string l;
    l.swap(rx_);
    while (!l.empty() && l.back() == '\r') l.pop_back();
    line(l, now);
    return;
  }
  if (rx_.size() < 400) rx_ += c;
  if (cmd_ == Cmd::Prompt && c == '>' && (rx_ == ">" || rx_ == "\r>")) {
    rx_.clear();
    const std::string body = jobs_[current_].text + "\x1A";
    cmd_ = Cmd::Sending;
    deadline_ = now + 60000;
    if (write) write(body.data(), body.size());
  }
}

void Sim800::line(const std::string& l, uint32_t now) {
  // The line after a +CMGR header is always message text, whatever it says.
  if (cmd_ == Cmd::Read && haveHeader_ && !haveBody_) {
    haveBody_ = true;
    smsText_ = l;
    return;
  }
  if (l.empty()) return;

  if (starts(l, "+CMTI:")) {
    size_t comma = l.rfind(',');
    if (comma != std::string::npos && toRead_.size() < 20) toRead_.push_back(atoi(l.c_str() + comma + 1));
    return;
  }
  if (starts(l, "UNDER-VOLTAGE") || starts(l, "OVER-VOLTAGE")) {
    lastError_ = "modem reports a bad supply voltage";
    if (log) log(lastError_.c_str());
    return;
  }
  if (l == "RDY" || l == "NORMAL POWER DOWN") {  // the modem restarted by itself
    if (cmd_ == Cmd::Init || !ready_) return;
    if (cmd_ == Cmd::Prompt || cmd_ == Cmd::Sending || cmd_ == Cmd::Dial) jobs_[current_].notBefore = now;
    if (cmd_ == Cmd::Ringing || cmd_ == Cmd::Hangup) removeCurrent();
    initFailed("the modem restarted (check its power supply)", now);
    return;
  }

  if (cmd_ == Cmd::None) return;
  if (starts(l, "+CPIN:")) {
    simReady_ = l.find("READY") != std::string::npos;
    if (!simReady_) lastError_ = "the SIM card asks for a PIN - turn the SIM PIN off with a phone";
    return;
  }
  if (starts(l, "+CREG:")) {
    size_t comma = l.find(',');
    int stat = comma == std::string::npos ? -1 : atoi(l.c_str() + comma + 1);
    bool reg = stat == 1 || stat == 5;
    if (reg != registered_ && log) log(reg ? "on the mobile network" : "not on the mobile network");
    if (!reg && registered_) unregisteredSince_ = now;
    registered_ = reg;
    if (!reg) lastError_ = stat == 3 ? "the network refused the SIM card" : "no mobile network";
    else if (lastError_ == "no mobile network" || lastError_ == "the network refused the SIM card") lastError_.clear();
    return;
  }
  if (starts(l, "+CSQ:")) {
    csq_ = atoi(l.c_str() + 5);
    return;
  }
  if (cmd_ == Cmd::Read && starts(l, "+CMGR:")) {  // +CMGR: "REC UNREAD","+3069...","","26/12/28,21:05:00+08"
    haveHeader_ = true;
    smsFrom_ = quoted(l, 1);
    smsTime_ = quoted(l, 3);
    return;
  }
  if (cmd_ == Cmd::Dial || cmd_ == Cmd::Ringing) {
    if (l == "BUSY" || l == "NO ANSWER" || (l == "NO CARRIER" && cmd_ == Cmd::Ringing)) {  // rejected or ended
      cmd_ = Cmd::None;
      removeCurrent();
      return;
    }
    if (l == "NO CARRIER" || l == "NO DIALTONE") return finished(false, l, now);
  }
  if (cmd_ == Cmd::Ringing) return;
  if (l == "OK") return finished(true, l, now);
  if (l == "ERROR" || starts(l, "+CME ERROR") || starts(l, "+CMS ERROR")) return finished(false, l, now);
}

void Sim800::finished(bool ok, const std::string& result, uint32_t now) {
  const Cmd was = cmd_;
  cmd_ = Cmd::None;
  timeouts_ = 0;
  switch (was) {
    case Cmd::Init:
      if (initStep_ == kStepPin && ok && !simReady_) return initFailed(lastError_, now);
      if (!ok && initStep_ != kStepOptional)
        return initFailed(initStep_ == kStepPin ? "no SIM card found" : std::string("modem refused ") + kInit[initStep_], now);
      if (++initStep_ < kInitSteps) return;
      ready_ = true;
      registered_ = false;
      unregisteredSince_ = now;
      nextPoll_ = now;
      pollSignal_ = false;
      lastError_.clear();
      if (log) log("modem ready");
      return;
    case Cmd::Prompt:  // refused before the text was sent
    case Cmd::Sending:
      if (!ok) return jobFailed("SMS not sent: " + result, now);
      if (was == Cmd::Prompt) return jobFailed("SMS not sent: no prompt", now);
      smsSent_++;
      lastError_.clear();
      removeCurrent();
      return;
    case Cmd::Dial:
      if (!ok) return jobFailed("call failed: " + result, now);
      cmd_ = Cmd::Ringing;
      deadline_ = cancelRinging_ ? now : now + kRingMs;
      return;
    case Cmd::Hangup:
      removeCurrent();
      return;
    case Cmd::Read:
      if (ok && haveHeader_ && haveBody_ && onSms) onSms(smsFrom_, smsText_, smsTime_);
      return;
    case Cmd::Restart:
      initFailed("restarted the modem: no network for 15 minutes", now);
      return;
    default:
      return;
  }
}

void Sim800::timeout(uint32_t now) {
  const Cmd was = cmd_;
  cmd_ = Cmd::None;
  if (was == Cmd::Init || was == Cmd::Restart) return initFailed("the modem doesn't answer", now);
  if (was == Cmd::Prompt || was == Cmd::Sending) {
    jobFailed("SMS not sent: no answer", now);
    cmd_ = Cmd::Abort;  // ESC leaves the text prompt, so the next command isn't taken as text
    deadline_ = now + 1000;
    if (write) write("\x1B", 1);
  } else if (was == Cmd::Dial) {
    jobFailed("call failed: no answer from the modem", now);
  } else if (was == Cmd::Hangup) {
    removeCurrent();
  } else if (was == Cmd::Abort) {
    // normal: ESC is often not answered
    return;
  }
  if (++timeouts_ >= 3) {
    cmd_ = Cmd::None;
    initFailed("the modem stopped answering", now);
  }
}

void Sim800::initFailed(const std::string& why, uint32_t now) {
  if (log && (ready_ || why != lastError_)) log(why.c_str());
  lastError_ = why;
  cmd_ = Cmd::None;
  ready_ = registered_ = simReady_ = false;
  csq_ = 99;
  timeouts_ = 0;
  initStep_ = 0;
  toRead_.clear();
  toDelete_.clear();
  nextInit_ = now + kInitRetryMs;
}

void Sim800::jobFailed(const std::string& why, uint32_t now) {
  Job& j = jobs_[current_];
  lastError_ = why;
  if (log) log(why.c_str());
  j.tries++;
  if (j.tries >= (j.isCall ? kCallTries : kSmsTries) || (j.isCall && cancelRinging_)) {
    if (!j.isCall) smsFailed_++;
    removeCurrent();
    return;
  }
  j.notBefore = now + (j.isCall ? 5000UL : 15000UL << (j.tries - 1));
}

void Sim800::removeCurrent() {
  cancelRinging_ = false;
  if (current_ < jobs_.size()) jobs_.erase(jobs_.begin() + current_);
}

// Messages first, then calls.
bool Sim800::startJob(uint32_t now) {
  for (size_t i = jobs_.size(); i-- > 0;) {
    if (now - jobs_[i].queuedMs <= (jobs_[i].isCall ? kCallMaxAgeMs : kSmsMaxAgeMs)) continue;
    if (!jobs_[i].isCall) smsFailed_++;
    jobs_.erase(jobs_.begin() + i);
  }
  for (int calls = 0; calls < 2; calls++) {
    for (size_t i = 0; i < jobs_.size(); i++) {
      if (jobs_[i].isCall != (calls == 1) || !due(now, jobs_[i].notBefore)) continue;
      current_ = i;
      if (calls) {
        cancelRinging_ = false;
        command(Cmd::Dial, "ATD" + jobs_[i].to + ";", 20000, now);
      } else {
        rx_.clear();
        command(Cmd::Prompt, "AT+CMGS=\"" + jobs_[i].to + "\"", 10000, now);
      }
      return true;
    }
  }
  return false;
}

void Sim800::tick(uint32_t now) {
  if (cmd_ == Cmd::Ringing) {
    if (due(now, deadline_)) command(Cmd::Hangup, "ATH", 10000, now);
    return;
  }
  if (cmd_ != Cmd::None) {
    if (due(now, deadline_)) timeout(now);
    return;
  }
  if (!ready_) {
    if (initStep_ > 0 || due(now, nextInit_)) command(Cmd::Init, kInit[initStep_], initStep_ == 7 ? 25000 : 5000, now);
    return;
  }
  if (!toDelete_.empty()) {
    int i = toDelete_.front();
    toDelete_.pop_front();
    return command(Cmd::Delete, "AT+CMGD=" + std::to_string(i), 10000, now);
  }
  if (!toRead_.empty()) {
    int i = toRead_.front();
    toRead_.pop_front();
    toDelete_.push_back(i);  // always deleted, also if reading fails
    haveHeader_ = haveBody_ = false;
    return command(Cmd::Read, "AT+CMGR=" + std::to_string(i), 10000, now);
  }
  if (registered_ && startJob(now)) return;
  if (due(now, nextPoll_)) {
    pollSignal_ = !pollSignal_;
    if (pollSignal_) return command(Cmd::Creg, "AT+CREG?", 5000, now);
    nextPoll_ = now + (registered_ ? kPollMs : 3000);
    if (!registered_ && now - unregisteredSince_ > kUnregisteredRestartMs)
      return command(Cmd::Restart, "AT+CFUN=1,1", 15000, now);
    return command(Cmd::Csq, "AT+CSQ", 5000, now);
  }
}

// ---- helpers ------------------------------------------------------------------------

std::string smsPlainText(const std::string& s) {
  // U+0386..U+03CE
  static const char* const kGreek[] = {
      "A", "", "E", "I", "I", "", "O", "", "Y", "O", "i",                                       // 386-390
      "A", "V", "G", "D", "E", "Z", "I", "Th", "I", "K", "L", "M", "N", "X", "O", "P", "R", "",  // 391-3A2
      "S", "T", "Y", "F", "Ch", "Ps", "O", "I", "Y", "a", "e", "i", "i", "y",                    // 3A3-3B0
      "a", "v", "g", "d", "e", "z", "i", "th", "i", "k", "l", "m", "n", "x", "o", "p", "r", "s",  // 3B1-3C2
      "s", "t", "y", "f", "ch", "ps", "o", "i", "y", "o", "y", "o"};                             // 3C3-3CE
  constexpr uint32_t kCount = sizeof(kGreek) / sizeof(kGreek[0]);
  static_assert(kCount == 0x3CE - 0x386 + 1, "Greek table size");
  std::string out;
  for (size_t i = 0; i < s.size();) {
    uint8_t c = s[i];
    if (c < 0x80) {
      i++;
      if (c == '\n' || (c >= ' ' && c < 0x7F && !strchr("[]{}\\^~|`", c))) out += (char)c;
      else if (c != '\r') out += '?';
      continue;
    }
    size_t len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
    uint32_t cp = 0;
    if (len == 2 && i + 1 < s.size()) cp = ((c & 0x1F) << 6) | ((uint8_t)s[i + 1] & 0x3F);
    out += (cp >= 0x386 && cp <= 0x3CE && kGreek[cp - 0x386][0]) ? kGreek[cp - 0x386] : "?";
    i += len;
  }
  if (out.size() > 160) out.resize(160);
  return out;
}

std::string phoneNormalize(const std::string& s) {
  std::string d;
  bool plus = false;
  for (char c : s) {
    if (isdigit((unsigned char)c)) d += c;
    else if (c == '+' && d.empty() && !plus) plus = true;
    else if (!strchr(" -.()/", c)) return "";
  }
  if (!plus && starts(d, "00")) {
    plus = true;
    d.erase(0, 2);
  }
  return plus && d.size() >= 8 && d.size() <= 15 && d[0] != '0' ? "+" + d : "";
}

bool phoneList(const std::string& s, std::deque<std::string>& out) {
  size_t a = 0;
  bool ok = true;
  while (a <= s.size()) {
    size_t b = s.find_first_of(",;\n", a);
    if (b == std::string::npos) b = s.size();
    std::string part = s.substr(a, b - a);
    a = b + 1;
    if (part.find_first_not_of(" \t\r") == std::string::npos) continue;
    std::string n = phoneNormalize(part);
    if (n.empty()) ok = false;
    else out.push_back(n);
  }
  return ok;
}

bool phoneSame(const std::string& allowed, const std::string& sender) {
  if (allowed.empty() || sender.empty()) return false;
  if (allowed == sender) return true;
  if (sender[0] == '+') return false;
  std::string d;
  for (char c : sender) {
    if (!isdigit((unsigned char)c)) return false;  // a name instead of a number
    d += c;
  }
  while (!d.empty() && d[0] == '0') d.erase(0, 1);  // national 0 / international 00 prefix
  return d.size() >= 9 && allowed.size() > d.size() && allowed.compare(allowed.size() - d.size(), d.size(), d) == 0;
}

int64_t smsTimestamp(const std::string& s) {  // yy/MM/dd,hh:mm:ss+zz (zz = quarter hours)
  if (s.size() < 17) return 0;
  auto num = [&](size_t i) -> int {
    return isdigit((unsigned char)s[i]) && isdigit((unsigned char)s[i + 1]) ? (s[i] - '0') * 10 + s[i + 1] - '0' : -1;
  };
  int y = num(0), mo = num(3), d = num(6), h = num(9), mi = num(12), sec = num(15);
  if (y < 0 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || sec < 0) return 0;
  int zone = 0;
  if (s.size() >= 20 && num(18) >= 0) zone = (s[17] == '-' ? -1 : 1) * num(18) * 900;
  int64_t yy = 2000 + y - (mo <= 2);  // days since 1970 (civil calendar)
  int64_t era = yy / 400;
  int64_t yoe = yy - era * 400, doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int64_t days = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
  return days * 86400 + h * 3600 + mi * 60 + sec - zone;
}

SmsCommand smsParse(const std::string& text) {
  std::deque<std::string> w;
  std::string cur;
  for (size_t i = 0; i <= text.size(); i++) {
    char c = i < text.size() ? text[i] : ' ';
    if (isspace((unsigned char)c)) {
      if (!cur.empty()) w.push_back(cur);
      cur.clear();
    } else {
      cur += (char)toupper((unsigned char)c);
    }
  }
  SmsCommand r;
  if (w.empty()) return r;
  if (w.size() == 1 && w[0] == "STATUS") r.kind = SmsCommand::Status;
  if (w.size() == 1 && w[0] == "HELP") r.kind = SmsCommand::Help;
  if (r.kind != SmsCommand::None) return r;
  SmsCommand::Kind k = w[0] == "ARM"      ? SmsCommand::ArmFull
                       : w[0] == "STAY"   ? SmsCommand::ArmStay
                       : w[0] == "SLEEP"  ? SmsCommand::ArmSleep
                       : w[0] == "DISARM" ? SmsCommand::Disarm
                                          : SmsCommand::None;
  if (k == SmsCommand::None || w.size() > 3) return r;
  if (w.size() == 3) {
    if (w[2] != "1" && w[2] != "2") return r;
    r.area = w[2][0] - '0';
  }
  if (w.size() >= 2) r.pin = w[1];
  r.kind = k;
  return r;
}
