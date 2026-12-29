#pragma once
// Is this the panel's factory name: the word and the number ("Zone 05", "ZONE 5"), or empty?
// Tested on the PC: test/zonelabel/test_zonelabel.cpp
inline bool labelIsDefault(const char* label, const char* word, int number) {  // word: lower case
  const char* p = label;
  while (*p == ' ') p++;
  if (!*p) return true;
  for (const char* w = word; *w; w++, p++)
    if ((*p | 0x20) != *w) return false;
  while (*p == ' ') p++;
  if (*p < '0' || *p > '9') return false;
  int n = 0;
  for (; *p >= '0' && *p <= '9'; p++)
    if ((n = n * 10 + (*p - '0')) > 999) return false;
  while (*p == ' ') p++;
  return !*p && n == number;
}

inline bool zoneLabelIsDefault(const char* label, int number) { return labelIsDefault(label, "zone", number); }
inline bool pgmLabelIsDefault(const char* label, int number) {
  return labelIsDefault(label, "pgm", number) || labelIsDefault(label, "output", number);
}
