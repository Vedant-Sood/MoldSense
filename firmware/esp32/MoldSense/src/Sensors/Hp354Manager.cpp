#include "../../Config.h"
#if !MOLDSENSE_USE_BSEC
#include "Hp354Manager.h"
#include <string.h>
namespace ms {
namespace {
// Same acceptance mask as the capture sketch: gas valid, heater stable, new data.
constexpr uint8_t requiredStatus =
    BME68X_GASM_VALID_MSK | BME68X_HEAT_STAB_MSK | BME68X_NEW_DATA_MSK;
} // namespace
void Hp354Manager::begin(StorageManager &, uint32_t now) {
  initialize(now);
}
void Hp354Manager::fail(uint32_t now) {
  ready_ = false;
  retryAt_ = now;
  data_.valid = false;
  data_.gasOhms = NAN;
  assembler_.flush(); // An interrupted cycle is reported as incomplete, never joined to the next.
}
bool Hp354Manager::initialize(uint32_t now) {
  ready_ = false;
  retryAt_ = now;
  Wire.beginTransmission(cfg::bmeAddress);
  if (Wire.endTransmission() != 0) {
    data_.bmeStatus = -2;
    variant_ = -1;
    return false;
  }
  sensor_.begin(cfg::bmeAddress, Wire);
  data_.bmeStatus = sensor_.status;
  if (sensor_.checkStatus() == BME68X_ERROR)
    return false;
  variant_ = sensor_.readReg(BME68X_REG_VARIANT_ID);
  if (variant_ != BME68X_VARIANT_GAS_HIGH)
    return false; // A BME680 answers at the same address but its gas scale is different.
  // Order and arithmetic below are those of beginSensor() in the capture sketch.
  sensor_.setTPH();
  uint16_t temperatures[hp354::steps], multipliers[hp354::steps];
  memcpy(temperatures, hp354::temperatures, sizeof(temperatures));
  memcpy(multipliers, hp354::multipliers, sizeof(multipliers));
  uint32_t tphMs = sensor_.getMeasDur(BME68X_PARALLEL_MODE) / 1000UL;
  uint16_t sharedDuration = hp354::pollMs > tphMs ? hp354::pollMs - tphMs : 1;
  sensor_.setHeaterProf(temperatures, multipliers, sharedDuration, hp354::steps);
  if (sensor_.checkStatus() == BME68X_ERROR) {
    data_.bmeStatus = sensor_.status;
    return false;
  }
  sensor_.setOpMode(BME68X_PARALLEL_MODE);
  data_.bmeStatus = sensor_.status;
  if (sensor_.checkStatus() == BME68X_ERROR)
    return false;
  sensorId_ = sensor_.getUniqueId();
  startedAt_ = lastPoll_ = now;
  ready_ = true;
  return true;
}
void Hp354Manager::tick(uint32_t now) {
  if (!ready_) {
    if (elapsed(now, retryAt_, cfg::retryMs))
      initialize(now);
    return;
  }
  // No sample yet, or samples stopped: restart the sensor rather than showing old values.
  if (elapsed(now, data_.valid ? data_.sampleMs : startedAt_, cfg::hpStaleMs)) {
    data_.bmeStatus = -3;
    fail(now);
    return;
  }
  if (!elapsed(now, lastPoll_, hp354::pollMs))
    return;
  lastPoll_ = now;
  bool any = sensor_.fetchData();
  data_.bmeStatus = sensor_.status;
  if (sensor_.checkStatus() == BME68X_ERROR) {
    fail(now);
    return;
  }
  if (!any)
    return;
  bme68xData sample{};
  uint8_t left = 0;
  do {
    left = sensor_.getData(sample);
    if ((sample.status & requiredStatus) != requiredStatus)
      continue;
    data_.rawTemperature = data_.temperature = sample.temperature;
    data_.rawHumidity = data_.humidity = sample.humidity;
    data_.pressure = sample.pressure;
    data_.valid = finite(sample.temperature) && sample.temperature >= cfg::minAirTemp &&
                  sample.temperature <= cfg::maxAirTemp && sample.humidity > 0 &&
                  sample.humidity <= 100 && sample.pressure >= cfg::minPressurePa &&
                  sample.pressure <= cfg::maxPressurePa;
    data_.sampleMs = now;
    data_.gasOhms = sample.gas_resistance > 0 ? sample.gas_resistance : NAN;
    data_.heaterIndex = sample.gas_index;
    data_.gasObservationMs = now;
    ++data_.observationId;
    assembler_.ingest(sample.gas_index, sample.gas_resistance, now);
  } while (left);
}
} // namespace ms
#endif
