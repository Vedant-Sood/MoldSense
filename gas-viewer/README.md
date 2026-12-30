# MoldSense gas viewer

One page that opens saved scans in a browser. Double-click `index.html`; there is nothing to install and it works offline. The page is blocked from using the network, and it only reads your files.

1. **Open files** (or drop them on the page): `ms_scans.csv` from the device, or `.bmerawdata` captures. **Paste text** accepts an `EXPORT_SCANS` listing copied from the serial monitor.
2. **Compare gas:** tick up to six scans. Show them on one chart or side by side, as resistance or compared with one scan.
3. **Damp by building:** every spot with its damp reading, humidity and temperature. Failed scans show the reason and have no score.
4. **Scan and notes:** add the date, wall, photo name and notes. The device has no clock, so the date is yours to fill in.
5. **Save picture** gives a large PNG for a display board. **Export table** makes a new CSV of the scans on the list, with your notes added.

Notes are kept in the browser on that computer. Use **Save notes** to make a backup file and **Load notes** to bring it back. Notes in this page and in the desktop app are separate.

Each main line is one real heater cycle: the one the firmware marked, or the last complete one in a capture. Cycles are never averaged and missing steps are left as gaps. Rows damaged by power loss are counted and left out. The damp reading is provisional and unvalidated. Nothing here shows whether mould is present.

The built-in example is made-up data for buildings 901–903 and is marked SYNTHETIC on every chart.

Tests need Node.js 18 or later: `node --test gas-viewer/test_viewer.mjs`
