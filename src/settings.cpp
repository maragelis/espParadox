#include "settings.h"

#include <IPAddress.h>
#include <Preferences.h>

#include "config.h"
#include "gsm.h"

Settings cfg;

namespace {
constexpr const char* kNs = "bridge";
// Every NVS key settingsSave() writes (used to detect a partial set).
constexpr const char* kKeys[] = {"wifiSsid", "wifiPass", "apSsid",   "apPass",   "hostname", "webUser",  "webPass",
                                 "rxPin",    "txPin",    "pcPass",   "labels",   "ntp",
                                 "tz",       "display",  "mqttOn",   "mqttHost", "mqttPort", "mqttUser", "mqttPass",
                                 "mqttBase", "mqttCtl",  "haDisc",   "haPrefix", "otaNet",   "mqttRetZ", "mqttRetP", "staticIp", "ip",       "subnet",   "gateway",  "dns1",     "dns2",     "loginMeth", "userCode", "hkOn",     "hkCode",   "ptPort",   "ipPass",
                                 "gsmOn", "gsmRx", "gsmTx", "gsmNums", "gsmCall", "gsmArm", "gsmStat", "gsmCtl", "gsmPin", "wifi2Ssid", "wifi2Pass", "ledOn", "ledMode", "ledPin", "ledBri", "ssdp"};
#if CONFIG_IDF_TARGET_ESP32S3
// Excluded: 0/3/45/46 (strapping), 19/20 (USB), 26-37 (flash + 8 MB PSRAM), 43/44 (USB-UART),
// 38/48 (RGB LED, depending on the board version).
constexpr uint8_t kOutputPins[] = {1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 21, 39, 40, 41, 42, 47};
#else
// Usable on any ESP32 board. Excluded: 0/1/3 (boot button, USB serial),
// 6-11 (flash), 12 (strapping: idle-high panel TX would break boot).
constexpr uint8_t kOutputPins[] = {2, 13, 15, 17, 21, 22, 25, 26, 27, 32, 33};
constexpr uint8_t kInputOnlyPins[] = {36, 39};
// Used by the T-Display (screen, backlight, ADC, buttons) - free when the display is off.
constexpr uint8_t kDisplayOutputPins[] = {4, 5, 14, 16, 18, 19, 23};
constexpr uint8_t kDisplayInputPins[] = {34, 35};
#endif

template <size_t N>
bool inList(const uint8_t (&list)[N], int pin) {
  for (uint8_t p : list)
    if (p == pin) return true;
  return false;
}
}  // namespace

#if CONFIG_IDF_TARGET_ESP32S3
bool settingsPinReservedByDisplay(int) { return false; }
bool settingsTxPinValid(int pin, bool) { return inList(kOutputPins, pin); }
bool settingsRxPinValid(int pin, bool) { return inList(kOutputPins, pin); }
#else
bool settingsPinReservedByDisplay(int pin) {
  return inList(kDisplayOutputPins, pin) || inList(kDisplayInputPins, pin);
}

bool settingsTxPinValid(int pin, bool displayEnabled) {
  return inList(kOutputPins, pin) || (!displayEnabled && inList(kDisplayOutputPins, pin));
}

bool settingsRxPinValid(int pin, bool displayEnabled) {
  return settingsTxPinValid(pin, displayEnabled) || inList(kInputOnlyPins, pin) ||
         (!displayEnabled && inList(kDisplayInputPins, pin));
}

#endif

