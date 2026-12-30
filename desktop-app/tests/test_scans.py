"""Saved spot scans. The fixture is made-up data written by the firmware's own CSV code."""

import csv, sys, tempfile, unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from moldsense_user.research import scans as sc
from moldsense_user.research.database import Database
from moldsense_user.research.plots import scans_figure

FIXTURE = Path(__file__).parent / "fixtures/firmware_scans.csv"


class ScanTests(unittest.TestCase):
    def setUp(self):
        self.text = FIXTURE.read_text(encoding="utf-8")
        self.rows, self.damaged = sc.parse_scans(self.text)

    def test_firmware_rows_parse_and_blanks_stay_missing(self):
        self.assertEqual((len(self.rows), self.damaged), (10, 0))
        moved = next(r for r in self.rows if r["scan_status"] == "FAILED_COMB_MOVED")
        self.assertIsNone(sc.number(moved, "damp_index"))
        none = next(r for r in self.rows if r["scan_status"] == "FAILED_NO_REFERENCE")
        self.assertIsNone(sc.number(none, "reference_median"))
        self.assertEqual(sc.main_cycle(none), (None, [None] * 10))
        self.assertEqual(sc.title(none), "B902 no spot")

    def test_cycles_are_never_filled_in(self):
        complete, gap = self.rows[0], self.rows[-1]
        number, values = sc.main_cycle(complete)
        self.assertEqual((number, len(sc.cycles(complete))), (4, 5))
        self.assertNotIn(None, values)
        self.assertEqual(sc.cycles(complete)[4][6:], [None] * 4)
        _, values = sc.main_cycle(gap)
        self.assertEqual([i for i, v in enumerate(values) if v is None], [6])

    def test_damaged_rows_and_serial_text(self):
        lines = self.text.splitlines()
        cut = lines[1][:300]
        changed = lines[2].replace("901,2,", "901,7,", 1)
        pasted = ["MOLDSENSE v1", "EXPORT /ms_scans.csv", lines[0], cut, changed, lines[3]]
        rows, damaged = sc.parse_scans("\r\n".join(pasted + ["DUMP END"]))
        self.assertEqual((len(rows), damaged), (1, 2))
        for bad in ("", "uptime_ms,temperature\n1,2\n", "building,spot,row_crc32\n"):
            with self.assertRaises(ValueError):
                sc.parse_scans(bad)

    def test_import_twice_notes_and_export(self):
        with tempfile.TemporaryDirectory() as root:
            db = Database(root)
            try:
                first = sc.import_scans(db, FIXTURE)
                again = sc.import_scans(db, FIXTURE)
                self.assertEqual((first["added"], again["added"], again["known"]), (10, 0, 10))
                rows = sc.load_scans(db)
                sc.save_note(db, rows[2]["_id"], {"wall": "=1+1", "photo": "a.jpg"})
                sc.import_scans(db, FIXTURE)
                rows = sc.load_scans(db)
                self.assertEqual(rows[2]["_photo"], "a.jpg")
                stored = db.rows("SELECT raw FROM device_scans ORDER BY position")
                self.assertEqual([r["raw"] for r in stored], self.text.splitlines()[1:])
                out = Path(root) / "out.csv"
                sc.export_scans(rows, out)
                with out.open(encoding="utf-8-sig", newline="") as handle:
                    saved = list(csv.DictReader(handle))
                self.assertEqual((saved[2]["wall"], saved[3]["damp_index"]), ("'=1+1", ""))
            finally:
                db.close()

    def test_chart_gap_and_failed_scan(self):
        figure = scans_figure([self.rows[-1], self.rows[3]])
        figure.canvas.draw()
        gas, damp = figure.axes
        self.assertNotEqual(gas.lines[0].get_ydata()[6], gas.lines[0].get_ydata()[6])
        self.assertEqual(len(damp.patches), 1)  # No bar at all for the failed scan
        self.assertIn("no score", damp.texts[1].get_text())
        scans_figure([]).canvas.draw()


if __name__ == "__main__":
    unittest.main()
