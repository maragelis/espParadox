// PC test of the status LED colours (src/ledcolor.h).
//   cl /std:c++17 /EHsc /I src test\ledcolor\test_ledcolor.cpp /Fe:ledcolor.exe
//   g++ -std=c++17 -I src test/ledcolor/test_ledcolor.cpp -o ledcolor
#include <cstdio>

#include "ledcolor.h"

static int checks = 0, failed = 0;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)
static const LedColor off{0, 0, 0}, red{40, 0, 0}, green{0, 40, 0}, blue{0, 0, 40};
// Lit colour, and the on/off pattern over 4 s (number of changes; 0 = steady).
static LedColor lit(const LedState& s) {
  for (uint32_t t = 4000; t < 8000; t += 10) { LedColor c = ledColor(s, t, 40); if (!(c == off)) return c; }
  return off;
}
static int blinks(const LedState& s) {
  int n = 0; LedColor last = ledColor(s, 4000, 40);
  for (uint32_t t = 4000; t < 8000; t += 10) { LedColor c = ledColor(s, t, 40); if (!(c == last)) n++; last = c; }
  return n;
}

int main() {
  LedState ok; ok.wifiOk = ok.panelOnline = true;
  CHECK(ledColor(ok, 100, 40) == red && ledColor(ok, 500, 40) == green && ledColor(ok, 900, 40) == blue);
  CHECK(lit(ok) == green && blinks(ok) == 0);
  LedState s = ok; s.zoneOpen = true; CHECK(lit(s) == green && blinks(s) >= 3 && blinks(s) <= 4);
  s.armed = true; CHECK(lit(s) == red && blinks(s) == 0);
  s.delay = true; CHECK(lit(s).g == 10 && blinks(s) > 15);
  s.showArmed = false; s.zoneOpen = false; CHECK(lit(s) == green && blinks(s) == 0);          // armed state hidden
  s = ok; s.panelOnline = false; CHECK(lit(s).r == 40 && lit(s).g == 20 && blinks(s) >= 3);
  s.wifiOk = false; CHECK(lit(s) == blue && blinks(s) == 0);
  s.apOpen = true; CHECK(lit(s) == blue && blinks(s) >= 3);
  s.babyware = true; CHECK(lit(s).r == 20 && lit(s).b == 40 && blinks(s) == 0);
  s.alarm = true; s.showArmed = false; CHECK(lit(s) == red && blinks(s) > 15);                // alarm beats the rest
  s.resetHeld = true; CHECK(lit(s).r == 40 && lit(s).g == 40 && lit(s).b == 40);
  CHECK(ledColor(s, 100, 40) == (LedColor{40, 40, 40}));                                      // also during the LED test
  printf("%d checks, %d failed\n", checks, failed);
  return failed != 0;
}
