// PC test of the factory zone name check (src/zonelabel.h).
//   cl /std:c++17 /EHsc /I src test\zonelabel\test_zonelabel.cpp /Fe:zonelabel.exe
//   g++ -std=c++17 -I src test/zonelabel/test_zonelabel.cpp -o zonelabel
#include <cstdio>
#include <initializer_list>

#include "zonelabel.h"

static int checks = 0, failed = 0;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
  for (const char* s : {"Zone 05", "ZONE 5", "zone05", "Zone  005 ", " Zone 05", "", "   "}) CHECK(zoneLabelIsDefault(s, 5));
  for (const char* s : {"Zone 06", "Zone", "Zon", "Zone A", "Zone 05 ?", "Zone 05 hall", "Kitchen", "Fire", "5", "Zone 99999999999"})
    CHECK(!zoneLabelIsDefault(s, 5));
  printf("%d checks, %d failed\n", checks, failed);
  return failed != 0;
}
