// Paradox MG/SP serial bridge for the TTGO T-Display.
//
//  - Talks to the panel's serial port (UART2) using the SPXXXX serial protocol
//  - Shows WiFi / panel connection info, zones and events on the built-in display
//  - Web UI + JSON API for status and control (see web.h)
//  - USB serial console (115200 baud, type "help")

#include <Arduino.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <time.h>

#include "alarmlock.h"
#include "captivedns.h"
#include "config.h"
#include "display.h"
#include "events.h"
#include "gsm.h"
#include "homekit.h"
#include "passthrough.h"
#include "mqtt.h"
#include "ota.h"
#include "net.h"
#include "paradox.h"
#include "settings.h"
#include "shortname.h"
#include "ssdp.h"
#include "statusled.h"
#include "version.h"
#include "zones.h"
#include "web.h"
#include "wifipick.h"

// The alarm task runs the panel link and the SMS modem at a higher priority than loop(), so a
// slow web page, MQTT broker or HomeKit pairing can't delay an alarm text. Everything in
// loop() uses `panel`, a copy of the driver's state refreshed by panel.sync().
static paradox::Panel panelDriver;
static paradox::Panel panel;
static TaskHandle_t alarmTaskHandle = nullptr;

static void alarmStep() {
  AlarmLock lock;
  panelDriver.loop();
  gsmLoop();
}

