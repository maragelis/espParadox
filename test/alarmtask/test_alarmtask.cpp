// PC stress test of the driver / view split (src/paradox.cpp, src/alarmlock.h): the driver runs
// in one thread against a simulated panel, a slow "main loop" uses the view in another.
//   Windows: cl /std:c++17 /EHsc /utf-8 /I test\alarmtask\mock /I src test\alarmtask\test_alarmtask.cpp src\paradox.cpp
//   Linux:   g++ -std=c++17 -pthread -Itest/alarmtask/mock -Isrc test/alarmtask/test_alarmtask.cpp src/paradox.cpp -o t && ./t
#include <atomic>
#include <thread>

#include "alarmlock.h"
#include "paradox.h"
#include "settings.h"

Settings cfg;
static int failures = 0;
static long long checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { failures++; if (failures < 20) printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

struct FakePanel {  // runs in the driver's thread
  HardwareSerial& port;
  uint8_t pattern = 0;
  std::atomic<bool> refuseEeprom{false};
  std::atomic<int> pgmPage{0};  // status page 7: 0 = answer, 1 = refuse, 2 = ignore
  std::atomic<int> pgmAsked{0};
  std::atomic<uint8_t> fw{6}, product{0x15};
  int events = 0, actions = 0, closes = 0;
  uint32_t lastEvent = 0;
  std::string label = "Zone label A    ";
  explicit FakePanel(HardwareSerial& p) : port(p) {}
  void send(uint8_t* m) {
    uint8_t s = 0;
    for (int i = 0; i < 36; i++) s += m[i];
    m[36] = s;
    port.toBridge.insert(port.toBridge.end(), m, m + 37);
  }
  void step() {
    while (port.toPanel.size() >= 37) {
      uint8_t q[37];
      for (auto& b : q) { b = port.toPanel.front(); port.toPanel.pop_front(); }
      uint8_t a[37] = {0};
      switch (q[0]) {
        case 0x5F: a[0] = 0x00; a[4] = product; a[5] = fw; send(a); break;
        case 0x00: a[0] = 0x10; send(a); break;
        case 0x40: actions++; a[0] = 0x40; send(a); break;
        case 0x70: closes++; break;
        case 0x50:
          a[0] = 0x50; a[2] = q[2]; a[3] = q[3];
          if (q[2] == 0x80) {
            // Bus module 2 lost, 16 tampered; repeater 2 lost; keypads 1 and 8 lost, 3 without AC.
            if (q[3] == 0) a[30] = 0x80;
            if (q[3] == 1) { a[10] = 0x02; a[12] = 0x06; a[27] = 0x04; a[29] = 0x02; }
            if (q[3] == 4) { a[21] = 7; a[25] = 9; }  // signals: repeater 2, keypad 4
            if (q[3] == 7) {
              pgmAsked++;
              if (pgmPage == 2) break;
              if (pgmPage == 1) { memset(a, 0, sizeof a); a[0] = 0x70; }
              else { a[4] = 0x20; a[5] = 0xDF; }  // output 1 on, 2 off
            }
            if (q[3] == 2 || q[3] == 3) { if (q[3] == 2) pattern++; memset(&a[4], pattern, 32); }  // one value for all 32 zones
          } else if (refuseEeprom) {
            memset(a, 0, sizeof a); a[0] = 0x70;
          } else {
            memcpy(&a[4], label.data(), 16); memcpy(&a[20], label.data(), 16);
          }
          send(a);
      }
    }
    if (events < 2000 && millis() - lastEvent >= 20) {  // numbered live events: 50 per second
      lastEvent = millis();
      uint8_t e[37] = {0};
      e[0] = 0xE0 | (events & 7); e[1] = 20; e[2] = 26; e[7] = 36; e[8] = events & 0xFF; e[9] = events >> 8;
      events++;
      send(e);
    }
  }
};

int main() {
  cfg.loginMethod = 0; cfg.pcPassword = "0000"; cfg.readLabels = true;
  HardwareSerial port;
  FakePanel sim(port);
  paradox::Panel driver, view;
  std::atomic<bool> stop{false};
  std::atomic<uint32_t> worstGap{0}, directEvents{0};
  driver.begin(port);
  driver.onEvent = [&](const paradox::Event&) { directEvents++; };
  view.attach(driver);
  CHECK(std::string(view.zone(0).label) == "Zone 01");  // defaults visible before the task runs

  int got = 0, expected = 0, order = 0, configReads = 0;
  view.onEvent = [&](const paradox::Event& e) {
    int n = e.sub | (e.partition << 8);
    if (n != expected) order++;
    expected = n + 1;
    got++;
    if (n % 25 == 0) view.beep();  // a handler that sends a command (refreshes the copy)
  };
  view.onConfigRead = [&](const paradox::PanelConfig& c) { configReads++; CHECK(c.labelsValid && !strncmp(c.zoneLabel[31], "Zone label", 10)); };

  std::thread task([&] {
    uint32_t last = millis();
    while (!stop) {
      uint32_t now = millis();
      if (now - last > worstGap) worstGap = now - last;
      last = now;
      { AlarmLock lock; sim.step(); driver.loop(); }
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  int sent = 0, loops = 0;
  int done = 0, parts = 0;
  uint32_t t0 = millis(), lastArm = 0, lastStall = t0;
  while (millis() - t0 < 15000) {
    view.sync();
    loops++;
    if (view.configReading()) {  // progress only goes forward, through all parts
      CHECK(view.configDone() >= done && view.configDone() < view.configTotal() && view.configPart() < 5);
      done = view.configDone();
      parts |= 1 << view.configPart();
    }
    uint8_t s = view.zone(0).status, g = view.zone(0).signal;
    for (int z = 1; z < paradox::kZones; z++) CHECK(view.zone(z).status == s && view.zone(z).signal == g);  // never half old, half new
    if (view.state() == paradox::LinkState::Online && millis() - lastArm > 700) { lastArm = millis(); if (view.armFull(0)) sent++; }
    if (millis() - lastStall > 1500) {  // slow web page / MQTT broker / HomeKit pairing
      std::this_thread::sleep_for(std::chrono::milliseconds(600));
      lastStall = millis();
    }
  }
  CHECK(view.state() == paradox::LinkState::Online && configReads == 1);
  CHECK(!view.configReading() && view.configDone() == view.configTotal() && done > 20 && (parts & 0x19) == 0x19);
  CHECK(view.configReads() == 1 && view.configFails() == 0);
  CHECK(view.pgmStatesKnown() && view.pgm(0).on && !view.pgm(1).on && !view.pgm(15).on && sim.pgmAsked > 3);
  CHECK(view.info().onboardPgms() == 2);
  {
    const auto& s = view.system();
    for (int i = 0; i < s.kModules; i++) {
      int want = i == 1 || i == 17 || i == 18 || i == 25 ? s.kLost : i == 15 ? s.kTamper : i == 20 ? s.kAcLoss : 0;
      CHECK(s.moduleFaults(i) == want && s.moduleSignal(i) == (i == 17 ? 7 : i == 21 ? 9 : 0));
      CHECK(((s.modulesSeen >> i) & 1) == (want || i == 21));
    }
  }
  sim.refuseEeprom = true;  // a refused read is reported and keeps the names
  CHECK(view.rereadConfig() && view.configReading() && !view.rereadConfig());
  std::this_thread::sleep_for(std::chrono::milliseconds(1000));
  view.sync();
  CHECK(!view.configReading() && view.configReads() == 1 && view.configFails() == 1);
  CHECK(!strncmp(view.zone(31).label, "Zone label", 10));
  view.disconnect();
  CHECK(view.stopped() && view.state() == paradox::LinkState::Disconnected);  // visible at once
  view.connect();
  std::this_thread::sleep_for(std::chrono::milliseconds(1000));
  view.sync();
  CHECK(view.state() == paradox::LinkState::Online);
  auto follow = [&](uint32_t ms) {  // keep reading events: the log holds only the last ones
    for (uint32_t t = millis(); millis() - t < ms;) { view.sync(); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
  };
  { AlarmLock lock; cfg.readLabels = false; }  // names were tested above
  // PGM page refused, ignored, or an old panel: no state, the link stays up, no more requests.
  for (int mode = 0; mode < 3; mode++) {
    if (mode < 2) sim.pgmPage = mode + 1; else { sim.pgmPage = 0; sim.fw = 5; }
    view.disconnect();
    sim.pgmAsked = 0;
    view.connect();
    follow(mode == 1 ? 9000 : 2500);
    CHECK(view.state() == paradox::LinkState::Online && !view.pgmStatesKnown());
    CHECK(sim.pgmAsked == (mode == 0 ? 1 : mode == 1 ? 3 : 0));
    CHECK(!view.configReading());
    uint8_t before = view.zone(0).status;
    follow(1500);
    CHECK(view.zone(0).status != before);  // the other pages go on
  }
  sim.product = 0x1A;  // SP4000: reports the outputs with firmware 5 too
  view.disconnect();
  view.connect();
  follow(2500);
  CHECK(view.pgmStatesKnown() && view.pgm(0).on && !view.pgm(1).on && view.info().onboardPgms() == 1);
  view.beginPassthrough();
  CHECK(view.passthrough());
  stop = true;
  task.join();
  sim.step();  // the close message sent just before the thread stopped
  view.sync();
  CHECK(order == 0 && got == (int)directEvents);  // nothing lost, doubled or reordered
  CHECK(got > 300);
  CHECK(sent > 10 && sim.actions >= sent);
  CHECK(sim.closes == 6);
  CHECK(worstGap < 300);  // the 600 ms stalls never held up the driver
  printf("%d loops, %d events, %d commands, longest driver gap %u ms\n", loops, got, sim.actions, (unsigned)worstGap);
  printf("%lld checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
