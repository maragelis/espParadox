#pragma once
// SIM800L GSM modem: SMS alerts, a call on alarm, status and arm / disarm by SMS.
// Uses UART1. Works without WiFi. Off by default (Settings -> SMS).
//
// Commands are only accepted from the configured phone numbers. Arming / disarming is a
// separate setting (off by default) and always needs the PIN, because sender numbers can
// be faked.

#include <Arduino.h>

#include "paradox.h"

constexpr int kGsmMaxNumbers = 4;

struct GsmInfo {
  bool enabled = false, ready = false, registered = false;
  int signal = -1;  // percent, -1 = unknown
  int queued = 0;
  uint32_t sent = 0, failed = 0;
  bool locked = false;  // SMS control locked after wrong PINs
  String status;        // human readable
};

// Run by the alarm task, with the AlarmLock held (gsmBegin: before the task starts).
void gsmBegin(paradox::Panel& driver);
void gsmLoop();
void gsmEvent(const paradox::Event& e);  // every panel event

// For loop():
bool gsmTest(bool call, String& message);  // test SMS (or call) to all numbers
GsmInfo gsmInfo();

// "" if the list is empty or has an invalid number, else the numbers as "+30..., +30...".
String gsmNormalizeNumbers(const String& list, bool& ok);