void settingsLoad() {
  Preferences p;
  p.begin(kNs, true);  // read-only; keys that are missing return the default
  cfg.wifiSsid = p.getString("wifiSsid", WIFI_SSID);
  cfg.wifiPassword = p.getString("wifiPass", WIFI_PASSWORD);
  cfg.wifi2Ssid = p.getString("wifi2Ssid", WIFI2_SSID);
  cfg.wifi2Password = p.getString("wifi2Pass", WIFI2_PASSWORD);
  cfg.apSsid = p.getString("apSsid", AP_SSID);
  cfg.apPassword = p.getString("apPass", AP_PASSWORD);
  cfg.hostname = p.getString("hostname", HOSTNAME);
  cfg.networkVisible = p.getBool("ssdp", true);
  cfg.staticIp = p.getBool("staticIp", WIFI_STATIC_IP);
  cfg.ip = p.getString("ip", WIFI_IP);
  cfg.subnet = p.getString("subnet", WIFI_SUBNET);
  cfg.gateway = p.getString("gateway", WIFI_GATEWAY);
  cfg.dns1 = p.getString("dns1", WIFI_DNS1);
  cfg.dns2 = p.getString("dns2", WIFI_DNS2);
  cfg.webUser = p.getString("webUser", WEB_USER);
  cfg.webPassword = p.getString("webPass", WEB_PASSWORD);
  cfg.rxPin = p.getUChar("rxPin", PARADOX_RX_PIN);
  cfg.txPin = p.getUChar("txPin", PARADOX_TX_PIN);
  cfg.pcPassword = p.getString("pcPass", PARADOX_PC_PASSWORD);
  cfg.loginMethod = p.getUChar("loginMeth", PARADOX_LOGIN_METHOD) == 1 ? 1 : 0;
  cfg.userCode = p.getString("userCode", PARADOX_USER_CODE);
  cfg.readLabels = p.getBool("labels", PARADOX_READ_LABELS);
  cfg.ntpServer = p.getString("ntp", NTP_SERVER);
  cfg.tz = p.getString("tz", TZ_INFO);
  cfg.displayEnabled = HAS_DISPLAY && p.getBool("display", DISPLAY_ENABLED);
  cfg.ledMode = p.getUChar("ledMode", LED_MODE);
  cfg.ledEnabled = p.getBool("ledOn", LED_ENABLED && cfg.ledMode != 0);
  if (cfg.ledMode == 0) cfg.ledMode = LED_MODE;  // 1.28.0 stored "off" as mode 0
  cfg.ledPin = p.getUChar("ledPin", LED_PIN);
  cfg.ledBrightness = p.getUChar("ledBri", LED_BRIGHTNESS);
  cfg.mqttEnabled = p.getBool("mqttOn", MQTT_ENABLED);
  cfg.homekitEnabled = p.getBool("hkOn", HOMEKIT_ENABLED);
  cfg.passthroughPort = p.getUShort("ptPort", PASSTHROUGH_PORT);
  cfg.ip150Password = p.getString("ipPass", IP150_PASSWORD);
  cfg.homekitCode = p.getString("hkCode", "");
  cfg.mqttHost = p.getString("mqttHost", MQTT_HOST);
  cfg.mqttPort = p.getUShort("mqttPort", MQTT_PORT);
  cfg.mqttUser = p.getString("mqttUser", MQTT_USER);
  cfg.mqttPassword = p.getString("mqttPass", MQTT_PASSWORD);
  cfg.mqttBase = p.getString("mqttBase", MQTT_BASE_TOPIC);
  cfg.mqttAllowControl = p.getBool("mqttCtl", MQTT_ALLOW_CONTROL);
  cfg.mqttRetainZones = p.getBool("mqttRetZ", MQTT_RETAIN_ZONES);
  cfg.mqttRetainPanel = p.getBool("mqttRetP", MQTT_RETAIN_PANEL);
  cfg.haDiscovery = p.getBool("haDisc", MQTT_HA_DISCOVERY);
  cfg.haPrefix = p.getString("haPrefix", MQTT_HA_PREFIX);
  cfg.gsmEnabled = p.getBool("gsmOn", GSM_ENABLED);
  cfg.gsmRxPin = p.getUChar("gsmRx", GSM_RX_PIN);
  cfg.gsmTxPin = p.getUChar("gsmTx", GSM_TX_PIN);
  cfg.gsmNumbers = p.getString("gsmNums", GSM_NUMBERS);
  cfg.gsmCall = p.getBool("gsmCall", GSM_CALL);
  cfg.gsmArmEvents = p.getBool("gsmArm", GSM_ARM_EVENTS);
  cfg.gsmStatusCmd = p.getBool("gsmStat", GSM_STATUS_CMD);
  cfg.gsmControl = p.getBool("gsmCtl", GSM_CONTROL);
  cfg.gsmPin = p.getString("gsmPin", GSM_PIN);
  cfg.otaNetwork = p.getBool("otaNet", OTA_NETWORK_ENABLED);
  bool complete = true;
  for (const char* k : kKeys)
    if (!p.isKey(k)) complete = false;
  p.end();

  // Guard against a bad saved pin locking up the UART.
  if (!settingsRxPinValid(cfg.rxPin, cfg.displayEnabled)) cfg.rxPin = PARADOX_RX_PIN;
  if (!settingsTxPinValid(cfg.txPin, cfg.displayEnabled) || cfg.txPin == cfg.rxPin)
    cfg.txPin = PARADOX_TX_PIN;

  // First boot (or first boot of a firmware that added settings): store every
  // value now, so a later firmware with different config.h defaults can't change it.
  if (!complete) {
    settingsSave();
    Serial.println("[settings] stored the full settings set in flash");
  }
}

