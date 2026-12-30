#pragma once
#include <Wire.h>
#include <bme68xLibrary.h>
#include "HeaterScan.h"
#include "../Storage/StorageManager.h"
#include "../Analysis/MoldVOCClassifier.h"
namespace ms {
// Default sensor driver: raw HP-354 ten-step scans through Bosch's open BME68x library.
// No BSEC, so IAQ/eCO2/bVOC and heat compensation do not exist in this build.
class Hp354Manager {
public:
  void begin(StorageManager &, uint32_t now);
  void tick(uint32_t now);
  const AirReading &reading() const {
    return data_;
  }
  bool ready() const {
    return ready_;
  }
  bool modelAccepted() const {
    return false;
  }
  ModelMetadata metadata() const {
    return {};
  }
  const char *stateStatus() const {
    return "NOT USED (HP-354)";
  }
  const char *gasProfile() const {
    return "HP354_10STEP_RAW";
  }
  uint32_t identity() const {
    return 0;
  }
  uint32_t sensorId() const {
    return sensorId_;
  }
  // Register 0xF0: 1 = BME688, 0 = BME680, -1 = never read.
  int variant() const {
    return variant_;
  }
  bool takeCycle(GasCycle &out) {
    return assembler_.take(out);
  }
  const GasCycle &currentCycle() const {
    return assembler_.current();
  }

private:
  bool initialize(uint32_t now);
  void fail(uint32_t now);
  Bme68x sensor_;
  HeaterScanAssembler assembler_;
  AirReading data_;
  uint32_t lastPoll_ = 0, retryAt_ = 0, startedAt_ = 0, sensorId_ = 0;
  int variant_ = -1;
  bool ready_ = false;
};
} // namespace ms
