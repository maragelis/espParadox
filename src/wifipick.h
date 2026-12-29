#pragma once
// Chooses between the main and the second (backup) WiFi network. No Arduino calls, so it is
// tested on the PC: test/wifipick/test_wifipick.cpp. netLoop() in main.cpp does what it says.
//
//  - Not connected: each join gets 15 s, then the other network is tried, and so on.
//  - Nothing joined for 30 s (45 s with a second network): open the bridge's own access point.
//  - On the second network: look for the main one every 5 min and go back when it is there.
//    If going back fails, or the main network drops again within 10 min, the wait doubles
//    (up to 1 h), so a bad main network doesn't keep interrupting a good second one.

#include <stdint.h>

class WifiPicker {
 public:
  enum Action { None, Join, OpenAp, Scan };
  static constexpr uint32_t kJoinMs = 15000;
  static constexpr uint32_t kApMs = 30000, kApTwoMs = 45000;
  static constexpr uint32_t kReturnMinMs = 5 * 60000UL, kReturnMaxMs = 60 * 60000UL;
  static constexpr uint32_t kStableMs = 10 * 60000UL;

  // The caller joins the main network right after this.
  void begin(uint32_t now, bool hasSecond) {
    *this = WifiPicker();
    second_ = hasSecond;
    lastOk_ = lastJoin_ = now;
  }

  bool onSecond() const { return onSecond_; }  // network in use / being joined

  // Call often. Join: (re)join the network onSecond() says. Scan: look for the main network
  // and report with scanResult().
  Action tick(uint32_t now, bool connected, bool apOpen) {
    if (connected) {
      lastOk_ = now;
      if (!was_) {
        was_ = true;
        since_ = now;
        if (onSecond_ && returning_) {  // going back to the main network didn't work out
          returning_ = false;
          wait_ = wait_ * 2 > kReturnMaxMs ? kReturnMaxMs : wait_ * 2;
        }
        lastScan_ = now;
      }
      if (!onSecond_) {
        if (now - since_ >= kStableMs) {
          returning_ = false;
          wait_ = kReturnMinMs;
        }
      } else if (now - lastScan_ >= wait_) {
        lastScan_ = now;
        return Scan;
      }
      return None;
    }
    was_ = false;
    if (now - lastOk_ > kJoinMs && now - lastJoin_ > kJoinMs) {
      if (second_) onSecond_ = !onSecond_;
      lastJoin_ = now;
      return Join;
    }
    if (!apOpen && now - lastOk_ > (second_ ? kApTwoMs : kApMs)) return OpenAp;
    return None;
  }

  // Result of a Scan. True: join the main network now.
  bool scanResult(uint32_t now, bool mainUsable) {
    if (!mainUsable || !onSecond_ || !was_) return false;
    onSecond_ = false;
    returning_ = true;
    was_ = false;
    lastOk_ = lastJoin_ = now;
    return true;
  }

 private:
  bool second_ = false, onSecond_ = false, was_ = false, returning_ = false;
  uint32_t lastOk_ = 0, lastJoin_ = 0, since_ = 0, lastScan_ = 0;
  uint32_t wait_ = kReturnMinMs;
};