void settingsSave() {
  Preferences p;
  p.begin(kNs, false);
  p.putString("wifiSsid", cfg.wifiSsid);
  p.putString("wifiPass", cfg.wifiPassword);
  p.putString("wifi2Ssid", cfg.wifi2Ssid);
  p.putString("wifi2Pass", cfg.wifi2Password);
  p.putString("apSsid", cfg.apSsid);
  p.putString("apPass", cfg.apPassword);
  p.putString("hostname", cfg.hostname);
  p.putBool("ssdp", cfg.networkVisible);
  p.putBool("staticIp", cfg.staticIp);
  p.putString("ip", cfg.ip);
  p.putString("subnet", cfg.subnet);
  p.putString("gateway", cfg.gateway);
  p.putString("dns1", cfg.dns1);
  p.putString("dns2", cfg.dns2);
  p.putString("webUser", cfg.webUser);
  p.putString("webPass", cfg.webPassword);
  p.putUChar("rxPin", cfg.rxPin);
  p.putUChar("txPin", cfg.txPin);
  p.putString("pcPass", cfg.pcPassword);
  p.putUChar("loginMeth", cfg.loginMethod);
  p.putString("userCode", cfg.userCode);
  p.remove("sourceId");  // no longer settings (follow the login method)
  p.remove("userId");
  p.putBool("labels", cfg.readLabels);
  p.putString("ntp", cfg.ntpServer);
  p.putString("tz", cfg.tz);
  p.putBool("display", cfg.displayEnabled);
  p.putBool("ledOn", cfg.ledEnabled);
  p.putUChar("ledMode", cfg.ledMode);
  p.putUChar("ledPin", cfg.ledPin);
  p.putUChar("ledBri", cfg.ledBrightness);
  p.putBool("mqttOn", cfg.mqttEnabled);
  p.putBool("hkOn", cfg.homekitEnabled);
  p.putUShort("ptPort", cfg.passthroughPort);
  p.putString("ipPass", cfg.ip150Password);
  p.putString("hkCode", cfg.homekitCode);
  p.putString("mqttHost", cfg.mqttHost);
  p.putUShort("mqttPort", cfg.mqttPort);
  p.putString("mqttUser", cfg.mqttUser);
  p.putString("mqttPass", cfg.mqttPassword);
  p.putString("mqttBase", cfg.mqttBase);
  p.putBool("mqttCtl", cfg.mqttAllowControl);
  p.putBool("mqttRetZ", cfg.mqttRetainZones);
  p.putBool("mqttRetP", cfg.mqttRetainPanel);
  p.putBool("haDisc", cfg.haDiscovery);
  p.putString("haPrefix", cfg.haPrefix);
  p.putBool("gsmOn", cfg.gsmEnabled);
  p.putUChar("gsmRx", cfg.gsmRxPin);
  p.putUChar("gsmTx", cfg.gsmTxPin);
  p.putString("gsmNums", cfg.gsmNumbers);
  p.putBool("gsmCall", cfg.gsmCall);
  p.putBool("gsmArm", cfg.gsmArmEvents);
  p.putBool("gsmStat", cfg.gsmStatusCmd);
  p.putBool("gsmCtl", cfg.gsmControl);
  p.putString("gsmPin", cfg.gsmPin);
  p.putBool("otaNet", cfg.otaNetwork);
  p.end();
}

void settingsReset() {
  Preferences p;
  p.begin(kNs, false);
  p.clear();
  p.end();
}

// ---- validation -------------------------------------------------------------

namespace {
bool isHex4(const String& s) {
  if (s.length() != 4) return false;
  for (char c : s)
    if (!isxdigit((unsigned char)c)) return false;
  return true;
}

bool isHostname(const String& s) {
  if (s.isEmpty() || s.length() > 32) return false;
  for (char c : s)
    if (!(isalnum((unsigned char)c) || c == '-')) return false;
  return true;
}

bool parseIp(const String& s, IPAddress& out) { return s.length() && out.fromString(s); }

// 255.255.255.0 style: ones followed by zeros, not all zeros.
bool isMask(const IPAddress& m) {
  uint32_t v = ((uint32_t)m[0] << 24) | ((uint32_t)m[1] << 16) | ((uint32_t)m[2] << 8) | m[3];
  return v != 0 && ((~v + 1) & ~v) == 0;
}

uint32_t ipValue(const IPAddress& a) {
  return ((uint32_t)a[0] << 24) | ((uint32_t)a[1] << 16) | ((uint32_t)a[2] << 8) | a[3];
}

bool isTopic(const String& s, size_t maxLen) {
  return !s.isEmpty() && s.length() <= maxLen && s.indexOf('+') < 0 && s.indexOf('#') < 0;
}
}  // namespace