static void alarmTask(void*) {
  for (;;) {
    alarmStep();
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
static void memStep(const char* step);  // boot memory log (below)

// ---------------------------------------------------------------------------
// WiFi: station mode if configured (main + optional second network, see wifipick.h), with an
// access point fallback.

static bool apActive = false;
static WifiPicker picker;
static constexpr int kReturnRssi = -75;  // go back to the main network from this signal up

static bool staConfigured() { return cfg.wifiSsid.length() > 0; }
static const String& targetSsid() { return picker.onSecond() ? cfg.wifi2Ssid : cfg.wifiSsid; }

// While the access point is open every DNS name leads to the bridge: phones then show its page.
static WiFiUDP dnsUdp;

static void captiveDnsLoop() {
  IPAddress ap = WiFi.softAPIP();
  const uint8_t ip[4] = {ap[0], ap[1], ap[2], ap[3]};
  uint8_t buf[512];
  for (int i = 0; i < 8; i++) {
    int size = dnsUdp.parsePacket();
    if (size <= 0) return;
    int n = dnsUdp.read(buf, sizeof buf);
    IPAddress from = dnsUdp.remoteIP();
    if (size > (int)sizeof buf || n <= 0 || from[0] != ap[0] || from[1] != ap[1] || from[2] != ap[2]) continue;
    size_t len = captiveDnsReply(buf, n, sizeof buf, ip);
    if (!len) continue;
    dnsUdp.beginPacket(from, dnsUdp.remotePort());
    dnsUdp.write(buf, len);
    dnsUdp.endPacket();
  }
}

// Last IP number for the name suffix (0 = unknown yet -> no suffix).
static uint8_t hostOctet = 0;  // remembered / current IP number
static uint8_t nameOctet = 0;  // IP number the names in use were made with
static String hostName;

// base + "-<octet>", unless base already ends with it (e.g. typed as "paradox-84").
static String addSuffix(const String& base, uint8_t octet) {
  if (!octet) return base;
  String sfx = "-" + String(octet);
  return base.endsWith(sfx) ? base : base + sfx;
}

static String makeHostname(uint8_t octet) {
  nameOctet = octet;
  return addSuffix(cfg.hostname, octet);
}

String netHostname() { return hostName; }
String netSuffix() { return nameOctet ? "-" + String(nameOctet) : String(); }
String netWithSuffix(const String& base) { return addSuffix(base, nameOctet); }

static void loadHostOctet() {
  IPAddress ip;
  if (cfg.staticIp && ip.fromString(cfg.ip)) {
    hostOctet = ip[3];
  } else {
    Preferences p;
    p.begin("net", true);
    hostOctet = p.getUChar("octet", 0);
    p.end();
  }
  hostName = makeHostname(hostOctet);
}

static void startMdns() {
  shortNameRelease();
  if (!MDNS.begin(hostName.c_str())) return;
  MDNS.addService("http", "tcp", 80);
  // Dedicated service so apps (Homey, ...) can find the bridge: _paradox._tcp
  String mac = WiFi.macAddress();
  mac.replace(":", "");
  mac.toLowerCase();
  MDNS.addService("paradox", "tcp", 80);
  MDNS.addServiceTxt("paradox", "tcp", "id", mac);
  MDNS.addServiceTxt("paradox", "tcp", "version", FW_VERSION);
  MDNS.addServiceTxt("paradox", "tcp", "api", "/api/status");
}

// Connected: if the IP's last number differs from the remembered one, save it and rename.
static void checkHostOctet() {
  uint8_t octet = WiFi.localIP()[3];
  if (octet == hostOctet) return;
  // Second network: keep the main network's name, or the MQTT topics would change with it.
  if (picker.onSecond() && hostOctet) return;
  Preferences p;
  p.begin("net", false);
  p.putUChar("octet", octet);
  p.end();
  hostOctet = octet;
  if (cfg.homekitEnabled) {  // HomeSpan owns the mDNS services: rename at the next boot
    Serial.printf("[wifi] network name will be %s.local after the next reboot\n",
                  addSuffix(cfg.hostname, octet).c_str());
    return;
  }
  hostName = makeHostname(octet);  // also moves the MQTT base topic suffix
  shortNameRelease();
  MDNS.end();
  startMdns();
  Serial.printf("[wifi] network name now %s.local\n", hostName.c_str());
}

// Static IP (Settings -> WiFi): must be set before WiFi.begin(). DHCP otherwise, and always
// on the second network.
static void applyStaticIp() {
  if (!cfg.staticIp) return;
  if (picker.onSecond()) {
    WiFi.config(IPAddress(0, 0, 0, 0), IPAddress(0, 0, 0, 0), IPAddress(0, 0, 0, 0));  // back to DHCP
    return;
  }
  IPAddress ip, mask, gw, d1, d2;
  if (!ip.fromString(cfg.ip) || !mask.fromString(cfg.subnet) || !gw.fromString(cfg.gateway)) {
    Serial.println("[wifi] static IP settings invalid - using DHCP");
    return;
  }
  if (!d1.fromString(cfg.dns1)) d1 = gw;  // no DNS given: the router usually answers
  if (!d2.fromString(cfg.dns2)) d2 = IPAddress(0, 0, 0, 0);
  if (WiFi.config(ip, gw, mask, d1, d2))
    Serial.printf("[wifi] static IP %s, gateway %s, mask %s\n", cfg.ip.c_str(), cfg.gateway.c_str(), cfg.subnet.c_str());
  else
    Serial.println("[wifi] could not set the static IP - using DHCP");
}

static void joinWifi() {
  Serial.printf("[wifi] joining '%s'%s\n", targetSsid().c_str(), picker.onSecond() ? " (second network)" : "");
  applyStaticIp();
  WiFi.begin(targetSsid().c_str(), (picker.onSecond() ? cfg.wifi2Password : cfg.wifiPassword).c_str());
}

static void startAp() {
  WiFi.mode(staConfigured() ? WIFI_AP_STA : WIFI_AP);
  // An AP password shorter than 8 characters is invalid; fall back to an open AP.
  const char* pass = cfg.apPassword.length() >= 8 ? cfg.apPassword.c_str() : nullptr;
  WiFi.softAP(cfg.apSsid.c_str(), pass);
  dnsUdp.begin(53);
  apActive = true;
  Serial.printf("[wifi] access point '%s' at %s\n", cfg.apSsid.c_str(),
                WiFi.softAPIP().toString().c_str());
}

// ---- first set-up (captive portal page) ----

static constexpr uint32_t kTryMs = 25000;       // time to join
static constexpr uint32_t kHoldMs = 2 * 60000;  // access point stays open after joining
static bool trying = false, tryStarted = false, setupJoined = false;
static uint32_t tryMs = 0, tryBeginMs = 0, joinedMs = 0;
static String trySsid, tryPassword, setupError;
// Written by the WiFi event task.
static volatile uint8_t staReason = 0, staBadPassword = 0;
static volatile bool staDropped = false;

static bool setupHold() { return setupJoined && millis() - joinedMs < kHoldMs; }

NetSetup netSetup() {
  SetupState s = trying ? SetupState::Joining : setupHold() ? SetupState::Joined
                 : staConfigured() ? SetupState::Locked : SetupState::Open;
  return {s, trySsid, setupError};
}

void netSetupJoin(const String& ssid, const String& password) {
  if (trying || staConfigured()) return;
  trySsid = ssid;
  tryPassword = password;
  setupError = "";
  tryMs = millis();
  tryStarted = false;
  trying = true;
}

static void tryBegin() {
  staDropped = false;
  tryBeginMs = millis();
  WiFi.begin(trySsid.c_str(), tryPassword.c_str());
}

static void setupLoop() {
  if (!trying) return;
  uint32_t now = millis();
  if (!tryStarted) {
    if (now - tryMs < 700) return;  // let the page get its answer: joining can move the access point
    Serial.printf("[wifi] set-up page: trying '%s'\n", trySsid.c_str());
    tryStarted = true;
    staReason = staBadPassword = 0;
    WiFi.mode(WIFI_AP_STA);
    WiFi.setSleep(false);
    WiFi.setAutoReconnect(false);  // the retries are made here
    tryBegin();
    return;
  }
  if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == trySsid) {
    {
      AlarmLock lock;
      cfg.wifiSsid = trySsid;
      cfg.wifiPassword = tryPassword;
    }
    settingsSave();
    tryPassword = "";
    trying = false;
    setupJoined = true;
    joinedMs = now;
    WiFi.setAutoReconnect(true);
    picker.begin(now, cfg.wifi2Ssid.length() > 0);
    Serial.println("[wifi] network saved");
    return;
  }
  if (staBadPassword >= 3 || now - tryMs > kTryMs) {
    setupError = staBadPassword       ? "The bridge could not log in to this network. The password is probably wrong."
                 : staReason == 201   ? "The bridge can't find this network. Is it in range, and 2.4 GHz?"
                                      : "The bridge could not join this network. Try again, or move it closer to the router.";
    Serial.printf("[wifi] set-up page: could not join (reason %u)\n", staReason);
    trying = false;
    tryPassword = "";
    WiFi.disconnect(false, false);
    return;
  }
  if (staDropped && now - tryBeginMs > 1500) tryBegin();
}

void netBegin() {
  loadHostOctet();
  WiFi.setHostname(hostName.c_str());
  Serial.printf("[wifi] network name %s.local\n", hostName.c_str());
  {
    // Log why the station drops / fails to join (reason codes: esp_wifi_types.h,
    // e.g. 2 auth expired, 15 wrong password / handshake timeout, 201 network not found).
    WiFi.onEvent(
        [](WiFiEvent_t, WiFiEventInfo_t info) {
          uint8_t r = info.wifi_sta_disconnected.reason;
          staReason = r;
          if (r == 2 || r == 15 || r == 202 || r == 204) staBadPassword = staBadPassword + 1;
          staDropped = true;
          static uint32_t lastLog = 0;
          if (millis() - lastLog > 5000) {
            lastLog = millis();
            Serial.printf("[wifi] disconnected, reason %u\n", info.wifi_sta_disconnected.reason);
          }
        },
        ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  }
  if (staConfigured()) {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);  // more reliable joins / lower latency
    WiFi.setAutoReconnect(true);
    picker.begin(millis(), cfg.wifi2Ssid.length() > 0);
    joinWifi();
  } else {
    startAp();
  }
  configTzTime(cfg.tz.c_str(), cfg.ntpServer.c_str());
  startMdns();
}

void netLoop() {
  if (apActive) captiveDnsLoop();
  setupLoop();
  if (!staConfigured()) return;
  static bool wasConnected = false;
  static bool scanning = false;
  bool connected = WiFi.status() == WL_CONNECTED;
  // Just after a switch the old link can still be reported: check the name first.
  if (connected && !wasConnected && WiFi.SSID() != targetSsid()) connected = false;
  if (connected) {
    if (!wasConnected) {
      Serial.printf("[wifi] connected to '%s', IP %s\n", targetSsid().c_str(), WiFi.localIP().toString().c_str());
      checkHostOctet();
      if (millis() < 60000) memStep("wifi connected");
    }
    if (apActive && !setupHold()) {
      dnsUdp.stop();
      WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_STA);
      apActive = false;
    }
  }
  wasConnected = connected;
  shortNameLoop(connected, cfg.hostname, hostName);

  auto rejoin = [] {
    WiFi.disconnect(false, false);
    joinWifi();
    wasConnected = false;
  };
  if (scanning) {  // looking for the main network, in the background
    int n = WiFi.scanComplete();
    if (n != WIFI_SCAN_RUNNING) {
      scanning = false;
      bool usable = false;
      for (int i = 0; i < n; i++)
        if (WiFi.SSID(i) == cfg.wifiSsid && WiFi.RSSI(i) >= kReturnRssi) usable = true;
      WiFi.scanDelete();
      if (connected && !passthroughMode() && picker.scanResult(millis(), usable)) {
        Serial.println("[wifi] the main network is back");
        rejoin();
        return;
      }
    }
  }
  // Auto-reconnect doesn't retry after a failed first join, so the picker does.
  switch (picker.tick(millis(), connected, apActive)) {
    case WifiPicker::Join:
      rejoin();
      break;
    case WifiPicker::OpenAp:
      Serial.println("[wifi] can't join a network, starting access point (still retrying)");
      startAp();
      break;
    case WifiPicker::Scan:
      if (!passthroughMode())  // don't disturb a BabyWare session
        scanning = WiFi.scanNetworks(true, false, false, 200, 0, cfg.wifiSsid.c_str()) == WIFI_SCAN_RUNNING;
      break;
    case WifiPicker::None:
      break;
  }
}

