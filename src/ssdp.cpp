#include "ssdp.h"

#include <WiFi.h>
#include <WiFiUdp.h>

#include "settings.h"
#include "ssdptext.h"
#include "version.h"

namespace {

const IPAddress kGroup(239, 255, 255, 250);
constexpr uint16_t kPort = 1900;
constexpr uint32_t kMaxAgeSec = 1800;
constexpr uint32_t kNotifyMs = 10UL * 60 * 1000;

WiFiUDP udp;
bool running = false;
IPAddress ip;  // address in use
uint32_t notifyAtMs = 0;
int notifySoon = 0;  // repeats after joining: single packets get lost

// The same after every restart, so Windows doesn't list the bridge twice.
String uuid() {
  String mac = WiFi.macAddress();
  mac.replace(":", "");
  mac.toLowerCase();
  return "uuid:70617261-646f-4000-8000-" + mac;
}

String targetName(int target) {
  return target == kSsdpRoot ? "upnp:rootdevice" : target == kSsdpUuid ? uuid() : String(kSsdpDeviceType);
}

String usn(int target) { return target == kSsdpUuid ? uuid() : uuid() + "::" + targetName(target); }

void sendTo(const IPAddress& to, uint16_t port, const String& text) {
  if (!udp.beginPacket(to, port)) return;
  udp.write((const uint8_t*)text.c_str(), text.length());
  udp.endPacket();
}

String common() {
  return "CACHE-CONTROL: max-age=" + String(kMaxAgeSec) + "\r\nLOCATION: http://" + ip.toString() +
         "/description.xml\r\nSERVER: FreeRTOS/10 UPnP/1.1 espParadox/" FW_VERSION "\r\n";
}

void notify(bool alive) {
  for (int t : {kSsdpRoot, kSsdpUuid, kSsdpDevice})
    sendTo(kGroup, kPort, "NOTIFY * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\n" + (alive ? common() : String()) +
                              "NT: " + targetName(t) + "\r\nNTS: ssdp:" + (alive ? "alive" : "byebye") +
                              "\r\nUSN: " + usn(t) + "\r\n\r\n");
}

bool onOurNetwork(const IPAddress& a) {  // never answer to other networks (forged sender)
  uint32_t mask = WiFi.subnetMask();
  return ((uint32_t)a & mask) == ((uint32_t)ip & mask);
}

}  // namespace

void ssdpLoop(bool connected) {
  if (!cfg.networkVisible) return;
  if (running && (!connected || WiFi.localIP() != ip)) {
    udp.stop();
    running = false;
  }
  if (!connected) return;
  if (!running) {
    static uint32_t lastTry = 0;
    if (lastTry && millis() - lastTry < 5000) return;
    lastTry = millis() | 1;
    ip = WiFi.localIP();
    if (!udp.beginMulticast(kGroup, kPort)) return;
    running = true;
    notifySoon = 3;
    notifyAtMs = millis();
  }
  if ((int32_t)(millis() - notifyAtMs) >= 0) {
    notify(true);
    if (notifySoon) notifySoon--;
    notifyAtMs = millis() + (notifySoon ? 1000 : kNotifyMs);
  }
  for (int i = 0; i < 4 && udp.parsePacket() > 0; i++) {
    char buf[600];
    int n = udp.read(buf, sizeof buf - 1);
    IPAddress from = udp.remoteIP();
    uint16_t port = udp.remotePort();
    if (n <= 0 || !onOurNetwork(from)) continue;
    buf[n] = '\0';
    int wanted = ssdpWanted(buf, uuid().c_str());
    for (int t : {kSsdpRoot, kSsdpUuid, kSsdpDevice})
      if (wanted & t)
        sendTo(from, port, "HTTP/1.1 200 OK\r\n" + common() + "EXT:\r\nST: " + targetName(t) + "\r\nUSN: " + usn(t) + "\r\n\r\n");
  }
}

void ssdpBye() {
  if (running) notify(false);
}

String ssdpDescription(const String& hostname) {  // hostname: only letters, digits and "-"
  return "<?xml version=\"1.0\"?>\n"
         "<root xmlns=\"urn:schemas-upnp-org:device-1-0\"><specVersion><major>1</major><minor>0</minor></specVersion>"
         "<device><deviceType>" + String(kSsdpDeviceType) + "</deviceType>"
         "<friendlyName>Paradox Bridge (" + hostname + ")</friendlyName>"
         "<manufacturer>espParadox community project</manufacturer>"
         "<manufacturerURL>https://github.com/maragelis/espParadox</manufacturerURL>"
         "<modelDescription>Alarm panel bridge (not made by Paradox)</modelDescription>"
         "<modelName>espParadox</modelName><modelNumber>" FW_VERSION "</modelNumber>"
         "<UDN>" + uuid() + "</UDN>"
         "<presentationURL>http://" + WiFi.localIP().toString() + "/</presentationURL></device></root>\n";
}
