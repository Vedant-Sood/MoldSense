#include "SpotScreen.h"
#include <stdarg.h>
#include <stdio.h>
namespace ms {
namespace {
void put(ScreenText &t, int row, const char *format, ...) {
  va_list args;
  va_start(args, format);
  vsnprintf(t.line[row], sizeof(t.line[row]), format, args);
  va_end(args);
}
struct Num {
  char s[12];
  Num(float v, int decimals) {
    if (finite(v))
      snprintf(s, sizeof(s), "%.*f", decimals, double(v));
    else
      snprintf(s, sizeof(s), "--");
  }
};
void warmupLine(const SpotView &v, ScreenText &t, int row) {
  if (!v.warmupStarted)
    put(t, row, "Warm-up: no sensor");
  else if (v.warm)
    put(t, row, "Warmed up %lu min", (unsigned long)v.warmupMinutes);
  else
    put(t, row, "Warm-up %02lu:%02lu left", (unsigned long)(v.warmupLeftS / 60),
        (unsigned long)(v.warmupLeftS % 60));
}
const char *partitionShort(const SelfTest &s) {
  if (s.storageFull)
    return "FULL";
  switch (s.partition) {
  case PartitionState::Mounted:
  case PartitionState::FormattedBlank:
    return s.numberStorage ? "OK" : "FAULT";
  case PartitionState::NotBlank:
    return "NOT BLANK!";
  case PartitionState::Missing:
    return "NO PARTITION";
  default:
    return "FAIL";
  }
}
} // namespace
void layoutSpot(const SpotView &v, ScreenText &t) {
  t = ScreenText{};
  const ScanRecord &r = v.result;
  switch (v.page) {
  case SpotPage::SelfTest: {
    const SelfTest &s = v.test;
    put(t, 0, "SELF-TEST %s", s.pass() ? "OK" : "- CHECK");
    put(t, 1, "Sensor  %s", s.bmeFound ? "FOUND" : "NOT FOUND");
    put(t, 2, "BME688  %s", s.bme688 ? "YES" : s.variant >= 0 ? "NO: WRONG CHIP" : "--");
    put(t, 3, "Screen  %s", s.screen ? "OK" : "FAIL");
    put(t, 4, "Storage %s", partitionShort(s));
    put(t, 5, "Comb    %s %s", Num(s.comb, 0).s, s.combOk ? "OK" : "CHECK");
    put(t, 6, "Dry ref %s", s.referenceTaken ? "TAKEN" : "NOT TAKEN");
    break;
  }
  case SpotPage::NextBuildingHold:
    put(t, 0, "BUILDING %lu", (unsigned long)v.building);
    put(t, 2, "Keep both ON for");
    put(t, 3, "the next building");
    put(t, 5, "Let go to cancel");
    break;
  case SpotPage::Ready:
    put(t, 0, "Building %lu  Spot %lu", (unsigned long)v.building, (unsigned long)v.nextSpot);
    put(t, 1, "%s",
        v.mustSwitchOff         ? "SCAN SWITCH OFF FIRST"
        : v.test.storageFull    ? "STORAGE FULL"
        : !v.test.scanStorage   ? "STORAGE FAULT"
        : v.test.referenceTaken ? "READY TO SCAN"
                                : "TAKE DRY REFERENCE");
    warmupLine(v, t, 3);
    if (v.burnInKnown)
      put(t, 4, "Burn-in %s h", Num(v.burnInSeconds / 3600.f, 1).s);
    else
      put(t, 4, "Burn-in: no record");
    put(t, 5, "Humidity %s%%", Num(v.humidity, 1).s);
    put(t, 6, "Temp %s C", Num(v.temperature, 1).s);
    break;
  case SpotPage::Reference:
    put(t, 0, "DRY REFERENCE");
    put(t, 1, "Hold on a dry wall");
    t.bar = v.progress;
    put(t, 5, "%u%%  Keep switch ON", v.progress);
    put(t, 6, "until it finishes");
    break;
  case SpotPage::Scanning:
    put(t, 0, "SCANNING  Spot %lu", (unsigned long)r.spot);
    put(t, 1, "Hold still    %lu s", (unsigned long)v.secondsLeft);
    t.bar = v.progress;
    put(t, 5, "Gas cycles %u +%u/10", v.cycles, v.cycleSteps);
    warmupLine(v, t, 6);
    break;
  case SpotPage::Result:
    if (r.spot && v.save == SaveStatus::Saved)
      put(t, 0, "B%lu S%lu SAVED", (unsigned long)r.building, (unsigned long)r.spot);
    else if (r.spot) // Shorter form, so that a storage problem is never cut off.
      put(t, 0, "B%lu/%lu %s", (unsigned long)r.building, (unsigned long)r.spot,
          saveStatusName(v.save));
    else
      put(t, 0, "B%lu %s", (unsigned long)r.building, saveStatusName(v.save));
    if (r.status == ScanStatus::Ok) {
      // A relative reading against this wall's own dry reference, nothing more.
      put(t, 1, "Damp reading %s/100", Num(r.dampIndex, 0).s);
      put(t, 2, "%s*",
          r.damp == DampLevel::High     ? "WELL ABOVE DRY REF"
          : r.damp == DampLevel::Raised ? "ABOVE DRY REF"
                                        : "NEAR DRY REF");
    } else {
      put(t, 1, "SCAN FAILED-no score");
      put(t, 2, "%s", scanStatusReason(r.status));
    }
    put(t, 3, "Humidity %s%%", Num(r.rawHumidity, 1).s);
    put(t, 4, "Temp %s C", Num(r.rawTemperature, 1).s);
    put(t, 5, "Gas scan %s", r.gas() == GasStatus::None ? "NO DATA" : gasStatusName(r.gas()));
    put(t, 6, "%s",
        !r.warmedUp                  ? "NOT WARMED UP"
        : r.status == ScanStatus::Ok ? "*Provisional limit"
                                     : "");
    break;
  case SpotPage::Notice:
    put(t, 2, "%s", v.notice);
    break;
  }
}
} // namespace ms
