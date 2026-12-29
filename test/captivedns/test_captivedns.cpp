// PC test of the captive portal's DNS answers (src/captivedns.h).
//   cl /std:c++17 /EHsc /I src test\captivedns\test_captivedns.cpp /Fe:captivedns.exe
//   g++ -std=c++17 -fsanitize=address -I src test/captivedns/test_captivedns.cpp -o captivedns
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "captivedns.h"

static int checks = 0, failed = 0;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)
static const uint8_t ip[4] = {192, 168, 4, 1};

static std::vector<uint8_t> query(std::vector<std::string> labels, uint8_t type) {
  std::vector<uint8_t> q = {0x12, 0x34, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0};
  for (auto& l : labels) { q.push_back((uint8_t)l.size()); q.insert(q.end(), l.begin(), l.end()); }
  for (uint8_t b : {(uint8_t)0, (uint8_t)0, type, (uint8_t)0, (uint8_t)1}) q.push_back(b);
  return q;
}
static size_t run(std::vector<uint8_t>& q, size_t cap = 512) {
  size_t n = q.size(); q.resize(cap > n ? cap : n); return captiveDnsReply(q.data(), n, cap, ip);
}

int main() {
  auto q = query({"captive", "apple", "com"}, 1); size_t len = q.size(), n = run(q);
  CHECK(n == len + 16); CHECK(q[0] == 0x12 && q[1] == 0x34 && q[2] == 0x85 && q[3] == 0 && q[5] == 1 && q[7] == 1);
  CHECK(!memcmp(&q[n - 4], ip, 4)); CHECK(q[len] == 0xC0 && q[len + 1] == 12);
  q = query({"captive", "apple", "com"}, 28); len = q.size(); n = run(q); CHECK(n == len && q[7] == 0);   // IPv6
  q = query({"a"}, 1); q.push_back(0); q.push_back(0); q.push_back(41); q[11] = 1; len = q.size() - 3;     // EDNS dropped
  n = run(q); CHECK(n == len + 16 && q[11] == 0);
  q = query({"a"}, 1); q[2] = 0x81; CHECK(run(q) == 0);                         // a response
  q = query({"a"}, 1); q[5] = 2; CHECK(run(q) == 0);                            // two questions
  q = query({"a"}, 1); q[12] = 0xC0; CHECK(run(q) == 0);                        // compressed name
  q = query({"a"}, 1); q[12] = 60; CHECK(run(q) == 0);                          // label runs past the end
  q = query({"abc"}, 1); q.resize(q.size() - 2); CHECK(run(q) == 0);            // cut off
  q = query({"abc"}, 1); CHECK(run(q, q.size() + 5) == 0);                      // no room for the answer
  srand(1); bool ok = true;                                                     // random packets
  for (int k = 0; k < 300000; k++) {
    std::vector<uint8_t> r(rand() % 80); for (auto& b : r) b = (uint8_t)(rand() % 3 ? rand() % 5 : rand());
    if (r.size() > 5) { r[2] = 1; r[4] = 0; r[5] = 1; }
    size_t l = r.size(); std::vector<uint8_t> b(r); b.resize(128, 0xEE);
    size_t m = captiveDnsReply(b.data(), l, 96, ip);
    if (m > 96 || m > l + 16) ok = false;
    for (size_t j = 96; j < 128; j++) if (b[j] != 0xEE) ok = false;
  }
  CHECK(ok);
  printf("%d checks, %d failed\n", checks, failed);
  return failed != 0;
}
