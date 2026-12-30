#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <Preferences.h>
#include "../Analysis/SpotScan.h"
namespace ms {
enum class SaveStatus : uint8_t { NotSaved, Saved, Failed, Full };
const char *saveStatusName(SaveStatus);
const char *scanCsvHeader(char *out, size_t size);
// Writes one CSV row without a newline, ending in its own CRC32. Returns 0 if it does not fit.
size_t formatScanCsv(const ScanRecord &, char *out, size_t size);
bool scanRowIntact(const char *row, size_t length);

// Append-only scan history. Rows are never rewritten or removed by the firmware.
class ScanLog {
public:
  static constexpr const char *path = "/ms_scans.csv";
  static constexpr size_t rowBytes = 1536;
  void begin(bool filesystemOk) {
    fsOk_ = filesystemOk;
    last_ = SaveStatus::NotSaved;
  }
  // Opens, appends, closes, then reopens and compares what is on flash.
  SaveStatus append(const ScanRecord &);
  SaveStatus last() const {
    return last_;
  }
  bool full() const;
  // Listing: one row per call so telemetry and the screen keep running.
  bool startList();
  bool listing() const {
    return bool(list_);
  }
  void stopList();
  bool nextRow(char *out, size_t size, bool &intact); // Header and blank lines are skipped.

private:
  bool fsOk_ = false;
  SaveStatus last_ = SaveStatus::NotSaved;
  File list_;
  char row_[rowBytes + 2]{};
};

// Building and next-spot numbers in NVS. A spot number is used up before its scan starts, so
// losing power mid-scan can skip a number but can never reuse one.
class SpotCounter {
public:
  bool begin();
  uint32_t building() const {
    return building_;
  }
  uint32_t nextSpot() const {
    return next_;
  }
  bool ok() const {
    return ok_;
  }
  bool setBuilding(uint32_t);
  uint32_t takeSpot();

private:
  void loadSpot();
  Preferences prefs_;
  uint32_t building_ = 1, next_ = 1;
  bool open_ = false, ok_ = false;
};
// Reads the burn-in sketch's total. Opens its namespace read-only; never writes to it.
bool readBurnInSeconds(uint32_t &seconds);
} // namespace ms
