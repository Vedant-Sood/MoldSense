#include "HeaterScan.h"
namespace ms {
void HeaterScanAssembler::flush() {
  if (!current_.mask)
    return;
  if (closedCount_ == 2) { // Only if the caller stopped draining; keep the newest.
    closed_[0] = closed_[1];
    closedCount_ = 1;
  }
  closed_[closedCount_++] = current_;
  current_ = GasCycle{};
}
bool HeaterScanAssembler::take(GasCycle &out) {
  if (!closedCount_)
    return false;
  out = closed_[0];
  closed_[0] = closed_[1];
  --closedCount_;
  return true;
}
void HeaterScanAssembler::ingest(uint8_t step, float ohms, uint32_t now) {
  if (step >= hp354::steps || !finite(ohms) || ohms <= 0)
    return; // Unusable sample: the step stays missing.
  // Steps only move forwards inside a cycle, and a long silence means at least one was lost.
  if (current_.mask && (step <= lastStep_ || elapsed(now, current_.endMs, hp354::maxStepGapMs)))
    flush();
  if (!current_.mask) {
    current_.number = nextNumber_++;
    current_.startMs = now;
  }
  current_.ohms[step] = ohms;
  current_.mask |= 1u << step;
  current_.endMs = now;
  lastStep_ = step;
  if (step == hp354::steps - 1)
    flush(); // Do not wait for the next cycle to begin.
}
} // namespace ms