const char* settingsValidate(const Settings& n) {
  if (n.wifiSsid.length() > 32) return "WiFi name is longer than 32 characters";
  if (n.wifiPassword.length() && (n.wifiPassword.length() < 8 || n.wifiPassword.length() > 63))
    return "WiFi password must be 8-63 characters";
  if (n.wifi2Ssid.length()) {
    if (n.wifiSsid.isEmpty()) return "Second WiFi network: fill in the main network first";
    if (n.wifi2Ssid == n.wifiSsid) return "The second WiFi network must have another name than the main one";
    if (n.wifi2Ssid.length() > 32) return "Second WiFi name is longer than 32 characters";
    if (n.wifi2Password.length() && (n.wifi2Password.length() < 8 || n.wifi2Password.length() > 63))
      return "Second WiFi password must be 8-63 characters";
  }
  if (n.apSsid.isEmpty() || n.apSsid.length() > 32) return "Access point name must be 1-32 characters";
  if (n.apPassword.length() < 8 || n.apPassword.length() > 63) return "Access point password must be 8-63 characters";
  if (!isHostname(n.hostname)) return "Hostname: letters, digits and '-' only (max 32)";
  if (n.staticIp) {
    IPAddress ip, mask, gw, d;
    if (!parseIp(n.ip, ip)) return "Static IP: enter a valid IP address, e.g. 192.168.1.50";
    if (!parseIp(n.subnet, mask) || !isMask(mask)) return "Static IP: enter a valid subnet mask, e.g. 255.255.255.0";
    if (!parseIp(n.gateway, gw)) return "Static IP: enter a valid gateway (your router), e.g. 192.168.1.1";
    uint32_t m = ipValue(mask);
    if ((ipValue(ip) & m) != (ipValue(gw) & m)) return "Static IP: the IP address and the gateway must be in the same subnet";
    if ((ipValue(ip) & ~m) == 0 || (ipValue(ip) & ~m) == ~m) return "Static IP: that address is the subnet's network / broadcast address";
    if (ipValue(ip) == ipValue(gw)) return "Static IP: the IP address can't be the same as the gateway";
    if (n.dns1.length() && !parseIp(n.dns1, d)) return "Static IP: DNS server 1 isn't a valid IP address";
    if (n.dns2.length() && !parseIp(n.dns2, d)) return "Static IP: DNS server 2 isn't a valid IP address";
  }
  if (n.webUser.isEmpty()) return "Web user can't be empty";
  if (n.webPassword.length() < 4) return "Web password must be at least 4 characters";
  if (!settingsRxPinValid(n.rxPin, n.displayEnabled))
    return n.displayEnabled && settingsPinReservedByDisplay(n.rxPin)
               ? "RX pin is used by the display - pick another or turn the display off"
               : "Invalid RX pin";
  if (!settingsTxPinValid(n.txPin, n.displayEnabled))
    return n.displayEnabled && settingsPinReservedByDisplay(n.txPin)
               ? "TX pin is used by the display - pick another or turn the display off"
               : "Invalid TX pin";
  if (n.rxPin == n.txPin) return "RX and TX must be different pins";
  if (n.loginMethod == 0 && !isHex4(n.pcPassword)) return "PC password must be exactly 4 digits (0-9, A-F)";
  if (n.loginMethod == 1) {
    if (n.userCode.length() < 4 || n.userCode.length() > 6) return "User code must be 4 to 6 digits";
    for (char c : n.userCode)
      if (c < '0' || c > '9') return "User code: digits only";
  }
  if (n.loginMethod > 1) return "Unknown login method";
  if (n.ntpServer.isEmpty() || n.ntpServer.length() > 64) return "NTP server must be 1-64 characters";
  if (n.tz.isEmpty() || n.tz.length() > 64) return "Time zone must be 1-64 characters";
  if (n.ledMode < 1 || n.ledMode > 2 || n.ledBrightness > 2 || (n.ledPin != 48 && n.ledPin != 38)) return "Status LED: invalid setting";
  if (n.mqttEnabled && n.homekitEnabled) return "Choose MQTT or HomeKit - not both";
  if (n.passthroughPort < 1024 || n.passthroughPort == 1201 || n.passthroughPort == 3232)
    return "BabyWare pass-through port: 1024-65535 (not 1201 or 3232, used by HomeKit / OTA)";
  if (n.ip150Password.isEmpty() || n.ip150Password.length() > 32) return "IP password (BabyWare): 1-32 characters";
  if (n.gsmEnabled) {
    if (!settingsRxPinValid(n.gsmRxPin, n.displayEnabled)) return "SMS modem: that RX pin can't be used on this board";
    if (!settingsTxPinValid(n.gsmTxPin, n.displayEnabled)) return "SMS modem: that TX pin can't be used on this board";
    if (n.gsmRxPin == n.gsmTxPin) return "SMS modem: RX and TX must be different pins";
    for (uint8_t p : {n.gsmRxPin, n.gsmTxPin})
      if (p == n.rxPin || p == n.txPin) return "SMS modem: that pin is already used for the panel";
    bool ok;
    if (gsmNormalizeNumbers(n.gsmNumbers, ok).isEmpty() || !ok)
      return "SMS: enter 1 to 4 phone numbers with country code, e.g. +306912345678";
    if (n.gsmControl || n.gsmPin.length()) {
      if (n.gsmPin.length() < 4 || n.gsmPin.length() > 8) return "SMS control needs a PIN of 4 to 8 digits";
      for (char c : n.gsmPin)
        if (c < '0' || c > '9') return "SMS PIN: digits only";
    }
  }
  if (n.homekitEnabled && n.wifiSsid.isEmpty()) return "HomeKit needs your WiFi network (Network tab)";
  if (n.mqttEnabled && n.mqttHost.isEmpty()) return "MQTT broker address is required";
  if (n.mqttHost.length() > 64) return "MQTT broker address is too long";
  if (n.mqttPort < 1) return "MQTT port must be 1-65535";
  if (!isTopic(n.mqttBase, 48)) return "MQTT base topic: 1-48 characters, no + or #";
  if (!isTopic(n.haPrefix, 32)) return "Home Assistant discovery prefix: 1-32 characters, no + or #";
  return nullptr;
}

