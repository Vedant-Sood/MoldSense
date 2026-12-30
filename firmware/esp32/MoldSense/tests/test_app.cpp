// Drives the real App.cpp with a pretend board. Each argument is one power-on; "flash" is kept in
// a file between runs, so switching off is simply the process ending. All readings are synthetic.
#include <Arduino.h>
#include <Adafruit_SSD1306.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <esp_partition.h>
#include "../src/App.h"
#include "check.h"
#include <fstream>
namespace {
constexpr int referencePin = 25, scanPin = 26;
const char *flashFile = "app_flash.txt";
void put(std::ofstream &f, const std::string &s) {
  f << s.size() << '\n';
  f.write(s.data(), long(s.size()));
}
std::string get(std::ifstream &f) {
  size_t n = 0;
  f >> n;
  f.get();
  std::string s(n, 0);
  f.read(&s[0], long(n));
  return s;
}
void powerOff() {
  std::ofstream f(flashFile, std::ios::binary);
  f << LittleFS.mounted << ' ' << LittleFS.files.size() << '\n';
  for (auto &x : LittleFS.files) {
    put(f, x.first);
    put(f, *x.second);
  }
  size_t n = 0;
  for (auto &space : Preferences::db)
    n += space.second.size();
  f << n << '\n';
  for (auto &space : Preferences::db)
    for (auto &x : space.second) {
      put(f, space.first);
      put(f, x.first);
      put(f, std::string(x.second.begin(), x.second.end()));
    }
}
void loadFlash() {
  std::ifstream f(flashFile, std::ios::binary);
  size_t n = 0;
  f >> LittleFS.mounted >> n;
  while (n--) {
    std::string name = get(f);
    LittleFS.files[name] = std::make_shared<std::string>(get(f));
  }
  f >> n;
  while (n--) {
    std::string space = get(f), key = get(f), v = get(f);
    Preferences::db[space][key] = std::vector<uint8_t>(v.begin(), v.end());
  }
}
void run(double seconds) {
  for (uint32_t end = Board::now + uint32_t(seconds * 1000); Board::now < end; Board::now += 20)
    appLoop();
}
void slide(int pin, bool on) {
  Board::pins[pin] = on ? LOW : HIGH;
}
bool screen(const char *text) {
  bool found = Adafruit_SSD1306::text().find(text) != std::string::npos;
  if (!found)
    fprintf(stderr, "wanted \"%s\" on screen:\n%s", text, Adafruit_SSD1306::text().c_str());
  return found;
}
std::string type(const char *line, double seconds = 2) {
  Serial.output.clear();
  Serial.input = std::string(line) + "\n";
  run(seconds);
  return Serial.output;
}
bool said(const std::string &s, const char *text) {
  bool found = s.find(text) != std::string::npos;
  if (!found)
    fprintf(stderr, "wanted \"%s\" in:\n%s\n", text, s.c_str());
  return found;
}
std::string scans() {
  return LittleFS.files.count("/ms_scans.csv") ? *LittleFS.files["/ms_scans.csv"] : "";
}
size_t rows() {
  std::string s = scans();
  size_t n = size_t(std::count(s.begin(), s.end(), '\n'));
  return n ? n - 1 : 0;
}
bool lastRow(const char *start, const char *contains) {
  std::string s = scans();
  s.pop_back();
  s = s.substr(s.rfind('\n') + 1);
  return !s.compare(0, strlen(start), start) && said(s, contains);
}
void takeReference() {
  slide(referencePin, true);
  run(64);
  CHECK(screen("DRY REFERENCE SAVED"));
  slide(referencePin, false);
  run(6);
}
void firstPowerOn() {
  LittleFS.mounted = false; // New board: blank flash
  Preferences burnIn;
  burnIn.begin("ms_burnin", false);
  burnIn.putUInt("seconds", 36000);
  appSetup();
  CHECK(LittleFS.formats == 1);
  run(4);
  CHECK(screen("SELF-TEST OK") && screen("BME688  YES") && screen("Dry ref NOT TAKEN"));
  run(3);
  CHECK(screen("Building 1  Spot 1") && screen("TAKE DRY REFERENCE") && screen("Burn-in 10.0 h"));
  CHECK(screen("Warm-up 29:"));
  slide(scanPin, true); // Scan without a reference
  run(2);
  CHECK(screen("SCAN FAILED-no score") && screen("TAKE DRY REFERENCE") && screen("SAVED"));
  CHECK(rows() == 1 && lastRow("1,,", "FAILED_NO_REFERENCE,,NOT_SCORED"));
  slide(scanPin, false);
  run(1);
  takeReference();
  // Two spots in a row, the second one wetter (lower counts).
  slide(scanPin, true);
  run(30);
  CHECK(screen("SCANNING  Spot 1") && rows() == 1);
  run(32);
  CHECK(screen("B1 S1 SAVED") && screen("Damp reading 0/100") && screen("NEAR DRY REF"));
  CHECK(screen("Gas scan COMPLETE") && screen("NOT WARMED UP"));
  run(100);
  CHECK(screen("B1 S1 SAVED") && rows() == 2); // Held, and only one scan per slide
  slide(scanPin, false);
  Board::comb = 70;
  run(2);
  slide(scanPin, true);
  run(62);
  CHECK(screen("B1 S2 SAVED") && screen("WELL ABOVE DRY REF"));
  CHECK(rows() == 3 && lastRow("1,2,", ",OK,100.0,HIGH,COMPLETE,NO,"));
  slide(scanPin, false);
  run(2);
  slide(scanPin, true); // Lifted off half-way
  run(30);
  Board::comb = 110;
  run(32);
  CHECK(screen("Comb moved") && screen("no score") && lastRow("1,3,", "FAILED_COMB_MOVED"));
  slide(scanPin, false);
  run(2);
  slide(scanPin, true); // Switched off early
  run(20);
  slide(scanPin, false);
  run(1);
  CHECK(screen("Switched off early") && lastRow("1,4,", "FAILED_CANCELLED"));
  run(6);
  // Live telemetry: no invented zeros in spot mode.
  std::string s = type("@7 STATUS");
  CHECK(said(s, "\"iaq_accuracy\":null") && said(s, "\"self_test_ok\":true"));
  CHECK(said(s, "\"mold_probability\":null") && said(s, "\"wall_contribution\":null"));
  CHECK(said(s, "\"temperature_c\":null") && said(s, "\"raw_temperature_c\":28"));
  CHECK(said(type("@8 DEVICE_INFO"), "HP354_10STEP_RAW"));
  s = type("LIST_SCANS", 4);
  CHECK(said(s, "FAILED_NO_REFERENCE") && said(s, "| OK") && said(s, "LIST END"));
  CHECK(s.find("DAMAGED") == std::string::npos);
  s = type("EXPORT_SCANS", 10);
  CHECK(said(s, scans().c_str()) && said(s, "DUMP END"));
  CHECK(said(type("@9 DUMP_SCANS", 30), "\"type\":\"log_complete\""));
  CHECK(said(type("@9 SET_BUILDING 0"), "RANGE_1_TO_999"));
  CHECK(said(type("@9 SET_BUILDING -4"), "RANGE_1_TO_999"));
  CHECK(said(type("SELF_TEST"), "reg 0xF0=1"));
  Board::comb = 100;
  run(31 * 60);
  slide(scanPin, true);
  run(62);
  CHECK(lastRow("1,5,", ",COMPLETE,YES,") && screen("*Provisional limit"));
  slide(scanPin, false);
  run(2);
  // Disk full, then a failing write.
  size_t before = rows();
  LittleFS.capacity = LittleFS.usedBytes() + 100;
  slide(scanPin, true);
  run(62);
  CHECK(screen("STORAGE FULL") && rows() == before);
  slide(scanPin, false);
  LittleFS.capacity = 1024 * 1024;
  run(2);
  slide(scanPin, true);
  run(58);
  File::writeBudget = 100;
  run(4);
  CHECK(screen("SAVE FAILED"));
  File::writeBudget = -1;
  slide(scanPin, false);
  run(2);
  slide(scanPin, true);
  run(20); // Power lost in the middle of spot 8
}
void nextBuilding() {
  loadFlash();
  std::string before = scans();
  slide(referencePin, true);
  slide(scanPin, true);
  appSetup();
  CHECK(LittleFS.formats == 0);
  run(1);
  CHECK(screen("Keep both ON"));
  run(4);
  CHECK(screen("BUILDING 2"));
  run(20);
  CHECK(screen("SWITCH OFF FIRST") || screen("SELF-TEST"));
  CHECK(scans() == before); // Neither switch did anything else
  slide(referencePin, false);
  slide(scanPin, false);
  run(2);
  slide(scanPin, true); // The stored reference is from another wall: refuse it
  run(2);
  CHECK(screen("TAKE DRY REFERENCE") && lastRow("2,,", "FAILED_NO_REFERENCE"));
  slide(scanPin, false);
  run(1);
  takeReference();
  slide(scanPin, true);
  run(62);
  CHECK(screen("B2 S1 SAVED"));
  slide(scanPin, false);
  run(2);
  CHECK(said(type("@1 SET_BUILDING 1"), "\"success\":true"));
  run(5);
  slide(scanPin, true); // Changing building cleared the reference
  run(2);
  CHECK(screen("TAKE DRY REFERENCE"));
  slide(scanPin, false);
  run(1);
  takeReference();
  slide(scanPin, true);
  run(62);
  CHECK(screen("B1 S9 SAVED")); // 8 was used up when the power went
  slide(scanPin, false);
  run(2);
  CHECK(said(type("LIST_SCANS", 6), "DAMAGED ROW")); // The write cut short earlier is reported
  CHECK(!scans().compare(0, before.size(), before));
  // Monitoring mode still has the 24-hour engine.
  CHECK(said(type("SET_MODE MONITOR", 3), "\"operating_mode\":\"MONITOR\""));
  CHECK(screen("MONITOR") && screen("SCREENING*") && screen("/100"));
  CHECK(Adafruit_SSD1306::text().find("MOLD INDEX") == std::string::npos);
  CHECK(said(type("SET_MODE SPOT", 3), "\"operating_mode\":\"SPOT\""));
  auto burn = Preferences::db["ms_burnin"]["seconds"];
  uint32_t seconds;
  memcpy(&seconds, burn.data(), 4);
  CHECK(burn.size() == 4 && seconds == 36000);
}
void everythingMissing() {
  Wire.present.clear();
  Preferences::failBegin = true;
  LittleFS.mounted = false;
  FakePartition::bytes[12345] = 0; // Someone's data
  Board::comb = 0;
  appSetup();
  run(30);
  CHECK(LittleFS.formats == 0);
  Serial.output.clear();
  slide(scanPin, true);
  slide(referencePin, true);
  run(70);
  CHECK(said(Serial.output, "\"save_status\":\"SAVE FAILED\""));
  CHECK(said(Serial.output, "NOT READING") && said(Serial.output, "\"type\":\"reading\""));
  CHECK(said(type("SELF_TEST"), "NOT BLANK - LEFT ALONE"));
  CHECK(LittleFS.formats == 0 && LittleFS.files.empty());
  Wire.present = {0x3C}; // Screen comes back on its own
  run(25);
  CHECK(screen("NOT") || screen("SCAN FAILED"));
}
void sensorLost() {
  appSetup();
  run(8);
  takeReference();
  slide(scanPin, true);
  run(10);
  Wire.present = {0x3C};
  run(52);
  CHECK(screen("BME688 not reading") && lastRow("1,1,", "FAILED_AIR_SENSOR"));
}
} // namespace
int main() {
  const char *step = getenv("MOLDSENSE_BOOT");
  int n = step ? atoi(step) : 0;
  if (n == 1)
    firstPowerOn();
  else if (n == 2)
    nextBuilding();
  else if (n == 3)
    everythingMissing();
  else
    sensorLost();
  powerOff();
  printf("PASS: %d whole-app assertions, power-on %d (synthetic board)\n", checks, n);
}
