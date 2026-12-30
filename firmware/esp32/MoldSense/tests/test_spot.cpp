// Spot scan, HP-354 cycles, storage and screen text. Every reading here is synthetic.
#include <Arduino.h>
#include <esp_partition.h>
#include "../src/Core/Session.h"
#include "../src/Sensors/Hp354Manager.h"
#include "../src/Storage/ScanLog.h"
#include "../src/Storage/StorageManager.h"
#include "../src/UI/SpotScreen.h"
#include "check.h"
#include <fstream>
#include <functional>
#include <sstream>
using namespace ms;
namespace {
Baseline reference() {
  Baseline b;
  b.setupId = wallIdentity();
  b.mean = b.median = 100;
  b.stddev = .2f;
  b.count = b.total = 120;
  b.confidence = 100;
  b.temperature = 25;
  b.humidity = 50;
  return b;
}
std::vector<GasCycle> drain(HeaterScanAssembler &h) {
  std::vector<GasCycle> out;
  GasCycle c;
  while (h.take(c))
    out.push_back(c);
  return out;
}
// Runs a scan with comb(t) counts; NAN means the front end rejected that sample.
ScanRecord runScan(std::function<float(uint32_t)> comb, bool air = true, uint32_t cancelAt = 0,
                   uint32_t start = 1000) {
  static SpotScan scan;
  scan.start(start, reference());
  WallReading w;
  AirReading a;
  a.valid = air;
  a.rawTemperature = a.temperature = 28;
  a.rawHumidity = a.humidity = 60;
  a.pressure = 101325;
  for (uint32_t t = 100; scan.active(); t += 100) {
    float v = comb(t);
    w.raw = w.filtered = v;
    w.valid = ms::finite(v) && v > 2;
    w.status = w.valid ? WallStatus::Ok : v <= 2 ? WallStatus::RangeFault : WallStatus::Noisy;
    w.sampleMs = a.sampleMs = start + t;
    if (cancelAt && t >= cancelAt)
      scan.cancel(start + t);
    scan.tick(start + t, w, a);
  }
  ScanRecord r;
  CHECK(scan.takeResult(r));
  CHECK(!scan.takeResult(r));
  return r;
}
std::vector<std::string> split(const std::string &s, char by) {
  std::vector<std::string> out(1);
  for (char c : s)
    if (c == by)
      out.emplace_back();
    else
      out.back() += c;
  return out;
}
std::string field(const std::string &file, size_t row, const char *name) {
  auto lines = split(file, '\n');
  auto head = split(lines[0], ','), cells = split(lines.at(row), ',');
  CHECK(head.size() == cells.size());
  for (size_t i = 0; i < head.size(); i++)
    if (head[i] == name)
      return cells[i];
  CHECK(!"unknown column");
  return "";
}

void heaterProfile() {
  // Read the capture sketch itself, so that the two can never drift apart unnoticed.
  std::ifstream in(CAPTURE_SKETCH);
  std::stringstream text;
  text << in.rdbuf();
  auto numbers = [&](const char *after, char open, char close) {
    std::string s = text.str();
    size_t a = s.find(after);
    CHECK(a != std::string::npos);
    a = s.find(open, a) + 1;
    std::vector<int> out;
    for (auto &x : split(s.substr(a, s.find(close, a) - a), ','))
      out.push_back(atoi(x.c_str() + x.find_first_of("0123456789")));
    return out;
  };
  auto t = numbers("HEATER_TEMPERATURES[10]", '{', '}');
  auto m = numbers("HEATER_MULTIPLIERS[10]", '{', '}');
  CHECK(t.size() == 10 && m.size() == 10);
  uint32_t total = 0;
  for (int i = 0; i < 10; i++) {
    CHECK(t[i] == hp354::temperatures[i] && m[i] == hp354::multipliers[i]);
    total += m[i];
  }
  CHECK(numbers("POLL_MS", '=', ';')[0] == int(hp354::pollMs));
  CHECK(total * hp354::pollMs == hp354::cycleMs && hp354::cycleMs == 10780);
}
void heaterCycles() {
  HeaterScanAssembler h;
  uint32_t now = 1000;
  auto send = [&](int step, float ohms) {
    now += hp354::multipliers[step] * 140;
    h.ingest(step, ohms, now);
  };
  for (int i = 0; i < 10; i++)
    send(i, 1000 + i);
  auto done = drain(h);
  CHECK(done.size() == 1 && done[0].complete());
  for (int i = 0; i < 10; i++)
    CHECK(done[0].ohms[i] == 1000 + i);
  // Step 4 never arrives: it stays missing, nothing is filled in from the cycle before.
  for (int i = 0; i < 10; i++)
    if (i != 4)
      send(i, 2000 + i);
  done = drain(h);
  CHECK(done.size() == 1 && !done[0].complete() && !ms::finite(done[0].ohms[4]));
  CHECK(done[0].ohms[3] == 2003 && done[0].ohms[5] == 2005);
  // Unusable values count as missing.
  h.ingest(0, NAN, now += 700);
  h.ingest(1, 0, now += 700);
  h.ingest(200, 5, now += 700);
  CHECK(!h.current().mask);
  // The end of one cycle and the start of the next are never joined.
  send(0, 1);
  send(1, 1);
  now += 20000;
  h.ingest(2, 1, now);
  done = drain(h);
  CHECK(done.size() == 1 && done[0].mask == 3);
  // A partial cycle followed by a lone step 9 gives two separate incomplete cycles.
  now += 20000;
  h.ingest(9, 1, now);
  done = drain(h);
  CHECK(done.size() == 2 && done[0].mask == 4 && done[1].mask == 1 << 9);
  CHECK(done[1].number == done[0].number + 1);
}
void spotScans() {
  auto steady = [](uint32_t t) { return 100 + (t / 100 % 3 - 1.f) * .1f; };
  ScanRecord r = runScan(steady);
  CHECK(r.status == ScanStatus::Ok && r.damp == DampLevel::NearReference && r.dampIndex == 0);
  CHECK(r.durationMs == 60000 && r.samples >= 109 && r.rawHumidity == 60);
  // Two spots in a row: the wet one must not leak into the next.
  r = runScan([](uint32_t) { return 65.f; });
  CHECK(r.status == ScanStatus::Ok && r.damp == DampLevel::High && r.dampIndex == 100);
  r = runScan(steady);
  CHECK(r.status == ScanStatus::Ok && r.dampIndex == 0);
  // Reading exactly between dry and full scale.
  r = runScan([](uint32_t) { return 84.f; });
  CHECK(r.damp == DampLevel::Raised && r.dampIndex > 40 && r.dampIndex < 60);
  // Failures keep the measurements but are never scored.
  auto failed = [](const ScanRecord &x, ScanStatus s) {
    return x.status == s && x.damp == DampLevel::NotScored && !ms::finite(x.dampIndex);
  };
  r = runScan([](uint32_t t) { return t < 30000 ? 70.f : 100.f; });
  CHECK(failed(r, ScanStatus::CombMoved) && ms::finite(r.combFiltered));
  r = runScan([](uint32_t t) { return t > 20000 && t < 29000 ? 160.f : 100.f; });
  CHECK(failed(r, ScanStatus::CombMoved));
  r = runScan([](uint32_t t) { return 100 + (t / 500 % 3 - 1.f) * 5; });
  CHECK(failed(r, ScanStatus::CombNoisy));
  r = runScan([](uint32_t t) { return t / 500 % 2 ? 100.f : NAN; });
  CHECK(failed(r, ScanStatus::CombNoisy));
  r = runScan([](uint32_t) { return 0.f; });
  CHECK(failed(r, ScanStatus::CombFault) && !ms::finite(r.combFiltered));
  r = runScan(steady, false);
  CHECK(failed(r, ScanStatus::AirSensor) && !ms::finite(r.rawTemperature));
  r = runScan(steady, true, 20000);
  CHECK(failed(r, ScanStatus::Cancelled) && r.durationMs == 20000);
  // Movement in the first 5 s is allowed: that is the hand leaving the switch.
  CHECK(runScan([](uint32_t t) { return t < 4000 ? 60.f : 100.f; }).status == ScanStatus::Ok);
  // The 32-bit clock wrapping during a scan changes nothing.
  CHECK(runScan(steady, true, 0, 0xFFFFFF00u).status == ScanStatus::Ok);
}
void scanGas() {
  SpotScan s;
  s.start(10000, reference());
  GasCycle c;
  c.mask = hp354::completeMask;
  c.startMs = 10500; // Its first heater step began before the scan did.
  s.addCycle(c);
  CHECK(s.cycles() == 0);
  c.startMs = 10700;
  s.addCycle(c);
  c.number = 2;
  s.addCycle(c);
  c.mask = 7;
  s.addCycle(c);
  s.addCycle(GasCycle{});
  CHECK(s.cycles() == 3);
  s.cancel(20000);
  ScanRecord r;
  CHECK(s.takeResult(r));
  CHECK(r.mainCycle == 1 && r.gas() == GasStatus::Complete && r.completeCycles() == 2);
  s.start(10000, reference());
  s.addCycle(c);
  s.cancel(20000);
  CHECK(s.takeResult(r) && r.gas() == GasStatus::Incomplete && r.mainCycle < 0);
  CHECK(ScanRecord{}.gas() == GasStatus::None);
}
ScanRecord sample(uint32_t spot) {
  ScanRecord r = runScan([](uint32_t) { return 80.f; });
  r.building = 2;
  r.spot = spot;
  r.bootId = 0xBEEF;
  r.cycleCount = 2;
  for (int i = 0; i < 10; i++)
    r.cycles[0].ohms[i] = 5000 + i;
  r.cycles[0].mask = hp354::completeMask;
  r.cycles[1].ohms[2] = 7;
  r.cycles[1].mask = 4;
  r.mainCycle = 0;
  return r;
}
std::string &file() {
  return *LittleFS.files[ScanLog::path];
}
void savedScans() {
  LittleFS.files.clear();
  ScanLog log;
  CHECK(log.append(sample(1)) == SaveStatus::Failed); // No storage
  log.begin(true);
  CHECK(!log.startList());
  CHECK(log.append(sample(1)) == SaveStatus::Saved);
  CHECK(field(file(), 1, "building") == "2" && field(file(), 1, "spot") == "1");
  CHECK(field(file(), 1, "gas_s9_ohms") == "5009.0" && field(file(), 1, "c1_s9") == "5009.0");
  CHECK(field(file(), 1, "c2_s2") == "7.0" && field(file(), 1, "c2_s3").empty());
  CHECK(field(file(), 1, "scan_status") == "OK" && field(file(), 1, "wall_setup_id") == "2");
  CHECK(field(file(), 1, "comb_filtered") == "80.000" &&
        field(file(), 1, "comb_change") == "-20.000");
  ScanRecord none; // Failed attempt: missing means blank, never 0
  none.building = 2;
  CHECK(log.append(none) == SaveStatus::Saved);
  for (const char *k :
       {"spot", "damp_index", "reference_median", "comb_raw", "comb_change", "raw_temperature_c",
        "raw_humidity_percent", "pressure_pa", "gas_s0_ohms", "gas_main_cycle", "c6_s9"})
    CHECK(field(file(), 2, k).empty());
  CHECK(field(file(), 2, "scan_status") == "FAILED_NO_REFERENCE");
  CHECK(file().find("nan") == std::string::npos);

  // Power lost part-way through a save, at many different points in the row.
  for (long cut : {0L, 1L, 40L, 300L}) {
    std::string before = file();
    File::writeBudget = cut;
    CHECK(log.append(sample(3)) == SaveStatus::Failed);
    File::writeBudget = -1;
    CHECK(file().compare(0, before.size(), before) == 0); // Older rows untouched
    ScanLog next;                                         // Restart
    next.begin(true);
    CHECK(next.append(sample(4)) == SaveStatus::Saved);
    CHECK(file().compare(0, before.size(), before) == 0);
    size_t good = 0, bad = 0, wanted = split(before, '\n').size() - 2;
    char row[160];
    bool intact;
    CHECK(next.startList());
    size_t oldBad = 0;
    for (auto &l : split(before, '\n'))
      oldBad += !l.empty() && l.compare(0, 9, "building,") && !scanRowIntact(l.data(), l.size());
    while (next.nextRow(row, sizeof(row), intact))
      ++(intact ? good : bad);
    CHECK(!next.listing());
    CHECK(good + bad == wanted + 1 + (cut > 0) && bad == oldBad + (cut > 0));
  }
  // Longest possible row still fits.
  ScanRecord big = sample(4294967295u);
  big.building = 9999;
  big.uptimeMs = big.referenceUptimeMs = UINT64_MAX;
  big.durationMs = UINT32_MAX;
  big.cycleCount = ScanRecord::maxCycles;
  for (auto &c : big.cycles)
    for (float &o : c.ohms)
      o = 123456789.f;
  char row[ScanLog::rowBytes];
  size_t n = formatScanCsv(big, row, sizeof(row));
  CHECK(n > 700 && scanRowIntact(row, n));
  row[5] ^= 1;
  CHECK(!scanRowIntact(row, n));
  CHECK(formatScanCsv(big, row, 200) == 0);

  // Full storage: say so, and delete nothing.
  std::string before = file();
  LittleFS.capacity = LittleFS.usedBytes() + 1000;
  CHECK(log.full() && log.append(sample(9)) == SaveStatus::Full && file() == before);
  LittleFS.capacity = 1024 * 1024;
  CHECK(!log.full() && log.append(sample(9)) == SaveStatus::Saved);
}
void counters() {
  Preferences::db.clear();
  SpotCounter c;
  CHECK(c.begin() && c.building() == 1 && c.takeSpot() == 1 && c.takeSpot() == 2);
  SpotCounter restarted;
  CHECK(restarted.begin() && restarted.building() == 1 && restarted.nextSpot() == 3);
  CHECK(restarted.setBuilding(2) && restarted.takeSpot() == 1);
  CHECK(!restarted.setBuilding(0) && !restarted.setBuilding(1000) && restarted.building() == 2);
  SpotCounter again;
  CHECK(again.begin() && again.building() == 2 && again.nextSpot() == 2);
  CHECK(again.setBuilding(1) && again.nextSpot() == 3); // Numbers are not reused on return
  Preferences::failWrite = true;
  CHECK(!again.setBuilding(5) && again.building() == 1 && !again.ok());
  CHECK(again.takeSpot() == 3 && again.takeSpot() == 4 && !again.ok());
  Preferences::failWrite = false;
  CHECK(again.takeSpot() == 5 && again.ok());

  uint32_t seconds = 77;
  CHECK(!readBurnInSeconds(seconds) && seconds == 77 && !Preferences::db.count("ms_burnin"));
  Preferences p;
  p.begin("ms_burnin", false);
  p.putUInt("seconds", 172800);
  auto before = Preferences::db["ms_burnin"];
  CHECK(readBurnInSeconds(seconds) && seconds == 172800);
  CHECK(Preferences::db["ms_burnin"] == before);
}
void partitions() {
  auto fresh = [](bool mounts) {
    LittleFS.files.clear();
    LittleFS.mounted = mounts;
    LittleFS.formats = 0;
    FakePartition::present = true;
    FakePartition::failRead = false;
    FakePartition::bytes.assign(0x160000, 0xFF);
  };
  {
    fresh(false);
    StorageManager s;
    s.begin();
    CHECK(s.fsOk() && LittleFS.formats == 1 && s.partition() == PartitionState::FormattedBlank);
  }
  for (size_t at : {size_t(0), size_t(700000), size_t(0x160000 - 1)}) { // One bit anywhere
    fresh(false);
    FakePartition::bytes[at] = 0xFE;
    StorageManager s;
    s.begin();
    CHECK(!s.fsOk() && s.fault() && !LittleFS.formats && s.partition() == PartitionState::NotBlank);
  }
  {
    fresh(true); // Working storage is never even looked at for formatting.
    StorageManager s;
    s.begin();
    CHECK(s.fsOk() && !LittleFS.formats && s.partition() == PartitionState::Mounted);
  }
  {
    fresh(false);
    FakePartition::failRead = true;
    StorageManager s;
    s.begin();
    CHECK(!s.fsOk() && !LittleFS.formats && s.partition() == PartitionState::Error);
  }
  {
    fresh(false);
    FakePartition::present = false;
    StorageManager s;
    s.begin();
    CHECK(!s.fsOk() && !LittleFS.formats && s.partition() == PartitionState::Missing);
  }
  fresh(true);
}
void sensor() {
  StorageManager store;
  Hp354Manager m;
  GasCycle c;
  auto run = [&](uint32_t ms) {
    int cycles = 0;
    for (uint32_t end = Board::now + ms; Board::now < end; Board::now += 20) {
      m.tick(Board::now);
      while (m.takeCycle(c))
        ++cycles;
    }
    return cycles;
  };
  Wire.present.clear(); // Not connected
  m.begin(store, Board::now);
  CHECK(!m.ready() && !run(30000) && !m.reading().valid && m.variant() == -1);
  CHECK(!ms::finite(m.reading().gasOhms) && !ms::finite(m.reading().rawTemperature));
  Wire.present = {0x76, 0x3C}; // Plugged in: found on the next retry
  CHECK(run(34000) >= 2 && m.ready() && c.complete() && m.variant() == 1);
  CHECK(SyntheticBme::sharedMs == 140 - 41); // Same sum as the capture sketch
  const AirReading &a = m.reading();
  CHECK(a.valid && !a.compensated && !a.bsecOutputs && !a.iaqValid && !ms::finite(a.iaq));
  SyntheticBme::skipStep = 6; // Heater never stable on one step
  run(11000);
  CHECK(run(22000) == 2 && !c.complete() && !ms::finite(c.ohms[6]) && ms::finite(c.ohms[7]));
  SyntheticBme::skipStep = -1;
  Wire.present.clear(); // Pulled out mid-cycle
  run(3000);
  CHECK(!m.ready() && !m.reading().valid);
  Wire.present = {0x76, 0x3C};
  SyntheticBme::variant = 0; // A BME680
  run(20000);
  CHECK(!m.ready() && m.variant() == 0);
  SyntheticBme::variant = 1;
}
void timers() {
  WarmupTimer w;
  for (uint32_t t = 0; t < 100000; t += 1000)
    w.tick(t, false);
  CHECK(!w.started() && !w.done());
  uint32_t t = 100000;
  for (; t < 100000 + cfg::warmupMs; t += 1000)
    w.tick(t, true);
  CHECK(w.started() && !w.done() && w.secondsLeft() == 1);
  w.tick(t, true);
  CHECK(w.done() && w.minutes() == 30);
  w.tick(t + 30000, true); // Short dropout
  CHECK(w.done());
  w.tick(t + 200000, true); // Long outage: warm up again
  CHECK(!w.done() && w.minutes() == 0);
  BuildingGesture g;
  g.begin(true, 0);
  CHECK(g.pending() && !g.tick(true, 2999) && g.tick(true, 3000) && !g.tick(true, 9000));
  g.begin(true, 0);
  CHECK(!g.tick(false, 1000) && !g.tick(true, 5000));
  g.begin(false, 0);
  CHECK(!g.tick(true, 5000));
}
void screens() {
  SpotView v;
  ScreenText t;
  auto all = [&] {
    layoutSpot(v, t);
    std::string s;
    for (auto &l : t.line) {
      CHECK(strlen(l) <= 21);
      s += std::string(l) + "\n";
    }
    std::string low = s;
    for (char &c : low)
      c = char(tolower(c));
    // Never suggest that mould was detected or how likely it is.
    for (const char *bad : {"mould", "mold", "probab", "nan"})
      CHECK(low.find(bad) == std::string::npos);
    return s;
  };
  auto has = [&](const char *x) { return all().find(x) != std::string::npos; };
  CHECK(has("NOT FOUND") && has("NOT TAKEN"));
  v.page = SpotPage::Ready;
  v.building = 999;
  v.nextSpot = 999;
  v.warmupStarted = true;
  v.warmupLeftS = 1799;
  v.test.scanStorage = true;
  CHECK(has("Warm-up 29:59 left") && has("TAKE DRY REFERENCE") && has("Burn-in: no record"));
  v.burnInKnown = true;
  v.burnInSeconds = 90000;
  v.test.referenceTaken = true;
  CHECK(has("Burn-in 25.0 h") && has("READY TO SCAN"));
  v.page = SpotPage::Result;
  v.result = sample(12);
  v.save = SaveStatus::Saved;
  CHECK(has("B2 S12 SAVED") && has("Damp reading 63/100") && has("Gas scan COMPLETE"));
  CHECK(has("NOT WARMED UP"));
  v.save = SaveStatus::Failed;
  CHECK(has("SAVE FAILED"));
  v.save = SaveStatus::Full;
  v.result.building = v.result.spot = 999;
  CHECK(has("STORAGE FULL"));
  for (int s = 0; s <= int(ScanStatus::Cancelled); s++) {
    v.result = ScanRecord{};
    v.result.status = ScanStatus(s);
    CHECK(has(s ? "no score" : "Damp reading"));
  }
  for (int p = 0; p <= int(SpotPage::Notice); p++) {
    v.page = SpotPage(p);
    all();
  }
  for (int p = 0; p <= int(PartitionState::Error); p++) {
    v.page = SpotPage::SelfTest;
    v.test.partition = PartitionState(p);
    all();
  }
}
} // namespace
// Made-up scans written by the real CSV code. The desktop app and gas viewer are tested with this
// file, and the viewer shows it as its demo. Buildings 901-903 do not exist.
void writeSyntheticScans() {
  struct Spot {
    int building, spot;
    float comb, humidity, gas;
    ScanStatus want;
  };
  const Spot spots[] = {{901, 1, 100, 52, 1.00f, ScanStatus::Ok},
                        {901, 2, 97, 53, 0.97f, ScanStatus::Ok},
                        {901, 3, 88, 55, 0.93f, ScanStatus::Ok},
                        {901, 4, 90, 55, 0.95f, ScanStatus::CombMoved},
                        {902, 0, 0, 61, 0.80f, ScanStatus::NoReference},
                        {902, 1, 99, 62, 0.78f, ScanStatus::Ok},
                        {902, 2, 84, 66, 0.66f, ScanStatus::Ok},
                        {902, 3, 74, 71, 0.52f, ScanStatus::Ok},
                        {903, 1, 98, 57, 0.90f, ScanStatus::Ok},
                        {903, 2, 80, 64, 0.70f, ScanStatus::Ok}};
  const float shape[] = {9e3f, 210e3f, 520e3f, 900e3f, 95e3f, 61e3f, 48e3f, 14e3f, 10e3f, 8.5e3f};
  char row[ScanLog::rowBytes];
  std::ofstream out("firmware_scans.csv", std::ios::binary);
  out << scanCsvHeader(row, sizeof(row)) << "\n";
  uint32_t n = 0;
  for (const Spot &s : spots) {
    ScanRecord r;
    if (s.want != ScanStatus::NoReference) {
      bool moves = s.want == ScanStatus::CombMoved;
      r = runScan([&](uint32_t t) { return moves && t > 30000 ? 70.f : s.comb; });
      r.hasReference = true;
      r.reference = reference();
      r.referenceId = 0x5EED0000u + s.building;
      r.referenceUptimeMs = 1900000;
    }
    CHECK(r.status == s.want);
    r.building = s.building;
    r.spot = s.spot;
    r.bootId = 0xDE300000u + s.building;
    r.settingsId = settingsId();
    r.uptimeMs = 2000000 + 90000ull * ++n;
    r.warmupMinutes = s.building == 901 && s.spot == 1 ? 12.5f : 30;
    r.warmedUp = r.warmupMinutes >= 30;
    if (s.spot) {
      r.rawTemperature = 24 + s.building % 3;
      r.rawHumidity = s.humidity;
      r.pressure = 100900;
      r.cycleCount = 5;
      r.mainCycle = -1;
      for (int c = 0; c < 5; c++) {
        // Spot 903/2 misses step 6 every time, so it has no complete cycle.
        bool gap = s.building == 903 && s.spot == 2;
        for (int i = 0; i < 10; i++)
          if (!(gap && i == 6) && !(c == 4 && i > 5)) {
            r.cycles[c].ohms[i] = shape[i] * s.gas * (1 + 0.01f * (c - 2));
            r.cycles[c].mask |= 1u << i;
          }
        if (r.cycles[c].complete())
          r.mainCycle = c;
      }
    }
    size_t used = formatScanCsv(r, row, sizeof(row));
    CHECK(used && scanRowIntact(row, used));
    out << row << "\n";
  }
}
int main() {
  writeSyntheticScans();
  heaterProfile();
  heaterCycles();
  spotScans();
  scanGas();
  savedScans();
  counters();
  partitions();
  sensor();
  timers();
  screens();
  printf(
      "PASS: %d spot-scan assertions (HP-354 cycles, scans, saving, partitions, sensor, screens; "
      "synthetic data)\n",
      checks);
}
