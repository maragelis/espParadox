#include "shortname.h"

#include <WiFi.h>
#include <mdns.h>

namespace {
constexpr uint32_t kRecheckMs = 5 * 60000UL;
String owned;               // name this bridge answers to, without ".local"
uint32_t ownedIp = 0;
mdns_search_once_t* search = nullptr;
uint32_t searchIp = 0;
uint32_t nextMs = 0;
bool waiting = false;       // nextMs is set

void schedule(uint32_t ms) {
  nextMs = millis() + ms;
  waiting = true;
}

void drop() {
  if (owned.isEmpty()) return;
  mdns_delegate_hostname_remove(owned.c_str());
  Serial.printf("[wifi] %s.local given up\n", owned.c_str());
  owned = "";
}

void take(const String& name, uint32_t ip) {
  mdns_ip_addr_t a = {};
  a.addr.type = ESP_IPADDR_TYPE_V4;
  a.addr.u_addr.ip4.addr = ip;
  if (mdns_delegate_hostname_add(name.c_str(), &a) != ESP_OK) return;
  owned = name;
  ownedIp = ip;
  Serial.printf("[wifi] also reachable as http://%s.local\n", name.c_str());
}
}  // namespace

void shortNameLoop(bool connected, const String& base, const String& full) {
  uint32_t ip = connected ? (uint32_t)WiFi.localIP() : 0;
  if (!ip || base.equalsIgnoreCase(full)) {
    drop();
    waiting = false;
    if (!search) return;
  } else if (owned.length() && ownedIp != ip) {
    drop();
    waiting = false;
  }
  if (search) {  // running in the background
    mdns_result_t* results = nullptr;
    if (!mdns_query_async_get_results(search, 0, &results)) return;
    uint32_t other = 0;  // lowest address of another device with this name
    for (mdns_result_t* r = results; r; r = r->next)
      for (mdns_ip_addr_t* a = r->addr; a; a = a->next) {
        if (a->addr.type != ESP_IPADDR_TYPE_V4) continue;
        uint32_t v = a->addr.u_addr.ip4.addr;
        if (v != searchIp && (!other || ntohl(v) < ntohl(other))) other = v;
      }
    mdns_query_results_free(results);
    mdns_query_async_delete(search);
    search = nullptr;
    if (!ip || ip != searchIp) return;
    if (other && owned.length() && ntohl(other) < ntohl(ip)) drop();
    if (!other && owned.isEmpty()) take(base, ip);
    schedule(kRecheckMs);
    return;
  }
  if (!waiting) {  // just connected: a different wait per board, for a common power-up
    uint8_t mac[6];
    WiFi.macAddress(mac);
    schedule(2000 + mac[5] * 16);
  }
  if ((int32_t)(millis() - nextMs) < 0) return;
  searchIp = ip;
  search = mdns_query_async_new(base.c_str(), nullptr, nullptr, MDNS_TYPE_A, 1500, 4, nullptr);
  if (!search) schedule(30000);
}

void shortNameRelease() {
  drop();
  // A search that still runs is freed by mDNS itself when it stops.
  if (search) mdns_query_async_delete(search);
  search = nullptr;
  waiting = false;
}

String shortName() { return owned.length() ? owned + ".local" : String(); }
