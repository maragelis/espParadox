#pragma once
// Just enough Arduino for src/paradox.cpp on a PC.
#ifdef _MSC_VER
#define __attribute__(x)  // GCC only (packed: matters for flash storage, not here)
#endif
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>

inline uint32_t millis() {
  using namespace std::chrono;
  static const auto t0 = steady_clock::now();
  return (uint32_t)duration_cast<milliseconds>(steady_clock::now() - t0).count();
}
inline size_t strlcpy(char* d, const char* s, size_t n) {
  size_t l = strlen(s);
  if (n) { size_t c = l < n - 1 ? l : n - 1; memmove(d, s, c); d[c] = 0; }
  return l;
}
struct String : std::string {
  using std::string::string;
  String(const std::string& s) : std::string(s) {}
  String() {}
};
struct HardwareSerial {  // memory port: the test plays the panel
  std::deque<uint8_t> toBridge, toPanel;
  int available() { return (int)toBridge.size(); }
  int read() { int c = toBridge.front(); toBridge.pop_front(); return c; }
  size_t write(const uint8_t* d, size_t n) { toPanel.insert(toPanel.end(), d, d + n); return n; }
};
struct ConsoleMock {
  template <typename... A> void printf(const char*, A...) {}
  void println(const char* = "") {}
  void print(const char*) {}
};
static ConsoleMock Serial;