bool netApActive() { return apActive; }

NetInfo netInfo() {
  NetInfo n;
  n.staConfigured = staConfigured();
  n.staConnected = WiFi.status() == WL_CONNECTED;
  n.apActive = apActive;
  n.ssid = n.staConnected ? WiFi.SSID() : String();
  n.ip = n.staConnected ? WiFi.localIP().toString() : String();
  n.rssi = n.staConnected ? WiFi.RSSI() : 0;
  n.gateway = n.staConnected ? WiFi.gatewayIP().toString() : String();
  n.subnet = n.staConnected ? WiFi.subnetMask().toString() : String();
  n.dns1 = n.staConnected ? WiFi.dnsIP(0).toString() : String();
  n.dns2 = n.staConnected ? WiFi.dnsIP(1).toString() : String();
  n.apSsid = cfg.apSsid;
  n.apPassword = cfg.apPassword.length() >= 8 ? cfg.apPassword : String("(open)");
  n.wantedSsid = targetSsid();
  n.onSecond = picker.onSecond();
  n.apIp = apActive ? WiFi.softAPIP().toString() : String();
  n.timeValid = time(nullptr) > 1700000000;
  return n;
}

// ---------------------------------------------------------------------------
// USB serial console

static void printHelp() {
  Serial.println(
      "Paradox bridge v" FW_VERSION "\nCommands:\n"
      "  status                  panel / link / partition summary\n"
      "  zones                   all zones\n"
      "  events                  recent events\n"
      "  json                    full status JSON\n"
      "  arm <1|2> <full|stay|sleep>\n"
      "  disarm <1|2>\n"
      "  bypass <zone 1-32>      toggle bypass\n"
      "  pgms                    PGM outputs\n"
      "  pgm <1-16> <on|off>\n"
      "  read <hex address>      show 32 bytes of panel memory (0010-07E0, 8000-8008; read only)\n"
      "  zone <1-32> <auto|enabled|disabled> [name]   local only, never sent to the panel\n"
      "  reread                  re-read the panel configuration (EEPROM reads only)\n"
      "  panel <connect|disconnect>  close / reopen the panel session\n"
      "  beep\n"
      "  time                    set panel clock from NTP\n"
      "  raw <on|off>            hex dump serial frames\n"
      "  gsm [test|call]         SMS modem status / test SMS / test call to all numbers\n"
      "  config                  show saved settings (passwords hidden)\n"
      "  config reset            erase saved settings and reboot to config.h defaults\n"
      "  reboot");
}

