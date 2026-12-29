// PC test of the main / second WiFi network choice (src/wifipick.h).
//   cl /std:c++17 /EHsc /I src test\wifipick\test_wifipick.cpp /Fe:wifipick.exe
//   g++ -std=c++17 -I src test/wifipick/test_wifipick.cpp -o wifipick
#include <cstdio>

#include "wifipick.h"

static int checks = 0, failed = 0;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)

// Simulated radio: a network that is up connects 3 s after the join.
struct Sim {
  WifiPicker p;
  uint32_t now;
  bool up[2] = {true, true};     // can be joined
  bool seen = true;              // main network shows up in a scan
  bool link = false, ap = false;
  uint32_t joined;
  int joins = 0, scans = 0, apOpened = 0;
  uint32_t offlineMs = 0;

  Sim(bool two, uint32_t start) : now(start), joined(start) { p.begin(now, two); }
  void join() { joins++; link = false; joined = now; }
  void run(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 100) {
      now += 100;
      int net = p.onSecond();
      if (!up[net]) link = false;
      else if (!link && now - joined >= 3000) link = true;
      if (!link) offlineMs += 100;
      if (link) ap = false;
      switch (p.tick(now, link, ap)) {
        case WifiPicker::Join: join(); break;
        case WifiPicker::OpenAp: ap = true; apOpened++; break;
        case WifiPicker::Scan: scans++; if (p.scanResult(now, seen)) join(); break;
        default: break;
      }
    }
  }
};

static void all(uint32_t start) {
  const uint32_t S = 1000, M = 60 * S;
  { Sim s(true, start); s.run(60 * M); CHECK(s.link && !s.p.onSecond() && s.joins == 0 && s.scans == 0 && !s.apOpened); }
  { // one network only: same as before - retry every 15 s, access point at 30 s
    Sim s(false, start); s.up[0] = false; s.run(29 * S); CHECK(!s.ap); s.run(2 * S); CHECK(s.ap);
    s.run(5 * M); CHECK(!s.p.onSecond() && s.apOpened == 1 && s.joins >= 18);
    s.up[0] = true; s.run(20 * S); CHECK(s.link && !s.ap); }
  { // main missing at start: second network within 20 s, own access point stays closed
    Sim s(true, start); s.up[0] = false; s.seen = false; s.run(20 * S);
    CHECK(s.link && s.p.onSecond() && !s.apOpened);
    s.run(60 * M); CHECK(s.link && s.joins == 1 && s.scans >= 11);
    s.up[0] = s.seen = true; s.run(6 * M); CHECK(s.link && !s.p.onSecond()); }
  { // main drops while running, short drop doesn't switch
    Sim s(true, start); s.run(M); s.up[0] = false; s.run(10 * S); s.up[0] = true; s.run(M);
    CHECK(s.link && !s.p.onSecond() && s.joins == 0);
    s.up[0] = false; s.run(20 * S); CHECK(s.link && s.p.onSecond()); }
  { // both gone: alternate, access point at 45 s, either one is picked up again
    Sim s(true, start); s.up[0] = s.up[1] = false; s.run(44 * S); CHECK(!s.ap); s.run(2 * S); CHECK(s.ap);
    s.run(10 * M); CHECK(s.apOpened == 1); s.up[1] = true; s.run(35 * S); CHECK(s.link && s.p.onSecond() && !s.ap);
    s.up[1] = false; s.up[0] = true; s.run(35 * S); CHECK(s.link && !s.p.onSecond()); }
  { // main visible but can't be joined (e.g. password changed): retries get rarer
    Sim s(true, start); s.up[0] = false; s.run(M); s.offlineMs = 0; s.run(24 * 60 * M);
    CHECK(s.scans >= 24 && s.scans <= 30 && s.offlineMs < 10 * M); s.run(M); CHECK(s.p.onSecond() && s.link); }
  { // a stable main network resets the wait
    Sim s(true, start); s.up[0] = false; s.run(3 * 60 * M); s.up[0] = true; s.run(61 * M); CHECK(!s.p.onSecond());
    s.run(15 * M); s.up[0] = false; s.run(M); CHECK(s.p.onSecond()); s.up[0] = true; s.run(6 * M); CHECK(!s.p.onSecond()); }
}

int main() {
  all(0);
  all(0xFFFFFFFFu - 40000u);  // millis() wraps around during the test
  printf("%d checks, %d failed\n", checks, failed);
  return failed != 0;
}
