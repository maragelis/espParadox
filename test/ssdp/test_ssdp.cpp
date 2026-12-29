// PC test of the Windows Network search (src/ssdptext.h).
//   cl /std:c++17 /EHsc /I src test\ssdp\test_ssdp.cpp /Fe:ssdp.exe
//   g++ -std=c++17 -I src test/ssdp/test_ssdp.cpp -o ssdp
#include <cstdio>
#include <string>

#include "ssdptext.h"

static int checks = 0, failed = 0;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)

static const char* kUuid = "uuid:70617261-646f-4000-8000-aabbccddeeff";
static std::string search(const std::string& st, const std::string& man = "\"ssdp:discover\"") {
  return "M-SEARCH * HTTP/1.1\r\nHost:239.255.255.250:1900\r\nST:" + st + "\r\nMan:" + man + "\r\nMX:3\r\n\r\n";
}
static int wanted(const std::string& p) { return ssdpWanted(p.c_str(), kUuid); }

int main() {
  CHECK(wanted(search("ssdp:all")) == kSsdpAll);
  CHECK(wanted(search("upnp:rootdevice")) == kSsdpRoot);
  CHECK(wanted(search(" upnp:rootdevice ")) == kSsdpRoot);
  CHECK(wanted(search(kUuid)) == kSsdpUuid);
  CHECK(wanted(search(kSsdpDeviceType)) == kSsdpDevice);
  CHECK(wanted("M-SEARCH * HTTP/1.1\r\nman: \"ssdp:discover\"\r\nst: ssdp:all\r\n\r\n") == kSsdpAll);
  CHECK(wanted(search("urn:schemas-upnp-org:device:MediaServer:1")) == 0);
  CHECK(wanted(search("uuid:other")) == 0);
  CHECK(wanted(search("upnp:rootdeviceX")) == 0);
  CHECK(wanted(search("")) == 0);
  CHECK(wanted(search("ssdp:all", "\"ssdp:other\"")) == 0);
  CHECK(wanted(search(std::string(500, 'x'))) == 0);
  CHECK(wanted("M-SEARCH * HTTP/1.1\r\nST: ssdp:all\r\n\r\n") == 0);
  CHECK(wanted("NOTIFY * HTTP/1.1\r\nMAN: \"ssdp:discover\"\r\nST: ssdp:all\r\n\r\n") == 0);
  CHECK(wanted("M-SEARCH * HTTP/1.1\r\nMAN: \"ssdp:discover\"\r\nXST: ssdp:all\r\n\r\n") == 0);
  const std::string full = search("ssdp:all");
  for (size_t n = 0; n < full.size(); n++) CHECK(wanted(full.substr(0, n)) == 0 || n > 60);  // cut off anywhere: no crash
  CHECK(wanted("") == 0 && wanted("\n") == 0 && wanted("\r\n\r\n") == 0);
  printf("%d checks, %d failed\n", checks, failed);
  return failed != 0;
}