static void printStatus() {
  const auto& i = panel.info();
  NetInfo n = netInfo();
  Serial.printf("WiFi: %s %s  AP: %s %s\n", n.staConnected ? n.ssid.c_str() : "-", n.ip.c_str(),
                n.apActive ? cfg.apSsid.c_str() : "off", n.apIp.c_str());
  Serial.printf("Link: %s %s  rx=%lu tx=%lu bad=%lu\n", paradox::linkStateName(panel.state()),
                panel.lastError(), (unsigned long)panel.framesRx(), (unsigned long)panel.framesTx(),
                (unsigned long)panel.checksumErrors());
  if (i.valid)
    Serial.printf("Panel: %s fw %u.%u.%u id %02X%02X  alarm=%d\n", i.model(), i.fwVersion,
                  i.fwRevision, i.fwBuild, i.panelId[0], i.panelId[1], panel.systemAlarm());
  for (int p = 0; p < paradox::kPartitions; p++) {
    const auto& a = panel.partition(p);
    Serial.printf("Area %d '%s': %s%s%s%s%s\n", p + 1, a.label, a.modeName(), a.changing() ? " -> " : "",
                  a.changing() ? a.targetName() : "", a.ready() ? " ready" : "", a.inAlarm() ? " ALARM" : "");
  }
  const char* t[32];
  int nt = listTroubles(panel.system(), t, 32);
  for (int k = 0; k < nt; k++) Serial.printf("Trouble: %s\n", t[k]);
  for (int k = 0; k < paradox::SystemStatus::kModules; k++) {
    if (!(panel.system().modulesSeen & (1UL << k))) continue;
    uint8_t f = panel.system().moduleFaults(k);
    char name[24];
    moduleName(k, name, sizeof name);
    Serial.printf("%s:%s%s%s%s%s\n", name, f & 1 ? " no contact" : "", f & 2 ? " tamper" : "", f & 4 ? " AC loss" : "",
                  f & 8 ? " low battery" : "", f ? "" : " OK");
  }
  if (alarmTaskHandle)
    Serial.printf("Alarm task: %u bytes of stack never used\n", (unsigned)uxTaskGetStackHighWaterMark(alarmTaskHandle));
  if (panel.lastAction()[0]) Serial.printf("Last action: %s\n", panel.lastAction());
}

