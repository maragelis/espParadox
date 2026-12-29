#pragma once
#include <stdint.h>
// Arm mode of an area, without a false "disarmed" while it changes from one arm mode to another.
//
// During such a change the panel ends the old mode at once and runs an exit delay, so its status
// says "not armed". The mode bits already show the new mode by then (recorded from a real panel,
// status page 1, first two area bytes):
//   full -> sleep:  01 00 (full)  | 02 01 (exit delay)            | 03 00 (sleep)
//   sleep -> full:  03 00 (sleep) | 00 01 (exit delay)            | 01 00 (full)
//   disarmed:       00 00
// The old mode is kept for exactly as long as the panel itself reports that exit delay. Without
// an exit delay "not armed" is a real disarm and is shown at once.
// Tested on the PC: test/areamode/test_areamode.cpp
enum class ArmMode : uint8_t { Disarmed, Stay, Sleep, Full };

inline const char* armModeName(ArmMode m) {
  switch (m) {
    case ArmMode::Stay: return "stay";
    case ArmMode::Sleep: return "sleep";
    case ArmMode::Full: return "full";
    default: return "disarmed";
  }
}

class AreaMode {
 public:
  // raw: the area's status bytes. byte 0: bit 0 armed, 1 sleep, 2 stay; byte 1: bit 0 exit delay.
  void update(const uint8_t* raw) {
    ArmMode bits = raw[0] & 0x04 ? ArmMode::Stay : raw[0] & 0x02 ? ArmMode::Sleep : ArmMode::Full;
    bool armed = raw[0] & 0x01, exitDelay = raw[1] & 0x01;
    if (armed) mode_ = bits;
    else if (!exitDelay || !known_) mode_ = ArmMode::Disarmed;
    // else: exit delay running, keep what it was before (an arm mode or disarmed)
    target_ = armed || exitDelay ? bits : ArmMode::Disarmed;
    known_ = true;
  }
  // New panel session: what happened before is unknown, so the next status counts as it is.
  void forget() { known_ = false; }

  ArmMode mode() const { return mode_; }      // current mode; the old one during a change
  ArmMode target() const { return target_; }  // the mode it is going to; same as mode() when settled
  bool changing() const { return mode_ != target_; }

 private:
  ArmMode mode_ = ArmMode::Disarmed, target_ = ArmMode::Disarmed;
  bool known_ = false;
};
