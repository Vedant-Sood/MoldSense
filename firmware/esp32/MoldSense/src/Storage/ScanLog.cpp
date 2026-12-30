#include "ScanLog.h"
#include <stdarg.h>
#include <string.h>
namespace ms {
namespace {
struct Writer {
  char *out;
  size_t size, used = 0;
  bool overflow = false;
  void add(const char *format, ...) {
    if (overflow)
      return;
    va_list args;
    va_start(args, format);
    int n = vsnprintf(out + used, size - used, format, args);
    va_end(args);
    if (n < 0 || size_t(n) >= size - used)
      overflow = true;
    else
      used += n;
  }
  // Missing values are blank, never 0 or "nan".
  void number(float v, int decimals) {
    if (finite(v))
      add("%.*f,", decimals, double(v));
    else
      add(",");
  }
};
} // namespace
const char *saveStatusName(SaveStatus s) {
  return s == SaveStatus::Saved    ? "SAVED"
         : s == SaveStatus::Failed ? "SAVE FAILED"
         : s == SaveStatus::Full   ? "STORAGE FULL"
                                   : "NOT SAVED";
}
const char *scanCsvHeader(char *out, size_t size) {
  Writer w{out, size};
  // The first columns are what LIST_SCANS prints; keep them short and first.
  w.add("building,spot,boot_id,uptime_ms,scan_status,damp_index,damp_level,gas_status,warmed_up,"
        "warmup_minutes,"
        "firmware_version,settings_id,wall_setup_id,duration_ms,"
        "reference_id,reference_uptime_ms,reference_median,reference_sd,reference_samples,"
        "reference_temperature_c,reference_humidity_percent,"
        "comb_raw,comb_raw_min,comb_raw_max,comb_filtered,comb_sd,comb_change,comb_samples,"
        "comb_samples_expected,"
        "raw_temperature_c,raw_humidity_percent,pressure_pa,"
        "gas_cycles,gas_complete_cycles,gas_main_cycle,");
  for (int s = 0; s < hp354::steps; s++)
    w.add("gas_s%d_ohms,", s);
  for (int c = 1; c <= ScanRecord::maxCycles; c++)
    for (int s = 0; s < hp354::steps; s++)
      w.add("c%d_s%d,", c, s);
  w.add("row_crc32");
  return w.overflow ? "" : out;
}
size_t formatScanCsv(const ScanRecord &r, char *out, size_t size) {
  Writer w{out, size};
  w.add("%lu,", (unsigned long)r.building);
  if (r.spot) // An attempt without a reference uses no spot number.
    w.add("%lu", (unsigned long)r.spot);
  w.add(",%08lX,%llu,%s,", (unsigned long)r.bootId, (unsigned long long)r.uptimeMs,
        scanStatusName(r.status));
  w.number(r.dampIndex, 1);
  w.add("%s,%s,%s,", dampName(r.damp), gasStatusName(r.gas()), r.warmedUp ? "YES" : "NO");
  w.number(r.warmupMinutes, 1);
  w.add("%s,%08lX,%lu,%lu,", cfg::firmwareVersion, (unsigned long)r.settingsId,
        (unsigned long)cfg::wallSetupId, (unsigned long)r.durationMs);
  if (r.hasReference) {
    w.add("%08lX,%llu,", (unsigned long)r.referenceId, (unsigned long long)r.referenceUptimeMs);
    w.number(r.reference.median, 3);
    w.number(r.reference.stddev, 3);
    w.add("%u,", r.reference.count);
    w.number(r.reference.temperature, 2);
    w.number(r.reference.humidity, 2);
  } else
    w.add(",,,,,,,");
  w.number(r.combRaw, 1);
  w.number(r.combRawMin, 1);
  w.number(r.combRawMax, 1);
  w.number(r.combFiltered, 3);
  w.number(r.combSd, 3);
  w.number(r.hasReference ? r.combFiltered - r.reference.median : NAN, 3);
  w.add("%u,%u,", r.samples, r.expected);
  w.number(r.rawTemperature, 2);
  w.number(r.rawHumidity, 2);
  w.number(r.pressure, 1);
  w.add("%u,%u,", r.cycleCount, r.completeCycles());
  if (r.mainCycle >= 0)
    w.add("%d", r.mainCycle + 1);
  w.add(",");
  for (int s = 0; s < hp354::steps; s++)
    w.number(r.mainCycle >= 0 ? r.cycles[r.mainCycle].ohms[s] : NAN, 1);
  for (int c = 0; c < ScanRecord::maxCycles; c++)
    for (int s = 0; s < hp354::steps; s++)
      w.number(c < r.cycleCount ? r.cycles[c].ohms[s] : NAN, 1);
  if (w.overflow)
    return 0;
  w.add("%08lX", (unsigned long)crc32(out, w.used)); // Covers everything before it.
  return w.overflow ? 0 : w.used;
}
bool scanRowIntact(const char *row, size_t n) {
  if (n < 9 || row[n - 9] != ',')
    return false;
  char expected[9];
  snprintf(expected, sizeof(expected), "%08lX", (unsigned long)crc32(row, n - 8));
  return !memcmp(expected, row + n - 8, 8);
}
bool ScanLog::full() const {
  if (!fsOk_)
    return false;
  size_t total = LittleFS.totalBytes(), used = LittleFS.usedBytes();
  return total && total < used + rowBytes + cfg::storageReserveBytes;
}
SaveStatus ScanLog::append(const ScanRecord &r) {
  if (!fsOk_)
    return last_ = SaveStatus::Failed;
  if (full())
    return last_ = SaveStatus::Full;
  last_ = SaveStatus::Failed;
  size_t size = 0;
  bool torn = false;
  if (LittleFS.exists(path)) {
    File old = LittleFS.open(path, "r");
    if (!old)
      return last_;
    size = old.size();
    uint8_t end = '\n';
    if (size && (!old.seek(size - 1) || old.read(&end, 1) != 1)) {
      old.close();
      return last_;
    }
    // A row cut short by power loss is left as it is; the new row starts on its own line.
    torn = end != '\n';
    old.close();
  }
  File f = LittleFS.open(path, "a");
  if (!f)
    return last_;
  if (!size || torn) {
    const char *lead = size ? "" : scanCsvHeader(row_, sizeof(row_));
    size_t n = strlen(lead);
    bool ok = f.write(reinterpret_cast<const uint8_t *>(lead), n) == n &&
              f.write(reinterpret_cast<const uint8_t *>("\n"), 1) == 1;
    if (!ok) {
      f.close();
      return last_;
    }
    size += n + 1;
  }
  size_t n = formatScanCsv(r, row_, rowBytes);
  if (!n) {
    f.close();
    return last_;
  }
  row_[n++] = '\n';
  bool ok = f.write(reinterpret_cast<const uint8_t *>(row_), n) == n;
  f.flush();
  f.close(); // LittleFS commits the new length here.
  if (!ok)
    return last_ = full() ? SaveStatus::Full : SaveStatus::Failed;
  // Do not trust the return value alone: read the row back from flash.
  File check = LittleFS.open(path, "r");
  ok = check && check.size() == size + n && check.seek(size);
  uint8_t chunk[64];
  for (size_t at = 0; ok && at < n;) {
    size_t got = check.read(chunk, std::min(sizeof(chunk), n - at));
    ok = got && !memcmp(chunk, row_ + at, got);
    at += got;
  }
  if (check)
    check.close();
  return last_ = ok ? SaveStatus::Saved : SaveStatus::Failed;
}
bool ScanLog::startList() {
  stopList();
  if (!fsOk_ || !LittleFS.exists(path))
    return false;
  list_ = LittleFS.open(path, "r");
  return bool(list_);
}
void ScanLog::stopList() {
  if (list_)
    list_.close();
}
bool ScanLog::nextRow(char *out, size_t outSize, bool &intact) {
  while (list_) {
    size_t n = 0;
    uint8_t c = 0;
    bool any = false, tooLong = false;
    while (list_.read(&c, 1) == 1) {
      any = true;
      if (c == '\n')
        break;
      if (c == '\r')
        continue;
      if (n < rowBytes)
        row_[n++] = char(c);
      else
        tooLong = true;
    }
    if (!any) {
      stopList();
      return false;
    }
    row_[n] = 0;
    if (!n || !strncmp(row_, "building,", 9))
      continue;
    intact = !tooLong && scanRowIntact(row_, n);
    // First ten columns only.
    size_t keep = 0;
    for (int commas = 0; keep < n && keep + 1 < outSize; keep++)
      if (row_[keep] == ',' && ++commas == 10)
        break;
    memcpy(out, row_, keep);
    out[keep] = 0;
    return true;
  }
  return false;
}
bool SpotCounter::begin() {
  open_ = ok_ = prefs_.begin("ms_spot_v1", false);
  if (open_) {
    building_ = prefs_.getUInt("building", 1);
    if (!building_ || building_ > cfg::maxBuilding)
      building_ = 1;
    loadSpot();
  }
  return ok_;
}
void SpotCounter::loadSpot() {
  char key[12];
  snprintf(key, sizeof(key), "n%lu", (unsigned long)building_);
  next_ = open_ ? prefs_.getUInt(key, 1) : 1; // Returning to a building continues its numbers.
  if (!next_)
    next_ = 1;
}
bool SpotCounter::setBuilding(uint32_t n) {
  if (!n || n > cfg::maxBuilding)
    return false;
  bool stored = open_ && prefs_.putUInt("building", n) == sizeof(uint32_t) &&
                prefs_.getUInt("building", 0) == n;
  if (!stored) {
    ok_ = false;
    return false;
  }
  ok_ = true;
  building_ = n;
  loadSpot();
  return true;
}
uint32_t SpotCounter::takeSpot() {
  char key[12];
  snprintf(key, sizeof(key), "n%lu", (unsigned long)building_);
  uint32_t mine = next_++;
  // On a write fault keep counting in RAM; the self-test reports it.
  ok_ = open_ && prefs_.putUInt(key, next_) == sizeof(uint32_t) && prefs_.getUInt(key, 0) == next_;
  return mine;
}
bool readBurnInSeconds(uint32_t &seconds) {
  Preferences p;
  if (!p.begin("ms_burnin", true)) // Read-only: does not create the namespace.
    return false;
  bool found = p.isKey("seconds");
  if (found)
    seconds = p.getUInt("seconds", 0);
  p.end();
  return found;
}
} // namespace ms
