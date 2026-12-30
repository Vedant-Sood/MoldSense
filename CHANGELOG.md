# Changelog

## Unreleased

Firmware 1.1.0-rc1 (compiled and tested on a computer only; not yet run on a board):

- Default gas mode is now the raw HP-354 ten-step scan and builds from a fresh clone. BSEC is an optional build.
- New default spot-scan mode with separate damp, humidity, temperature and gas-scan results; the 24-hour engine moves to `SET_MODE MONITOR`.
- Every scan attempt is saved and read back at once. Building and spot numbers survive a restart. Completely blank storage is formatted; anything else is left alone.
- Scans need a dry reference taken since power-on in the current building. `wallSetupId` is 2, so older references no longer load.
- Add warm-up countdown, burn-in hours, self-test screen, and scan list/export and building commands.
- The monitoring screen shows "SCREENING" out of 100 instead of "MOLD INDEX" with a % sign.
- Protocol 1 gains `scan_result` and new status fields. In the HP-354 build, compensated temperature/humidity and IAQ fields are null.

Gas viewer (new, `gas-viewer/index.html`): compares saved scans and `.bmerawdata` captures offline, adds notes and exports charts.

Desktop:

- New Scans page: imports `/ms_scans.csv` from a file or the device, compares gas steps and damp readings, keeps notes separately from the original rows and exports both.
- New layout with a sidebar. Recording controls appear only on the pages that use them.
- The screening index is shown out of 100 instead of with a % sign. Raw humidity and temperature are shown, and labelled, when the firmware sends no corrected values.
- Legacy imports keep their original time shape: rows are ordered by device UTC, uptime or row index instead of all sharing the import time, so plots and time ranges work.
- A failed legacy import is removed so it can be retried cleanly.
- A corrupted device-log chunk now fails only the download, not the live serial connection.
- Reject non-numeric `sample_interval_ms` and fall back to 1 s when it is missing.
- Jump-to-time honours a typed UTC offset.
- The earlier dashboard no longer writes duplicate archive copies of identical downloads.

## Repository import — 2026-10-26

- Import the research app and integrated ESP32 firmware into separate areas, retaining earlier firmware and standalone tools.
- Add setup, architecture, provenance, contribution guidelines, source packaging and CI checks.
- Separate restricted Bosch SDK files from redistributable source and add a hash-checked local installer.
- Update relative paths and release tooling; retain existing release-candidate versions and protocol.
- Harden telemetry parsing against oversized numeric values and boolean protocol versions.
- Keep historical sensor captures local, use synthetic reference tests, and make the legacy comparison optional.
- Make the Windows shortcut launcher portable without personal filesystem paths.

See `docs/VERIFICATION.md` for checks on this import. Original release notes remain under `docs/history/`.
