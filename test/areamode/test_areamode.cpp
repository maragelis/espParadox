// PC test of the area mode tracking (src/areamode.h).
//   cl /std:c++17 /EHsc /I src test\areamode\test_areamode.cpp /Fe:areamode.exe
//   g++ -std=c++17 -I src test/areamode/test_areamode.cpp -o areamode
#include <cstdio>

#include "areamode.h"

static int checks = 0, failed = 0;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)

static AreaMode a;
// Status bytes in, expected mode and target out.
static bool step(uint8_t b0, uint8_t b1, ArmMode mode, ArmMode target) {
  uint8_t raw[4] = {b0, b1, 0, 0};
  a.update(raw);
  return a.mode() == mode && a.target() == target && a.changing() == (mode != target);
}

int main() {
  const ArmMode Off = ArmMode::Disarmed, Stay = ArmMode::Stay, Sleep = ArmMode::Sleep, Full = ArmMode::Full;

  // As recorded: disarmed -> full -> sleep -> full -> sleep -> disarmed
  CHECK(step(0x00, 0x00, Off, Off));
  CHECK(step(0x00, 0x01, Off, Full));
  CHECK(step(0x01, 0x00, Full, Full));
  CHECK(step(0x02, 0x01, Full, Sleep));
  CHECK(step(0x02, 0x01, Full, Sleep));
  CHECK(step(0x03, 0x00, Sleep, Sleep));
  CHECK(step(0x00, 0x01, Sleep, Full));
  CHECK(step(0x01, 0x00, Full, Full));
  CHECK(step(0x02, 0x01, Full, Sleep));
  CHECK(step(0x03, 0x00, Sleep, Sleep));
  CHECK(step(0x00, 0x00, Off, Off));

  // Disarmed during the exit delay of a change: disarmed at once, and arming again starts there
  CHECK(step(0x01, 0x00, Full, Full));
  CHECK(step(0x02, 0x01, Full, Sleep));
  CHECK(step(0x00, 0x00, Off, Off));
  CHECK(step(0x02, 0x01, Off, Sleep));
  CHECK(step(0x00, 0x00, Off, Off));
  // Leftover mode bits without "armed" and without an exit delay are a disarm too
  CHECK(step(0x03, 0x00, Sleep, Sleep));
  CHECK(step(0x02, 0x00, Off, Off));

  // Stay, other bits set (alarm / strobe, entry delay, alarm memory), target changed half-way
  CHECK(step(0x05, 0x00, Stay, Stay));
  CHECK(step(0x02, 0x05, Stay, Sleep));
  CHECK(step(0x00, 0x05, Stay, Full));
  CHECK(step(0x51, 0x86, Full, Full));

  // Panel lost while armed; it comes back in an exit delay: don't claim it is still armed
  a.forget();
  CHECK(a.mode() == Full);
  CHECK(step(0x02, 0x01, Off, Sleep));
  CHECK(step(0x03, 0x00, Sleep, Sleep));
  a.forget();
  CHECK(step(0x03, 0x00, Sleep, Sleep));
  CHECK(step(0x00, 0x01, Sleep, Full));

  printf("%d checks, %d failed\n", checks, failed);
  return failed != 0;
}