static void printZones() {
  for (int z = 0; z < paradox::kZones; z++) {
    const auto& s = panel.zone(z);
    Serial.printf("%2d %-8s %-16s %-22s area %u  %s%s%s%s%s sig=%u\n", z + 1,
                  zoneEnabled(z) ? zoneModeName(zoneMode(z)) : "OFF", zoneName(z),
                  paradox::zoneDefinitionName(s.definition), s.partitionMask(), s.open ? "OPEN " : "closed",
                  s.alarm() ? " ALARM" : "", s.bypassed() ? " bypassed" : "",
                  s.tamper ? " tamper" : "", s.lowBattery ? " lowbatt" : "", s.signal);
  }
}

static void printPgms() {
  for (int g = 0; g < paradox::kPgms; g++) {
    const auto& s = panel.pgm(g);
    Serial.printf("%2d %-8s %-16s %s%s%s sig=%u\n", g + 1, pgmEnabled(g) ? zoneModeName(pgmMode(g)) : "OFF", pgmName(g),
                  !panel.pgmStatesKnown() ? "state not reported" : s.on ? "ON" : "off", s.tamper ? " tamper" : "",
                  s.rfSupervision ? " supervision" : "", s.signal);
  }
}

static void printEvents() {
  char text[96];
  for (int i = panel.eventCount() - 1; i >= 0; i--) {
    const auto& e = panel.event(i);
    describeEvent(panel, e, text, sizeof text);
    Serial.printf("%04u-%02u-%02u %02u:%02u  %s\n", e.year, e.month, e.day, e.hour, e.minute, text);
  }
}

static void report(bool ok) { Serial.println(ok ? "queued" : "failed (panel offline, busy or bad argument)"); }

