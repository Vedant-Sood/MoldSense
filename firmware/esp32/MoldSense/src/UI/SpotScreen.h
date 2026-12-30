#pragma once
#include "../Analysis/SpotScan.h"
#include "../Storage/ScanLog.h"
#include "../Storage/StorageManager.h"
namespace ms {
enum class SpotPage : uint8_t {
  SelfTest,
  NextBuildingHold,
  Ready,
  Reference,
  Scanning,
  Result,
  Notice
};
struct SelfTest {
  bool bmeFound = false, bme688 = false, bmeReady = false, screen = false, scanStorage = false,
       numberStorage = false, storageFull = false, combOk = false, referenceTaken = false;
  int variant = -1;
  PartitionState partition = PartitionState::Unknown;
  float comb = NAN;
  bool pass() const {
    return bme688 && bmeReady && screen && scanStorage && numberStorage && !storageFull && combOk;
  }
};
struct SpotView {
  SpotPage page = SpotPage::SelfTest;
  SelfTest test;
  uint32_t building = 1, nextSpot = 1;
  bool warm = false, warmupStarted = false, burnInKnown = false;
  uint32_t warmupLeftS = 0, burnInSeconds = 0;
  float warmupMinutes = 0;
  float temperature = NAN, humidity = NAN;
  uint8_t progress = 0, cycles = 0, cycleSteps = 0;
  uint32_t secondsLeft = 0;
  bool mustSwitchOff = false; // Scan switch still on although nothing is running
  SaveStatus save = SaveStatus::NotSaved;
  ScanRecord result;
  const char *notice = "";
};
// Text only, so that wording and width can be checked on a computer. 21 characters fit.
struct ScreenText {
  static constexpr int rows = 7, width = 21;
  char line[rows][width + 1]{};
  int bar = -1; // 0-100 draws a progress bar in the space of row 3
};
void layoutSpot(const SpotView &, ScreenText &);
} // namespace ms
