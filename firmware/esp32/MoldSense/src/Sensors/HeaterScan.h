#pragma once
#include "../Core/Types.h"
namespace ms {
// Bosch HP-354, copied exactly from firmware/tools/one_shot_bme_ai_capture. Readings are only
// comparable with earlier captures while these three tables/timings stay identical.
namespace hp354 {
constexpr uint8_t steps = 10;
constexpr uint32_t pollMs = 140; // Also the profile time base.
constexpr uint16_t temperatures[steps] = {320, 100, 100, 100, 200, 200, 200, 320, 320, 320};
constexpr uint16_t multipliers[steps] = {5, 2, 10, 30, 5, 5, 5, 5, 5, 5};
constexpr uint32_t cycleMs = 77 * pollMs;       // 10.78 s
constexpr uint32_t maxStepGapMs = 8000;         // Longest real step is 4.2 s; a lost cycle is >10 s.
constexpr uint16_t completeMask = (1u << steps) - 1;
} // namespace hp354

// One pass through the ten heater steps. A step that was not measured stays NAN: steps are never
// averaged, interpolated or carried over from another cycle.
struct GasCycle {
  float ohms[hp354::steps] = {NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN};
  uint16_t mask = 0;
  uint32_t number = 0, startMs = 0, endMs = 0;
  bool complete() const {
    return mask == hp354::completeMask;
  }
};

class HeaterScanAssembler {
public:
  void ingest(uint8_t step, float ohms, uint32_t now);
  // Closes whatever is in progress (sensor fault or end of a spot scan).
  void flush();
  // Closed cycles, oldest first, complete or not. Drain after every ingest/flush.
  bool take(GasCycle &out);
  const GasCycle &current() const {
    return current_;
  }

private:
  GasCycle current_, closed_[2];
  uint8_t closedCount_ = 0, lastStep_ = 0;
  uint32_t nextNumber_ = 1;
};
} // namespace ms
