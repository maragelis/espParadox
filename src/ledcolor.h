#pragma once
// Colour of the status LED for a bridge state. No Arduino calls, tested on the PC
// (test/ledcolor/test_ledcolor.cpp). The first line that applies wins:
//
//   start-up             red, green, blue (0.4 s each: LED test)
//   reset button held    white, fast blink
//   alarm                red, fast blink (a silent alarm is not shown)
//   BabyWare mode        purple
//   WiFi set-up open     blue, slow blink (no network, or it can't be joined)
//   joining WiFi         blue
//   panel not connected  yellow, slow blink
//   entry / exit delay   orange, fast blink   (only when the armed state is shown)
//   armed                red                  (only when the armed state is shown)
//   zone open            green, slow blink
//   all closed           green

#include <stdint.h>

struct LedState {
  bool resetHeld = false, alarm = false, babyware = false;
  bool apOpen = false, wifiOk = false, panelOnline = false;
  bool delay = false, armed = false, zoneOpen = false;
  bool showArmed = true;
};

struct LedColor {
  uint8_t r, g, b;
  bool operator==(const LedColor& o) const { return r == o.r && g == o.g && b == o.b; }
};

// ms: time since the LED started. max: brightness of a full colour, 1-255.
inline LedColor ledColor(const LedState& s, uint32_t ms, uint8_t max) {
  const LedColor off = {0, 0, 0};
  const uint8_t half = max / 2, low = max / 4;
  if (s.resetHeld) return ms % 300 < 150 ? LedColor{max, max, max} : off;
  if (ms < 1200) return ms < 400 ? LedColor{max, 0, 0} : ms < 800 ? LedColor{0, max, 0} : LedColor{0, 0, max};
  const bool fast = ms % 400 < 200, slow = ms % 2000 < 1000;
  if (s.alarm) return fast ? LedColor{max, 0, 0} : off;
  if (s.babyware) return {half, 0, max};
  if (s.apOpen) return slow ? LedColor{0, 0, max} : off;
  if (!s.wifiOk) return {0, 0, max};
  if (!s.panelOnline) return slow ? LedColor{max, half, 0} : off;
  if (s.showArmed && s.delay) return fast ? LedColor{max, low, 0} : off;
  if (s.showArmed && s.armed) return {max, 0, 0};
  if (s.zoneOpen) return slow ? LedColor{0, max, 0} : off;
  return {0, max, 0};
}