static void handleCommand(String line) {
  line.trim();
  if (line.isEmpty()) return;
  char cmd[16] = "", a1[16] = "", a2[16] = "";
  sscanf(line.c_str(), "%15s %15s %15s", cmd, a1, a2);
  String c(cmd);
  int n1 = atoi(a1);

  if (c == "help" || c == "?") printHelp();
  else if (c == "status") printStatus();
  else if (c == "zones") printZones();
  else if (c == "pgms") printPgms();
  else if (c == "read" && a1[0]) report(panel.peek(strtoul(a1, nullptr, 16)));
  else if (c == "events") printEvents();
  else if (c == "json") {
    String s;
    buildStatusJson(s);
    Serial.println(s);
  } else if (c == "arm" && (n1 == 1 || n1 == 2)) {
    String m(a2);
    if (m == "stay") report(panel.armStay(n1 - 1));
    else if (m == "sleep") report(panel.armSleep(n1 - 1));
    else if (m == "full" || m.isEmpty()) report(panel.armFull(n1 - 1));
    else Serial.println("mode must be full, stay or sleep");
  } else if (c == "disarm" && (n1 == 1 || n1 == 2)) report(panel.disarm(n1 - 1));
  else if (c == "bypass" && n1 >= 1 && n1 <= 32) report(panel.bypass(n1 - 1));
  else if (c == "pgm" && n1 >= 1 && n1 <= 16) {
    String m(a2);
    report(m == "on" ? panel.pgmOn(n1 - 1) : m == "off" ? panel.pgmOff(n1 - 1) : false);
  } else if (c == "zone" && n1 >= 1 && n1 <= 32) {
    String m(a2);
    ZoneMode mode = m == "enabled" ? ZoneMode::Enabled : m == "disabled" ? ZoneMode::Disabled : ZoneMode::Auto;
    if (m != "auto" && m != "enabled" && m != "disabled") {
      Serial.println("mode must be auto, enabled or disabled");
      return;
    }
    // Name = everything after the mode word.
    String name;
    int pos = line.indexOf(a2);
    if (pos >= 0) {
      name = line.substring(pos + m.length());
      name.trim();
    }
    Serial.println(zoneSet(n1 - 1, name, mode, zoneSensor(n1 - 1)) ? "saved (bridge only)" : "name too long (max 32)");
  } else if (c == "panel" && String(a1) == "disconnect") {
    panel.disconnect();
    Serial.println("panel disconnected (type 'panel connect' to reconnect)");
  } else if (c == "panel" && String(a1) == "connect") {
    panel.connect();
    Serial.println("connecting");
  } else if (c == "reread") {
    report(panel.rereadConfig());
  } else if (c == "gsm") {
    GsmInfo g = gsmInfo();
    Serial.printf("modem: %s  queued %d  sent %lu  failed %lu%s\n", g.status.c_str(), g.queued, (unsigned long)g.sent,
                  (unsigned long)g.failed, g.locked ? "  SMS control locked" : "");
    if (a1[0]) {
      String m;
      gsmTest(String(a1) == "call", m);
      Serial.println(m);
    }
  } else if (c == "beep") report(panel.beep());
  else if (c == "time") {
    if (!netInfo().timeValid) {
      Serial.println("no NTP time yet");
      return;
    }
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    report(panel.setTime(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min));
  } else if (c == "config" && String(a1) == "reset") {
    settingsReset();
    Serial.println("settings erased, rebooting");
    delay(300);
    ESP.restart();
  } else if (c == "config") {
    Serial.printf(
        "wifi ssid '%s'  second '%s'  ap ssid '%s'  hostname '%s'  web user '%s'\n"
        "uart rx %u tx %u  login %s  labels %d\n"
        "ntp '%s'  tz '%s'  display %d\n",
        cfg.wifiSsid.c_str(), cfg.wifi2Ssid.c_str(), cfg.apSsid.c_str(), cfg.hostname.c_str(), cfg.webUser.c_str(),
        cfg.rxPin, cfg.txPin, cfg.loginMethod == 1 ? "user code" : "PC password", cfg.readLabels, cfg.ntpServer.c_str(),
        cfg.tz.c_str(), cfg.displayEnabled);
  } else if (c == "reboot") {
    ESP.restart();
  } else if (c == "raw") {
    panel.rawDump = String(a1) == "on";
    Serial.printf("raw dump %s\n", panel.rawDump ? "on" : "off");
  } else {
    Serial.println("unknown command, type 'help'");
  }
}

static void consoleLoop() {
  static String line;
  while (Serial.available()) {
    char ch = (char)Serial.read();
    if (ch == '\n' || ch == '\r') {
      handleCommand(line);
      line = "";
    } else if (line.length() < 80) {
      line += ch;
    }
  }
}

// ---------------------------------------------------------------------------

// Boot memory log: free heap after each start-up step and how much that step took.
static String bootMem;  // same lines, for /api/status (memory.boot)
String memBootLog() { return bootMem; }

