#pragma once
// SIM800L GSM modem driver: send SMS, ring a number, receive SMS.
// Non-blocking (call feed() for every received byte and tick() from loop()) and free of
// Arduino code, so the same file is tested on a PC against a simulated modem (test/sim800).

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>

class Sim800 {
 public:
  // --- wiring to the outside
  std::function<void(const char*, size_t)> write;  // bytes to the modem
  std::function<void(const std::string& from, const std::string& text, const std::string& timestamp)> onSms;
  std::function<void(const char*)> log;

  void begin(uint32_t now);
  void feed(char c, uint32_t now);
  void tick(uint32_t now);

  // Queue a message / a call. false = queue full.
  bool sendSms(const std::string& to, const std::string& text, uint32_t now);
  bool call(const std::string& to, uint32_t now);
  void cancelCalls(uint32_t now);  // drop waiting calls and hang up the current one

  bool ready() const { return ready_; }            // modem answers, SIM usable
  bool registered() const { return registered_; }  // on the mobile network
  int signalPercent() const;                       // -1 = unknown
  size_t queued() const { return jobs_.size(); }
  uint32_t smsSent() const { return smsSent_; }
  uint32_t smsFailed() const { return smsFailed_; }
  const std::string& lastError() const { return lastError_; }

  static constexpr size_t kMaxJobs = 32;
  static constexpr uint32_t kRingMs = 25000;

 private:
  enum class Cmd : uint8_t { None, Init, Creg, Csq, Prompt, Sending, Dial, Ringing, Hangup, Read, Delete, Restart, Abort };
  struct Job {
    bool isCall;
    std::string to, text;
    uint8_t tries;
    uint32_t queuedMs, notBefore;
  };

  void command(Cmd kind, const std::string& line, uint32_t timeoutMs, uint32_t now);
  void line(const std::string& l, uint32_t now);
  void finished(bool ok, const std::string& result, uint32_t now);
  void timeout(uint32_t now);
  void initFailed(const std::string& why, uint32_t now);
  void jobFailed(const std::string& why, uint32_t now);
  void removeCurrent();
  bool startJob(uint32_t now);

  Cmd cmd_ = Cmd::None;
  uint32_t deadline_ = 0;
  std::string rx_;
  bool ready_ = false, registered_ = false;
  bool simReady_ = false;
  int initStep_ = 0;
  uint32_t nextInit_ = 0, nextPoll_ = 0, unregisteredSince_ = 0;
  bool pollSignal_ = false;
  int csq_ = 99;
  uint8_t timeouts_ = 0;
  bool cancelRinging_ = false;

  std::deque<Job> jobs_;
  size_t current_ = 0;  // index of the job being worked on
  std::deque<int> toRead_, toDelete_;
  bool haveHeader_ = false, haveBody_ = false;
  std::string smsFrom_, smsTime_, smsText_;

  uint32_t smsSent_ = 0, smsFailed_ = 0;
  std::string lastError_;
};

// ---- helpers ------------------------------------------------------------------------

// Plain SMS text: Greek letters become Latin ones, anything else a phone could show wrongly
// becomes '?', at most 160 characters.
std::string smsPlainText(const std::string& utf8);

// "+30 691-234 5678" -> "+306912345678"; "" if it isn't an international number.
std::string phoneNormalize(const std::string& s);
// Splits "a, b; c" (comma, semicolon or new line) into normalized numbers. false if any of them is invalid.
bool phoneList(const std::string& s, std::deque<std::string>& out);
// Sender check: equal, or the sender came without its country code (last 9+ digits equal).
bool phoneSame(const std::string& allowed, const std::string& sender);

// SMSC timestamp "26/12/28,21:05:00+08" -> Unix time, 0 if unreadable.
int64_t smsTimestamp(const std::string& s);

struct SmsCommand {
  enum Kind : uint8_t { None, Status, ArmFull, ArmStay, ArmSleep, Disarm, Help } kind = None;
  std::string pin;
  int area = 0;  // 1 / 2, 0 = all areas in use
};
// STATUS | HELP | ARM|STAY|SLEEP|DISARM <pin> [1|2]. Kind None = not understood.
SmsCommand smsParse(const std::string& text);
