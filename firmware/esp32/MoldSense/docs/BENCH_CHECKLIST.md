# Bench checklist: firmware 1.1.0-rc1

Do the steps in order. Stop at the first failure and write down what the screen and serial monitor say. Nothing here has been run on hardware yet.

**Before uploading.** Start on **USB power with the battery out**. In the Arduino IDE choose *ESP32 Dev Module*, *Partition Scheme: Default 4MB with spiffs* and **Erase All Flash: Disabled**; erasing destroys the burn-in total. Note the burn-in hours, and copy off any captures on the board.

| # | Do this | Pass if |
|---|---|---|
| 1 | Both switches OFF. Upload, open the serial monitor at 115200 (line ending: Newline) | Start-up text shows `v1.1.0-rc1` and a `Partition:` line |
| 2 | Read the `Partition:` line | New board: `BLANK - FORMATTED`. Used board: `MOUNTED`. If `NOT BLANK - LEFT ALONE`, **stop** and find out what is stored there |
| 3 | Type `SELF_TEST` | Sensor found, BME688=1, reg 0xF0=1, screen, storage and comb all good |
| 4 | Look at the screen | Text is readable, burn-in hours match your note, warm-up counts down from 30:00 |
| 5 | Watch the comb value on the self-test page. Touch the comb, then let go | Value falls, then returns. It stays well above 2 |
| 6 | Slide GPIO26 ON with no reference | `TAKE DRY REFERENCE`, `no score`, `SAVED`. Slide OFF |
| 7 | Hold the comb on a dry sample. Slide GPIO25 ON and **leave it ON** about 65 s | `DRY REFERENCE SAVED`. Slide OFF |
| 8 | Same place: slide GPIO26 ON, keep still for 60 s | `B1 S1 SAVED`, near dry ref, `Gas scan COMPLETE`, `NOT WARMED UP` |
| 9 | Slide OFF, move to a wetted sample, scan again | `B1 S2 SAVED` with a higher damp reading than step 8 |
| 10 | Scan again and lift the comb after 30 s | `SCAN FAILED`, `Comb moved` |
| 11 | Type `LIST_SCANS`, then `EXPORT_SCANS` | Every row says `OK`. The CSV has ten `gas_s` values for each complete scan |
| 12 | Unplug during a scan, then plug in again. Repeat 3 times, once just as the scan ends | Older rows are still there. Spot numbers never repeat. The device asks for a new dry reference |
| 13 | With power off, turn both switches ON. Power on and hold for 3 s | `BUILDING 2`. Turn both OFF. Type `SET_BUILDING 1` to go back |
| 14 | Unplug USB. Disconnect the BME688 only, then power on. Repeat with only the screen disconnected | It keeps running and reports the missing part. Reconnect with the **power off** |
| 15 | Leave it on for 30 minutes and scan | `Warmed up`; the new row says `warmed_up` = `YES` |
| 16 | Compare the ten gas values with a capture from the one-shot sketch in the same air | Same general size and same shape across the steps |
| 17 | **USB out**, battery in. Take a reference and two scans, switch off, switch on | Same results as on USB; the scans survive. Later, check with `LIST_SCANS` |
| 18 | On battery, run for as long as a site visit | No restarts (`boot_id` stays the same in the CSV) |

**Then set the damp limits.** Scan several dry and several wetted samples, write down all the results, choose `dampRaised` and `dampHigh` in `Config.h`, rebuild, and leave them alone. `settings_id` changes when a setting changes, so rows made with different limits can be told apart. The movement and noise limits are also provisional: if still scans fail, or moved scans pass, adjust them **before** the visits.
