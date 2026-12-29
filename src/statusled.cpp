#include "statusled.h"

#include "config.h"

#if !HAS_RGB_LED

void statusLedBegin() {}
void statusLedLoop(const paradox::Panel&) {}
void statusLedResetHeld(bool) {}
void statusLedUpdating() {}

#else

#include <WiFi.h>

#include "ledcolor.h"
#include "net.h"
#include "passthrough.h"
#include "settings.h"
#include "zones.h"

namespace {
constexpr uint8_t kBrightness[] = {6, 25, 100};  // low, medium, high (of 255: these LEDs are bright)
uint32_t startMs = 0;
bool resetHeld = false;

uint8_t brightness() { return kBrightness[cfg.ledBrightness < 3 ? cfg.ledBrightness : 1]; }

// The LED keeps its colour by itself; send it again every 2 s in case it missed one.
void show(LedColor c) {
  static LedColor last = {0, 0, 0};
  static uint32_t sentMs = 0;
  if (sentMs && c == last && millis() - sentMs < 2000) return;
  last = c;
  sentMs = millis() | 1;
  neopixelWrite(cfg.ledPin, c.r, c.g, c.b);
}
}  // namespace

void statusLedBegin() {
  startMs = millis();
  show({0, 0, 0});  // also when switched off: it can still be lit from before a restart
}

void statusLedResetHeld(bool held) { resetHeld = held; }

void statusLedUpdating() {
  if (cfg.ledEnabled) show({(uint8_t)(brightness() / 2), 0, brightness()});
}

void statusLedLoop(const paradox::Panel& p) {
  static uint32_t lastMs = 0;
  if (!cfg.ledEnabled || millis() - lastMs < 40) return;
  lastMs = millis();
  LedState s;
  s.resetHeld = resetHeld;
  s.babyware = passthroughMode();
  s.apOpen = netApActive();
  s.wifiOk = WiFi.status() == WL_CONNECTED;
  s.panelOnline = p.state() == paradox::LinkState::Online;
  s.showArmed = cfg.ledMode == 2;
  if (s.panelOnline) {
    for (int i = 0; i < paradox::kPartitions; i++) {
      const auto& a = p.partition(i);
      s.alarm |= a.audibleAlarm() || a.fireAlarm();  // a silent alarm must not be visible
      s.armed |= a.armed() || a.stayArmed() || a.sleepArmed();
      s.delay |= a.entryDelay() || a.exitDelay();
    }
    for (int z = 0; z < paradox::kZones; z++) s.zoneOpen |= zoneEnabled(z) && p.zone(z).open;
  }
  show(ledColor(s, millis() - startMs, brightness()));
}

#endif  // HAS_RGB_LED
