#pragma once
#include <Arduino.h>

struct NetInfo {
  bool staConfigured;  // WIFI_SSID set
  bool staConnected;
  bool onSecond;      // using (or trying) the second network
  bool apActive;
  String ssid;  // joined network
  String ip;    // station IP
  int rssi;
  String gateway, subnet, dns1, dns2;  // current (DHCP or static) values
  String wantedSsid;  // network being joined
  String apSsid;
  String apPassword;
  String apIp;
  bool timeValid;  // NTP time available
};

// Network name = Settings hostname + "-" + the last number of the IP address
// (e.g. paradox-84 -> http://paradox-84.local), so two bridges on one network differ.
// DHCP: the last address is remembered, so the name is known before the router answers;
// (on the second WiFi network the name stays that of the main network);
// if the address changes the mDNS name follows at once (DHCP / HomeKit name: next boot).
String netHostname();
String netSuffix();                         // "-84" (empty until the IP number is known)
String netWithSuffix(const String& base);   // base + suffix (not doubled), e.g. MQTT base topic

// First set-up from the page on the bridge's own access point (no WiFi network saved yet):
// the network is tried first and only saved when the bridge got an address. The access point
// then stays open for 2 more minutes so the page can show that address.
enum class SetupState { Locked, Open, Joining, Joined };  // Locked: a network is already saved
struct NetSetup {
  SetupState state;
  String ssid;   // network being tried / joined
  String error;  // why the last try failed
};
NetSetup netSetup();
void netSetupJoin(const String& ssid, const String& password);

void netBegin();
void netLoop();
NetInfo netInfo();
bool netApActive();  // the bridge's own access point is open
