#pragma once
#include <stdint.h>
#include <stddef.h>
#include <algorithm>
#include <string>
#include <map>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#define CONFIG_IDF_TARGET_ESP32 1
#define LOW 0
#define HIGH 1
#define INPUT 1
#define INPUT_PULLUP 5
#define ADC_11db 3
// Clock, pins and comb set by the tests.
struct Board {
  inline static uint32_t now = 0;
  inline static std::map<int, int> pins; // Missing = pulled up = HIGH
  inline static float comb = 100;
};
inline uint32_t millis() {
  return Board::now;
}
inline void pinMode(int, int) {}
inline int digitalRead(int pin) {
  return Board::pins.count(pin) ? Board::pins[pin] : HIGH;
}
inline int touchRead(int) {
  return int(Board::comb);
}
inline int analogRead(int) {
  return 0;
}
inline void analogReadResolution(int) {}
inline void analogSetPinAttenuation(int, int) {}
inline void yield() {}
inline uint32_t esp_random() {
  static uint32_t x = 0xA0000000;
  return ++x;
}
struct FakeSerial {
  void begin(unsigned long) {}
  std::string input;
  int available() {
    return int(input.size());
  }
  int read() {
    if (input.empty())
      return -1;
    char c = input[0];
    input.erase(0, 1);
    return c;
  }
  std::string output;
  int availableForWrite() {
    return 64;
  }
  size_t write(const uint8_t *p, size_t n) {
    output.append((const char *)p, n);
    return n;
  }
  void println(const char *p) {
    output += p;
    output += '\n';
  }
};
inline FakeSerial Serial;

struct FakeESP {
  uint32_t getFreeHeap() {
    return 200000;
  }
  uint32_t getMinFreeHeap() {
    return 190000;
  }
  uint64_t getEfuseMac() {
    return 0x112233445566ULL;
  }
};
inline FakeESP ESP;
