#pragma once
// DNS answer for the captive portal: every name is this bridge. No Arduino calls, tested on
// the PC (test/captivedns/test_captivedns.cpp).

#include <stddef.h>
#include <stdint.h>

// Turns the query in p (len bytes, room for cap) into the answer. Returns its length, or 0 if
// the packet isn't a plain query and must be ignored. IPv6 and other types get an empty answer.
inline size_t captiveDnsReply(uint8_t* p, size_t len, size_t cap, const uint8_t ip[4]) {
  if (len < 17 || len > cap) return 0;
  if (p[2] & 0xF8) return 0;                 // a response, or not a standard query
  if (p[4] != 0 || p[5] != 1) return 0;      // exactly one question
  size_t i = 12;
  while (p[i]) {
    if (p[i] > 63) return 0;                 // compressed / invalid name
    i += p[i] + 1u;
    if (i >= len) return 0;
  }
  i++;
  if (i + 4 > len) return 0;
  bool wantsA = p[i] == 0 && (p[i + 1] == 1 || p[i + 1] == 255) && p[i + 2] == 0 && p[i + 3] == 1;
  i += 4;                                    // anything after the question is dropped
  p[2] = 0x84 | (p[2] & 1);                  // authoritative answer
  p[3] = 0;
  p[6] = 0;
  p[7] = wantsA ? 1 : 0;
  for (int k = 8; k < 12; k++) p[k] = 0;
  if (!wantsA) return i;
  const uint8_t rr[] = {0xC0, 12, 0, 1, 0, 1, 0, 0, 0, 10, 0, 4, ip[0], ip[1], ip[2], ip[3]};  // 10 s
  if (i + sizeof rr > cap) return 0;
  for (uint8_t b : rr) p[i++] = b;
  return i;
}
