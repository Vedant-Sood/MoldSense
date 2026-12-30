#include "SpotScan.h"
#include "../Sensors/WallMoisture.h"
#include <string.h>
namespace ms {
const char *scanStatusName(ScanStatus s) {
  switch (s) {
  case ScanStatus::Ok:
    return "OK";
  case ScanStatus::NoReference:
    return "FAILED_NO_REFERENCE";
  case ScanStatus::CombMoved:
    return "FAILED_COMB_MOVED";
  case ScanStatus::CombNoisy:
    return "FAILED_COMB_NOISY";
  case ScanStatus::CombFault:
    return "FAILED_COMB_FAULT";
  case ScanStatus::AirSensor:
    return "FAILED_AIR_SENSOR";
  default:
    return "FAILED_CANCELLED";
  }
}
const char *scanStatusReason(ScanStatus s) {
  switch (s) {
  case ScanStatus::Ok:
    return "OK";
  case ScanStatus::NoReference:
    return "TAKE DRY REFERENCE";
  case ScanStatus::CombMoved:
    return "Comb moved";
  case ScanStatus::CombNoisy:
    return "Comb too noisy";
  case ScanStatus::CombFault:
    return "Comb open/shorted";
  case ScanStatus::AirSensor:
    return "BME688 not reading";
  default:
    return "Switched off early";
  }
}
const char *dampName(DampLevel d) {
  switch (d) {
  case DampLevel::NearReference:
    return "NEAR_REFERENCE";
  case DampLevel::Raised:
    return "RAISED";
  case DampLevel::High:
    return "HIGH";
  default:
    return "NOT_SCORED";
  }
}
const char *gasStatusName(GasStatus g) {
  return g == GasStatus::Complete ? "COMPLETE" : g == GasStatus::Incomplete ? "INCOMPLETE" : "NONE";
}
uint8_t ScanRecord::completeCycles() const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < cycleCount; i++)
    n += cycles[i].complete();
  return n;
}
GasStatus ScanRecord::gas() const {
  return mainCycle >= 0 ? GasStatus::Complete
         : cycleCount   ? GasStatus::Incomplete
                        : GasStatus::None;
}
uint32_t settingsId() {
  // Hash fields one by one so struct padding can never change the fingerprint.
  float f[] = {cfg::spot.minCoverage,
               cfg::spot.moveBlockFraction,
               cfg::spot.moveSampleFraction,
               cfg::spot.moveMaxSamples,
               cfg::spot.noiseFraction,
               cfg::spot.dampRaised,
               cfg::spot.dampHigh,
               cfg::wetDirection,
               cfg::dryDeadbandFraction,
               cfg::wetSpanFraction,
               cfg::noiseSigmaMultiplier,
               cfg::noiseFloor,
               cfg::wallEmaAlpha,
               cfg::maxBatchSpreadFraction,
               cfg::bmeTemperatureOffset,
               cfg::baselineMinCoverage,
               cfg::baselineMaxCV,
               cfg::baselineMaxDrift,
               cfg::baselineMaxRhRange,
               cfg::baselineMaxTempRange};
  uint32_t u[] = {crc32(f, sizeof(f)),
                  wallIdentity(),
                  uint32_t(MOLDSENSE_USE_BSEC),
                  cfg::spot.durationMs,
                  cfg::spot.sampleMs,
                  cfg::spot.settleMs,
                  cfg::warmupMs,
                  cfg::wallSampleMs,
                  uint32_t(cfg::medianWindow),
                  cfg::baselineDurationMs,
                  cfg::baselineSampleMs,
                  hp354::pollMs,
                  crc32(hp354::temperatures, sizeof(hp354::temperatures)),
                  crc32(hp354::multipliers, sizeof(hp354::multipliers))};
  return crc32(u, sizeof(u));
}
void SpotScan::start(uint32_t now, const Baseline &reference) {
  result_ = ScanRecord{};
  result_.hasReference = true;
  result_.reference = reference;
  start_ = last_ = now;
  count_ = airCount_ = taken_ = rangeFaults_ = 0;
  active_ = true;
  ready_ = false;
}
uint8_t SpotScan::progress(uint32_t now) const {
  return uint8_t(fminf(100.f, 100.f * uint32_t(now - start_) / cfg::spot.durationMs));
}
uint32_t SpotScan::secondsLeft(uint32_t now) const {
  uint32_t used = now - start_;
  return used >= cfg::spot.durationMs ? 0 : (cfg::spot.durationMs - used + 999) / 1000;
}
void SpotScan::addCycle(const GasCycle &c) {
  // The first step must have begun after the scan did, so no earlier spot's air is included.
  constexpr uint32_t firstStepMs = hp354::multipliers[0] * hp354::pollMs;
  if (!active_ || !c.mask || result_.cycleCount >= ScanRecord::maxCycles ||
      int32_t(c.startMs - firstStepMs - start_) < 0)
    return;
  if (c.complete())
    result_.mainCycle = result_.cycleCount;
  result_.cycles[result_.cycleCount++] = c;
}
void SpotScan::tick(uint32_t now, const WallReading &w, const AirReading &a) {
  if (!active_)
    return;
  if (elapsed(now, last_, cfg::spot.sampleMs)) {
    last_ = now;
    if (elapsed(now, start_, cfg::spot.settleMs)) {
      if (taken_ < capacity)
        ++taken_;
      if (w.status == WallStatus::RangeFault)
        ++rangeFaults_;
      if (count_ < capacity && w.valid && finite(w.filtered) &&
          !elapsed(now, w.sampleMs, cfg::wallStaleMs)) {
        filtered_[count_] = w.filtered;
        raw_[count_] = w.raw;
        at_[count_++] = now - start_ - cfg::spot.settleMs;
      }
      if (airCount_ < capacity && a.valid && !elapsed(now, a.sampleMs, cfg::hpStaleMs)) {
        t_[airCount_] = a.rawTemperature;
        rh_[airCount_] = a.rawHumidity;
        p_[airCount_++] = a.pressure;
      }
    }
  }
  if (elapsed(now, start_, cfg::spot.durationMs))
    finish(now, false);
}
void SpotScan::cancel(uint32_t now) {
  if (active_)
    finish(now, true);
}
ScanStatus SpotScan::judge(float &sd) {
  const auto &c = cfg::spot;
  const uint32_t window = c.durationMs - c.settleMs;
  const size_t expected = window / c.sampleMs, required = size_t(expected * c.minCoverage);
  result_.expected = expected;
  if (rangeFaults_ > expected - required)
    return ScanStatus::CombFault;
  if (count_ < required)
    return ScanStatus::CombNoisy; // The front end rejected too many samples as unstable.
  const float med = result_.combFiltered;
  // Slow or lasting movement: compare the median of each fifth of the scan.
  float lo = INFINITY, hi = -INFINITY;
  for (size_t b = 0; b < blocks; b++) {
    size_t n = 0;
    for (size_t i = 0; i < count_; i++)
      if (at_[i] * blocks / (window + 1) == b)
        work_[n++] = filtered_[i];
    if (!n)
      continue;
    float m = median(work_, n);
    lo = fminf(lo, m);
    hi = fmaxf(hi, m);
  }
  if (hi - lo > fmaxf(cfg::noiseFloor, med * c.moveBlockFraction))
    return ScanStatus::CombMoved;
  // Brief movement: too many samples far from the median.
  const float jump = fmaxf(2 * cfg::noiseFloor, med * c.moveSampleFraction);
  size_t far = 0, n = 0;
  double sum = 0, sum2 = 0;
  for (size_t i = 0; i < count_; i++) {
    if (fabsf(filtered_[i] - med) > jump) {
      ++far;
      continue;
    }
    ++n;
    sum += filtered_[i];
    sum2 += double(filtered_[i]) * filtered_[i];
  }
  if (far > count_ * c.moveMaxSamples)
    return ScanStatus::CombMoved;
  sd = n > 1 ? float(sqrt(fmax(0.0, (sum2 - sum * sum / n) / (n - 1)))) : 0;
  if (sd > fmaxf(cfg::noiseFloor / 2, med * c.noiseFraction))
    return ScanStatus::CombNoisy;
  if (airCount_ < required)
    return ScanStatus::AirSensor;
  return ScanStatus::Ok;
}
void SpotScan::finish(uint32_t now, bool cancelled) {
  auto med = [this](const float *v, size_t n) {
    memcpy(work_, v, n * sizeof(float));
    return median(work_, n);
  };
  active_ = false;
  ready_ = true;
  result_.durationMs = now - start_;
  result_.samples = count_;
  if (count_) {
    result_.combFiltered = med(filtered_, count_);
    result_.combRaw = med(raw_, count_);
    result_.combRawMin = work_[0];
    result_.combRawMax = work_[count_ - 1];
  }
  if (airCount_) {
    result_.rawTemperature = med(t_, airCount_);
    result_.rawHumidity = med(rh_, airCount_);
    result_.pressure = med(p_, airCount_);
  }
  ScanStatus s = judge(result_.combSd);
  result_.status = cancelled ? ScanStatus::Cancelled : s;
  if (result_.status != ScanStatus::Ok)
    return; // Measurements are kept, but a failed scan is never scored.
  result_.dampIndex = wallIndex(result_.combFiltered, result_.reference);
  result_.damp = result_.dampIndex >= cfg::spot.dampHigh     ? DampLevel::High
                 : result_.dampIndex >= cfg::spot.dampRaised ? DampLevel::Raised
                                                             : DampLevel::NearReference;
}
bool SpotScan::takeResult(ScanRecord &out) {
  if (!ready_)
    return false;
  ready_ = false;
  out = result_;
  return true;
}
} // namespace ms
