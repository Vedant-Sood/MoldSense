#pragma once
#include "Arduino.h"
#include "Wire.h"
#include "../../vendor/BME68x_Sensor_library/src/bme68x/bme68x_defs.h"
#include <math.h>
#define BME68X_ERROR INT8_C(-1)
#define BME68X_WARNING INT8_C(1)
typedef struct bme68x_data bme68xData;
// SYNTHETIC sensor: made-up resistances delivered on the HP-354 schedule it is given.
struct SyntheticBme {
  inline static int variant = 1, skipStep = -1;
  inline static bool failing = false;
  inline static uint16_t temperatures[10], multipliers[10], sharedMs = 0;
  static float ohms(int step, uint32_t cycle) {
    return 100000.f + 1000.f * step + 10.f * cycle;
  }
};
class Bme68x {
public:
  int8_t status = 0;
  void begin(uint8_t, TwoWire &) {
    status = SyntheticBme::failing ? -2 : 0;
  }
  int8_t checkStatus() {
    return status < 0 ? BME68X_ERROR : status > 0 ? BME68X_WARNING : 0;
  }
  uint8_t readReg(uint8_t) {
    return SyntheticBme::variant;
  }
  void setTPH() {}
  uint32_t getMeasDur(uint8_t) {
    return 41000;
  }
  void setHeaterProf(uint16_t *t, uint16_t *m, uint16_t shared, uint8_t) {
    memcpy(SyntheticBme::temperatures, t, 20);
    memcpy(SyntheticBme::multipliers, m, 20);
    SyntheticBme::sharedMs = shared;
  }
  void setOpMode(uint8_t) {
    step_ = 0;
    cycle_ = 0;
    due_ = millis() + SyntheticBme::multipliers[0] * 140;
  }
  uint32_t getUniqueId() {
    return 0x1234;
  }
  uint8_t fetchData() {
    status = 0;
    if (SyntheticBme::failing || !Wire.present.count(0x76)) {
      status = -2;
      return 0;
    }
    if (int32_t(millis() - due_) < 0) {
      status = BME68X_W_NO_NEW_DATA;
      return 0;
    }
    return 1;
  }
  uint8_t getData(bme68xData &d) {
    d.status = step_ == SyntheticBme::skipStep
                   ? BME68X_NEW_DATA_MSK // heater not stable
                   : BME68X_NEW_DATA_MSK | BME68X_GASM_VALID_MSK | BME68X_HEAT_STAB_MSK;
    d.gas_index = step_;
    d.gas_resistance = SyntheticBme::ohms(step_, cycle_);
    d.temperature = 28;
    d.humidity = 60;
    d.pressure = 101325;
    if (++step_ == 10) {
      step_ = 0;
      ++cycle_;
    }
    due_ += SyntheticBme::multipliers[step_] * 140;
    return 0;
  }

private:
  int step_ = 0;
  uint32_t cycle_ = 0, due_ = 0;
};