static void memStep(const char* step) {
  static uint32_t last = 0;
  uint32_t now = ESP.getFreeHeap();
  bootMem += String(step) + ": " + String(now / 1024) + " KB free";
  if (last) bootMem += " (" + String(((int)now - (int)last) / 1024) + " KB)";
  bootMem += "\n";
  if (last) Serial.printf("[mem] %-22s free %6u  (%+d)\n", step, now, (int)(now - last));
  else Serial.printf("[mem] %-22s free %6u\n", step, now);
  last = now;
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=== Paradox serial bridge v" FW_VERSION " ===");

  memStep("start");
  settingsLoad();
  pinMode(BUTTON_RESET, INPUT_PULLUP);
  Serial.printf("Board: %s\n", cfg.displayEnabled ? "TTGO T-Display (display on)" : CONFIG_IDF_TARGET " (no display)");
#if CONFIG_IDF_TARGET_ESP32S3
  Serial.printf("Flash: %u MB  PSRAM: %u KB\n", (unsigned)(ESP.getFlashChipSize() >> 20), (unsigned)(ESP.getPsramSize() >> 10));
#endif

  displayBegin();  // does nothing when the display is disabled
  memStep("display");

  Serial2.setRxBufferSize(2048);  // ~2 s of panel data (default 256 bytes: ~0.25 s)
  Serial2.begin(PARADOX_BAUD, SERIAL_8N1, cfg.rxPin, cfg.txPin);
  panelDriver.begin(Serial2);
  panelDriver.onEvent = gsmEvent;  // straight from the alarm task
  panel.attach(panelDriver);
  zonesBegin(panel);  // local zone settings + cached panel configuration
  panel.onEvent = [](const paradox::Event& e) {
    char text[96];
    describeEvent(panel, e, text, sizeof text);
    Serial.printf("[event] %02u:%02u %s (group %u sub %u area %u)\n", e.hour, e.minute, text, e.group,
                  e.sub, e.partition);
    mqttPublishEvent(e);
  };
  memStep("panel + zones");

  gsmBegin(panelDriver);
  // Started before WiFi: the panel link and SMS don't need it.
  xTaskCreateUniversal(alarmTask, "alarm", 8192, nullptr, 3, &alarmTaskHandle, ARDUINO_RUNNING_CORE);
  if (!alarmTaskHandle) Serial.println("[alarm] could not start the task - running in the main loop");
  memStep("gsm + alarm task");

  netBegin();
  memStep("wifi + mdns");
  webBegin(panel);
  memStep("web server");
  mqttBegin(panel);
  memStep("mqtt");
  homekitBegin(panel);  // only if chosen in Settings -> Smart home
  memStep("homekit");
  passthroughBegin(panel, Serial2);  // BabyWare pass-through (off until switched on)
  otaBegin();
  memStep("babyware + ota");
  statusLedBegin();
  Serial.println("Type 'help' for console commands.");
}

// Recovery on any ESP32 board: press BOOT (GPIO0) within 5 s after power-on / restart
// and hold it for 10 s to erase saved settings and reboot with the config.h defaults.
// A press later during normal operation never resets.
static void resetButtonLoop() {
  static uint32_t downSince = 0;
  static uint32_t lastShown = 0;
  if (digitalRead(BUTTON_RESET) == LOW) {
    if (!downSince) {
      if (millis() > RESET_WINDOW_MS) return;  // not at start-up: ignore
      downSince = millis() | 1;
      Serial.println("[settings] reset button held at start-up - keep holding 10 s to erase settings");
    }
    uint32_t held = millis() - downSince;
    statusLedResetHeld(true);
    if (held / 1000 != lastShown) {
      lastShown = held / 1000;
      char msg[40];
      snprintf(msg, sizeof msg, "Hold for reset: %lu s", (unsigned long)((RESET_HOLD_MS - held + 999) / 1000));
      displayMessage(msg);
    }
    if (held >= RESET_HOLD_MS) {
      Serial.println("[settings] reset button held - erasing settings and rebooting");
      settingsReset();
      displayMessage("Settings reset - rebooting");
      delay(1500);
      ESP.restart();
    }
  } else if (downSince) {
    downSince = 0;
    statusLedResetHeld(false);
    lastShown = 0;
    Serial.println("[settings] reset cancelled (button released)");
    displayMessage("Reset cancelled");
  }
}

void loop() {
  if (!alarmTaskHandle) alarmStep();
  panel.sync();  // fresh copy of the panel state; new events -> console, MQTT
  resetButtonLoop();
  netLoop();
  passthroughLoop();
  webLoop();
  ssdpLoop(WiFi.status() == WL_CONNECTED);
  consoleLoop();
  statusLedLoop(panel);
  if (passthroughMode()) {
    // BabyWare mode: panel driver, MQTT, HomeKit, network OTA and display pages stay
    // stopped until the bridge reboots.
    displayLoop(panel);  // backlight button only (notice is frozen)
    return;
  }
  otaLoop();
  mqttLoop();
  homekitLoop();
  displayLoop(panel);
}
