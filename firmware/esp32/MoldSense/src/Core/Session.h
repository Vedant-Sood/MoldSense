#pragma once
#include "Types.h"
namespace ms {
// Counts sensor-running time since power-on. A long sensor outage starts it again.
class WarmupTimer {
public:
  void tick(uint32_t now, bool running) {
    if (running) {
      if (!started_ || elapsed(now, lastSeen_, cfg::warmupGapMs)) {
        started_ = true;
        ms_ = 0;
      } else
        ms_ += uint32_t(now - lastSeen_);
      lastSeen_ = now;
    }
  }
  bool started() const {
    return started_;
  }
  bool done() const {
    return started_ && ms_ >= cfg::warmupMs;
  }
  float minutes() const {
    return float(ms_ / 1000) / 60.f;
  }
  uint32_t secondsLeft() const {
    return done() ? 0 : uint32_t((cfg::warmupMs - ms_ + 999) / 1000);
  }

private:
  bool started_ = false;
  uint32_t lastSeen_ = 0;
  uint64_t ms_ = 0;
};
// Power on with BOTH switches on and hold: move to the next building. Letting go cancels.
class BuildingGesture {
public:
  void begin(bool both, uint32_t now) {
    pending_ = both;
    start_ = now;
  }
  bool pending() const {
    return pending_;
  }
  bool tick(bool both, uint32_t now) {
    if (!pending_)
      return false;
    if (!both) {
      pending_ = false;
      return false;
    }
    if (!elapsed(now, start_, cfg::buildingGestureMs))
      return false;
    pending_ = false;
    return true;
  }

private:
  bool pending_ = false;
  uint32_t start_ = 0;
};
} // namespace ms