// ---- backup / restore --------------------------------------------------------

void settingsToJson(JsonObject o) {
  o["wifiSsid"] = cfg.wifiSsid;
  o["wifiPassword"] = cfg.wifiPassword;
  o["wifi2Ssid"] = cfg.wifi2Ssid;
  o["wifi2Password"] = cfg.wifi2Password;
  o["apSsid"] = cfg.apSsid;
  o["apPassword"] = cfg.apPassword;
  o["hostname"] = cfg.hostname;
  o["networkVisible"] = cfg.networkVisible;
  o["staticIp"] = cfg.staticIp;
  o["ip"] = cfg.ip;
  o["subnet"] = cfg.subnet;
  o["gateway"] = cfg.gateway;
  o["dns1"] = cfg.dns1;
  o["dns2"] = cfg.dns2;
  o["webUser"] = cfg.webUser;
  o["webPassword"] = cfg.webPassword;
  o["rxPin"] = cfg.rxPin;
  o["txPin"] = cfg.txPin;
  o["pcPassword"] = cfg.pcPassword;
  o["loginMethod"] = cfg.loginMethod;
  o["userCode"] = cfg.userCode;
  o["readLabels"] = cfg.readLabels;
  o["ntpServer"] = cfg.ntpServer;
  o["tz"] = cfg.tz;
  o["displayEnabled"] = cfg.displayEnabled;
  o["ledEnabled"] = cfg.ledEnabled;
  o["ledMode"] = cfg.ledMode;
  o["ledPin"] = cfg.ledPin;
  o["ledBrightness"] = cfg.ledBrightness;
  o["mqttEnabled"] = cfg.mqttEnabled;
  o["homekitEnabled"] = cfg.homekitEnabled;
  o["passthroughPort"] = cfg.passthroughPort;
  o["ip150Password"] = cfg.ip150Password;
  o["homekitCode"] = cfg.homekitCode;
  o["mqttHost"] = cfg.mqttHost;
  o["mqttPort"] = cfg.mqttPort;
  o["mqttUser"] = cfg.mqttUser;
  o["mqttPassword"] = cfg.mqttPassword;
  o["mqttBase"] = cfg.mqttBase;
  o["mqttAllowControl"] = cfg.mqttAllowControl;
  o["mqttRetainZones"] = cfg.mqttRetainZones;
  o["mqttRetainPanel"] = cfg.mqttRetainPanel;
  o["haDiscovery"] = cfg.haDiscovery;
  o["haPrefix"] = cfg.haPrefix;
  o["gsmEnabled"] = cfg.gsmEnabled;
  o["gsmRxPin"] = cfg.gsmRxPin;
  o["gsmTxPin"] = cfg.gsmTxPin;
  o["gsmNumbers"] = cfg.gsmNumbers;
  o["gsmCall"] = cfg.gsmCall;
  o["gsmArmEvents"] = cfg.gsmArmEvents;
  o["gsmStatusCmd"] = cfg.gsmStatusCmd;
  o["gsmControl"] = cfg.gsmControl;
  o["gsmPin"] = cfg.gsmPin;
  o["otaNetwork"] = cfg.otaNetwork;
}

