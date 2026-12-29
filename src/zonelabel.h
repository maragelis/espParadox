#pragma once
// Is this the panel's factory name for the zone ("Zone 05", "ZONE 5", empty)? number: 1-32.
// Tested on the PC: test/zonelabel/test_zonelabel.cpp
inline bool zoneLabelIsDefault(const char* label, int number) {
  const char* p = label;
  while (*p == ' ') p++;
  if (!*p) return true;
  for (const char* w = "zone"; *w; w++, p++)
    if ((*p | 0x20) != *w) return false;
  while (*p == ' ') p++;
  if (*p < '0' || *p > '9') return false;
  int n = 0;
  for (; *p >= '0' && *p <= '9'; p++)
    if ((n = n * 10 + (*p - '0')) > 999) return false;
  while (*p == ' ') p++;
  return !*p && n == number;
}
