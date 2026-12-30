#include "ResearchProtocol.h"
#include "../Models/MoldModelConfig.h"
#include <stdarg.h>
namespace ms {
void ResearchProtocol::begin(Console &c, uint32_t session) {
  console_ = &c;
  boot_ = session;
  snprintf(device_, sizeof(device_), "MOLDSENSE_%012llX", (unsigned long long)ESP.getEfuseMac());
}
void ResearchProtocol::add(const char *format, ...) {
  if (overflow_)
    return;
  va_list args;
  va_start(args, format);
  int n = vsnprintf(packet_ + used_, sizeof(packet_) - used_, format, args);
  va_end(args);
  if (n < 0 || size_t(n) >= sizeof(packet_) - used_) {
    overflow_ = true;
    return;
  }
  used_ += n;
}
void ResearchProtocol::packet(const char *type, uint64_t uptime) {
  used_ = 0;
  overflow_ = false;
  add("{\"type\":\"%s\",\"protocol_version\":1,\"device_id\":\"%s\",\"firmware_version\":\"%s\","
      "\"boot_id\":\"%08lX\",\"sequence\":%llu,\"uptime_ms\":%llu",
      type, device_, cfg::firmwareVersion, (unsigned long)boot_, (unsigned long long)sequence_++,
      (unsigned long long)uptime);
}
void ResearchProtocol::number(const char *key, double value) {
  if (isfinite(value))
    add(",\"%s\":%.6g", key, value);
  else
    add(",\"%s\":null", key);
}
void ResearchProtocol::null(const char *key) {
  add(",\"%s\":null", key);
}
void ResearchProtocol::integer(const char *key, uint64_t value) {
  add(",\"%s\":%llu", key, (unsigned long long)value);
}
void ResearchProtocol::boolean(const char *key, bool value) {
  add(",\"%s\":%s", key, value ? "true" : "false");
}
void ResearchProtocol::text(const char *key, const char *value) {
  add(",\"%s\":\"", key);
  for (size_t i = 0; value && value[i]; i++) {
    unsigned char c = value[i];
    if (c == '"' || c == '\\')
      add("\\%c", c);
    else if (c >= 32 && c < 127)
      add("%c", c);
    else
      add("?");
  }
  add("\"");
}
void ResearchProtocol::finish() {
  add("}\n");
  if (!overflow_)
    console_->print("%s", packet_);
}
void ResearchProtocol::ack(const char *command, uint32_t request, bool success, const char *reason,
                           uint64_t uptime, uint32_t token) {
  packet("command_ack", uptime);
  integer("request_id", request);
  text("command", command);
  boolean("success", success);
  text("reason", reason);
  if (token) {
    char value[9];
    snprintf(value, sizeof(value), "%08lX", (unsigned long)token);
    text("confirmation_token", value);
  }
  finish();
}
void ResearchProtocol::reading(const ViewState &v, uint32_t site, uint64_t uptime,
                               uint32_t interval) {
  packet("reading", uptime);
  integer("site_id", site);
  integer("sample_interval_ms", interval);
  text("operating_mode", v.monitor ? "MONITOR" : "SPOT");
  // temperature_c/humidity_percent mean heat-compensated values. Without BSEC they do not exist.
  bool compensated = v.air.valid && v.air.compensated;
  number("temperature_c", compensated ? v.air.temperature : NAN);
  number("raw_temperature_c", v.air.rawTemperature);
  number("humidity_percent", compensated ? v.air.humidity : NAN);
  number("raw_humidity_percent", v.air.rawHumidity);
  number("pressure_pa", v.air.valid ? v.air.pressure : NAN);
  number("dew_point_c", v.risk.dewPoint);
  number("gas_resistance_ohms", v.air.valid ? v.air.gasOhms : NAN);
  integer("gas_observation_id", v.air.observationId);
  integer("gas_heater_index", v.air.heaterIndex);
  integer("gas_sample_uptime_ms", v.air.gasObservationMs);
  integer("air_sample_uptime_ms", v.air.sampleMs);
  integer("wall_sample_uptime_ms", v.wall.sampleMs);
  number("wall_cap_raw", v.wall.raw);
  number("wall_cap_filtered", v.wall.valid ? v.wall.filtered : NAN);
  number("wall_moisture_index", v.wall.valid ? v.wall.index : NAN);
  number("wall_baseline", v.wall.baseline);
  number("wall_deviation", v.wall.valid ? v.wall.delta : NAN);
  number("wall_calibration_confidence", v.wall.confidence);
  number("iaq", v.air.iaqValid ? v.air.iaq : NAN);
  number("static_iaq", v.air.iaqValid ? v.air.staticIaq : NAN);
  if (v.air.bsecOutputs)
    integer("iaq_accuracy", v.air.iaqAccuracy);
  else
    null("iaq_accuracy");
  number("co2_equivalent_ppm", v.air.iaqValid ? v.air.co2Equivalent : NAN);
  number("breath_voc_equivalent_ppm", v.air.iaqValid ? v.air.breathVocEquivalent : NAN);
  if (v.air.bsecOutputs)
    integer("stabilization_status", v.air.stabilization);
  else
    null("stabilization_status");
  if (v.air.bsecOutputs)
    integer("run_in_status", v.air.runIn);
  else
    null("run_in_status");
  number("mold_probability", v.risk.valid ? v.risk.probability : NAN);
  number("confidence", v.risk.confidence);
  text("risk_level", riskName(v.risk.level));
  text("score_semantics", "UNVALIDATED_SCREENING_INDEX");
  number("environment_risk", v.risk.environment);
  number("condensation_risk", v.risk.condensation);
  number("voc_mold_probability", v.voc.probability);
  number("environment_contribution", v.risk.contributions[0]);
  number("wall_contribution", v.risk.contributions[1]);
  number("condensation_contribution", v.risk.contributions[2]);
  number("voc_contribution", v.risk.contributions[3]);
  number("rh_exposure_hours", v.risk.rhHours);
  number("wall_exposure_hours", v.risk.wallHours);
  boolean("air_valid", v.air.valid);
  boolean("wall_valid", v.wall.valid);
  boolean("baseline_valid", v.baseline);
  text("wall_status", wallName(v.wall.status));
  text("model_status", v.voc.status);
  text("model_sha256", moldmodel::sha256);
  integer("baseline_id", v.baselineId);
  text("data_quality", !v.air.valid || !v.wall.valid                      ? "SENSOR_ERROR"
                       : (v.air.bsecOutputs ? v.air.runIn == 0 : !v.warm) ? "WARMING_UP"
                                                                          : "VALID");
  finish();
}
void ResearchProtocol::array(const float *values, size_t n) {
  add("[");
  for (size_t i = 0; i < n; i++)
    if (finite(values[i]))
      add("%s%.1f", i ? "," : "", double(values[i]));
    else
      add("%snull", i ? "," : "");
  add("]");
}
void ResearchProtocol::scan(const ScanRecord &r, SaveStatus save, uint64_t uptime) {
  packet("scan_result", uptime);
  integer("building_number", r.building);
  if (r.spot)
    integer("spot_number", r.spot);
  else
    null("spot_number");
  integer("scan_uptime_ms", r.uptimeMs);
  integer("scan_duration_ms", r.durationMs);
  text("scan_status", scanStatusName(r.status));
  text("save_status", saveStatusName(save));
  number("damp_reading_index", r.dampIndex);
  text("damp_level", dampName(r.damp));
  text("damp_semantics", "RELATIVE_TO_DRY_REFERENCE_PROVISIONAL_LIMITS");
  boolean("warmed_up", r.warmedUp);
  number("warmup_minutes", r.warmupMinutes);
  char id[9];
  snprintf(id, sizeof(id), "%08lX", (unsigned long)r.settingsId);
  text("settings_id", id);
  number("reference_median", r.hasReference ? r.reference.median : NAN);
  number("comb_raw", r.combRaw);
  number("comb_filtered", r.combFiltered);
  number("comb_sd", r.combSd);
  number("raw_temperature_c", r.rawTemperature);
  number("raw_humidity_percent", r.rawHumidity);
  number("pressure_pa", r.pressure);
  text("gas_status", gasStatusName(r.gas()));
  if (r.mainCycle >= 0)
    integer("gas_main_cycle", r.mainCycle + 1);
  else
    null("gas_main_cycle");
  add(",\"gas_cycles_ohms\":[");
  for (uint8_t i = 0; i < r.cycleCount; i++) {
    if (i)
      add(",");
    array(r.cycles[i].ohms, hp354::steps);
  }
  add("]");
  finish();
}
} // namespace ms
