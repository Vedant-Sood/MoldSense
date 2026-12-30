#pragma once
#include "../Core/Math.h"
#include "../Sensors/HeaterScan.h"
namespace ms {
enum class ScanStatus : uint8_t {
  Ok,
  NoReference,
  CombMoved,
  CombNoisy,
  CombFault,
  AirSensor,
  Cancelled
};
enum class DampLevel : uint8_t { NotScored, NearReference, Raised, High };
enum class GasStatus : uint8_t { None, Incomplete, Complete };
const char *scanStatusName(ScanStatus);   // Stored in the CSV
const char *scanStatusReason(ScanStatus); // Shown on the screen
const char *dampName(DampLevel);
const char *gasStatusName(GasStatus);

// Everything saved for one scan. NAN means "not measured" and is written as a blank.
struct ScanRecord {
  static constexpr uint8_t maxCycles = 6; // 60 s holds at most five full HP-354 cycles.
  uint32_t building = 0, spot = 0, bootId = 0, settingsId = 0;
  uint64_t uptimeMs = 0; // When the scan started
  uint32_t durationMs = 0;
  ScanStatus status = ScanStatus::NoReference;
  DampLevel damp = DampLevel::NotScored;
  float dampIndex = NAN;
  bool warmedUp = false;
  float warmupMinutes = 0;
  bool hasReference = false;
  uint32_t referenceId = 0;
  uint64_t referenceUptimeMs = 0;
  Baseline reference;
  float combRaw = NAN, combRawMin = NAN, combRawMax = NAN, combFiltered = NAN, combSd = NAN;
  uint16_t samples = 0, expected = 0;
  // Medians over the scan of the uncorrected sensor values.
  float rawTemperature = NAN, rawHumidity = NAN, pressure = NAN;
  uint8_t cycleCount = 0;
  GasCycle cycles[maxCycles];
  int8_t mainCycle = -1; // Index of the last complete cycle, or -1
  uint8_t completeCycles() const;
  GasStatus gas() const;
};

// One 60 s measurement of one spot. Pure logic: no pins, clock or storage.
class SpotScan {
public:
  void start(uint32_t now, const Baseline &reference);
  void tick(uint32_t now, const WallReading &, const AirReading &);
  void addCycle(const GasCycle &);
  void cancel(uint32_t now);
  bool active() const {
    return active_;
  }
  uint8_t progress(uint32_t now) const;
  uint32_t secondsLeft(uint32_t now) const;
  uint8_t cycles() const {
    return result_.cycleCount;
  }
  // True once after a scan ends for any reason. Caller fills in identity fields.
  bool takeResult(ScanRecord &);

private:
  static constexpr size_t capacity = cfg::spot.durationMs / cfg::spot.sampleMs + 1;
  static constexpr size_t blocks = 5;
  void finish(uint32_t now, bool cancelled);
  ScanStatus judge(float &sd);
  float filtered_[capacity]{}, raw_[capacity]{}, work_[capacity]{};
  float t_[capacity]{}, rh_[capacity]{}, p_[capacity]{};
  uint32_t at_[capacity]{};
  uint32_t start_ = 0, last_ = 0;
  uint16_t count_ = 0, airCount_ = 0, taken_ = 0, rangeFaults_ = 0;
  bool active_ = false, ready_ = false;
  ScanRecord result_;
};
uint32_t settingsId(); // Fingerprint of every setting that affects a saved scan.
} // namespace ms