void settingsFromJson(JsonObjectConst o, Settings& s) {
  auto str = [&](const char* k, String& dst) {
    if (o[k].is<const char*>()) dst = o[k].as<const char*>();
  };
  auto boolean = [&](const char* k, bool& dst) {
    if (o[k].is<bool>()) dst = o[k].as<bool>();
  };
  auto u8 = [&](const char* k, uint8_t& dst) {
    if (o[k].is<int>()) dst = (uint8_t)constrain(o[k].as<int>(), 0, 255);
  };
  str("wifiSsid", s.wifiSsid);
  str("wifiPassword", s.wifiPassword);
  str("wifi2Ssid", s.wifi2Ssid);
  str("wifi2Password", s.wifi2Password);
  str("apSsid", s.apSsid);
  str("apPassword", s.apPassword);
  str("hostname", s.hostname);
  boolean("networkVisible", s.networkVisible);
  boolean("staticIp", s.staticIp);
  str("ip", s.ip);
  str("subnet", s.subnet);
  str("gateway", s.gateway);
  str("dns1", s.dns1);
  str("dns2", s.dns2);
  str("webUser", s.webUser);
  str("webPassword", s.webPassword);
  u8("rxPin", s.rxPin);
  u8("txPin", s.txPin);
  str("pcPassword", s.pcPassword);
  u8("loginMethod", s.loginMethod);
  str("userCode", s.userCode);
  // "sourceId" / "userId" in older backups are ignored (they follow the login method now).
  boolean("readLabels", s.readLabels);
  str("ntpServer", s.ntpServer);
  str("tz", s.tz);
  boolean("displayEnabled", s.displayEnabled);
  boolean("ledEnabled", s.ledEnabled);
  u8("ledMode", s.ledMode);
  if (s.ledMode == 0) {  // backup from 1.28.0 with the LED off
    s.ledEnabled = false;
    s.ledMode = 2;
  }
  u8("ledPin", s.ledPin);
  u8("ledBrightness", s.ledBrightness);
  boolean("mqttEnabled", s.mqttEnabled);
  boolean("homekitEnabled", s.homekitEnabled);
  str("ip150Password", s.ip150Password);
  if (o["passthroughPort"].is<long>()) s.passthroughPort = (uint16_t)constrain(o["passthroughPort"].as<long>(), 0L, 65535L);
  str("homekitCode", s.homekitCode);
  str("mqttHost", s.mqttHost);
  if (o["mqttPort"].is<long>()) s.mqttPort = (uint16_t)constrain(o["mqttPort"].as<long>(), 0L, 65535L);
  str("mqttUser", s.mqttUser);
  str("mqttPassword", s.mqttPassword);
  str("mqttBase", s.mqttBase);
  boolean("mqttAllowControl", s.mqttAllowControl);
  boolean("mqttRetainZones", s.mqttRetainZones);
  boolean("mqttRetainPanel", s.mqttRetainPanel);
  boolean("haDiscovery", s.haDiscovery);
  str("haPrefix", s.haPrefix);
  boolean("gsmEnabled", s.gsmEnabled);
  u8("gsmRxPin", s.gsmRxPin);
  u8("gsmTxPin", s.gsmTxPin);
  str("gsmNumbers", s.gsmNumbers);
  boolean("gsmCall", s.gsmCall);
  boolean("gsmArmEvents", s.gsmArmEvents);
  boolean("gsmStatusCmd", s.gsmStatusCmd);
  boolean("gsmControl", s.gsmControl);
  str("gsmPin", s.gsmPin);
  boolean("otaNetwork", s.otaNetwork);
}