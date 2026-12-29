#pragma once
#include <Arduino.h>

// Plain "http://paradox.local" next to the numbered name (paradox-84.local), so a new bridge
// can be found without knowing its IP address. Only one bridge on a network can have it: it is
// taken when nobody answers to it, and checked again every 5 minutes. If two bridges took it
// at the same moment, the one with the lower IP address keeps it.

// Call often. base = hostname from the settings, full = the name in use.
void shortNameLoop(bool connected, const String& base, const String& full);
void shortNameRelease();   // before mDNS is restarted
String shortName();        // "paradox.local", empty if this bridge doesn't have it
