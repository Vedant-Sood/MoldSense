#pragma once
#include <set>
#include <stdint.h>
// Only devices listed in `present` acknowledge.
struct TwoWire {
  std::set<int> present{0x76, 0x3C};
  int address = 0;
  void begin(int, int, uint32_t) {}
  void setTimeOut(uint16_t) {}
  void beginTransmission(int a) {
    address = a;
  }
  uint8_t endTransmission() {
    return present.count(address) ? 0 : 2;
  }
};
inline TwoWire Wire;
