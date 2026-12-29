#pragma once
// Which of our names does an SSDP packet search for? No Arduino code, tested on the PC:
// test/ssdp/test_ssdp.cpp
#include <ctype.h>
#include <string.h>

constexpr const char* kSsdpDeviceType = "urn:schemas-upnp-org:device:Basic:1";
enum SsdpTarget { kSsdpRoot = 1, kSsdpUuid = 2, kSsdpDevice = 4, kSsdpAll = 7 };

// Value of a header (name in any case, without the colon), trimmed. Returns false if missing or too long.
inline bool ssdpHeader(const char* packet, const char* name, char* out, size_t size) {
  size_t nameLen = strlen(name);
  for (const char* line = strchr(packet, '\n'); line && line[1]; line = strchr(line, '\n')) {
    line++;
    size_t i = 0;
    while (i < nameLen && tolower((unsigned char)line[i]) == tolower((unsigned char)name[i])) i++;
    if (i < nameLen || line[i] != ':') continue;
    const char* v = line + i + 1;
    while (*v == ' ' || *v == '\t') v++;
    size_t len = strcspn(v, "\r\n");
    while (len && (v[len - 1] == ' ' || v[len - 1] == '\t')) len--;
    if (len >= size) return false;
    memcpy(out, v, len);
    out[len] = '\0';
    return true;
  }
  return false;
}

// Bits of SsdpTarget to answer, 0 = not a search for us. packet: zero-terminated; uuid: "uuid:...".
inline int ssdpWanted(const char* packet, const char* uuid) {
  char v[96];
  if (strncmp(packet, "M-SEARCH * HTTP/1.", 18) != 0) return 0;
  if (!ssdpHeader(packet, "MAN", v, sizeof v) || !strstr(v, "ssdp:discover")) return 0;
  if (!ssdpHeader(packet, "ST", v, sizeof v)) return 0;
  if (!strcmp(v, "ssdp:all")) return kSsdpAll;
  if (!strcmp(v, "upnp:rootdevice")) return kSsdpRoot;
  if (!strcmp(v, uuid)) return kSsdpUuid;
  if (!strcmp(v, kSsdpDeviceType)) return kSsdpDevice;
  return 0;
}
