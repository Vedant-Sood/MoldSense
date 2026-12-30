#pragma once
#include "Adafruit_GFX.h"
#include <map>
#include <stdint.h>
#include <string>
#define SSD1306_WHITE 1
#define SSD1306_SWITCHCAPVCC 2
// Remembers text by row so tests can read the screen.
class Adafruit_SSD1306 {
public:
  Adafruit_SSD1306(int, int, TwoWire *, int, unsigned long, unsigned long) {}
  inline static std::map<int, std::string> rows;
  static std::string text() {
    std::string all;
    for (auto &r : rows)
      all += r.second + "\n";
    return all;
  }
  bool begin(int, int, bool, bool) {
    return true;
  }
  void clearDisplay() {
    rows.clear();
  }
  void setTextColor(int) {}
  void setTextSize(int) {}
  void setCursor(int, int y) {
    y_ = y;
  }
  void print(const char *s) {
    rows[y_] += s;
  }
  void print(int v) {
    rows[y_] += std::to_string(v);
  }
  void drawRect(int, int, int, int, int) {}
  void fillRect(int, int, int, int, int) {}
  void display() {}
  uint8_t *getBuffer() {
    return buffer_;
  }

private:
  int y_ = 0;
  uint8_t buffer_[1024]{};
};
