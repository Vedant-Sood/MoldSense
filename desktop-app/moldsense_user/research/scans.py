"""Saved spot scans from the device (/ms_scans.csv). Rows are kept exactly as received."""

import csv, hashlib, io, math, zlib
from pathlib import Path

from ..csv_safety import spreadsheet_safe
from .database import utc

STEPS = 10
MAX_CYCLES = 6
REQUIRED = (
    "building spot boot_id uptime_ms scan_status damp_index damp_level gas_status "
    "warmed_up settings_id reference_median comb_filtered raw_temperature_c "
    "raw_humidity_percent gas_main_cycle c1_s0 row_crc32"
).split()
NOTE_FIELDS = ("visit_date", "wall", "photo", "notes")
REASONS = {
    "OK": "Scored",
    "FAILED_NO_REFERENCE": "Failed: no dry reference",
    "FAILED_COMB_MOVED": "Failed: comb moved",
    "FAILED_COMB_NOISY": "Failed: comb reading unsteady",
    "FAILED_COMB_FAULT": "Failed: comb fault",
    "FAILED_AIR_SENSOR": "Failed: air sensor",
    "FAILED_CANCELLED": "Failed: stopped early",
}
LEVELS = {
    "NEAR_REFERENCE": "Near dry reference",
    "RAISED": "Raised",
    "HIGH": "High",
    "NOT_SCORED": "No score",
}


def number(row, key):
    """A measurement, or None when the cell is blank. Never a stand-in zero."""
    try:
        value = float(row.get(key) or "nan")
    except ValueError:
        return None
    return value if math.isfinite(value) else None


def parse_scans(text):
    """Return (rows, damaged_count) from a scan CSV or a pasted EXPORT_SCANS listing."""
    header = None
    rows = []
    damaged = 0
    for line in text.splitlines():
        line = line.strip("\ufeff\r ")
        if line.startswith("building,spot,"):
            header = line.split(",")
            missing = [key for key in REQUIRED if key not in header]
            if missing or header[-1] != "row_crc32":
                raise ValueError("Unsupported scan file; missing " + ", ".join(missing))
            continue
        if header is None or line.count(",") < 5 or not line[:1].isdigit():
            continue  # Serial-monitor text around the table
        body, _, crc = line.rpartition(",")
        cells = line.split(",")
        checksum = f"{zlib.crc32((body + ',').encode()):08X}"
        if len(cells) != len(header) or crc != checksum:
            damaged += 1  # For example a row cut short by power loss
            continue
        row = dict(zip(header, cells))
        row["_raw"] = line
        row["_header"] = ",".join(header)
        rows.append(row)
    if header is None:
        raise ValueError("This is not a MoldSense scan file (no 'building,spot,…' heading).")
    return rows, damaged


def is_scan_file(path):
    with open(path, "rb") as handle:
        return handle.read(14) == b"building,spot,"


def cycles(row):
    """Every heater cycle as ten values; None where a step was not measured."""
    count = int(number(row, "gas_cycles") or 0)
    return [
        [number(row, f"c{c}_s{s}") for s in range(STEPS)]
        for c in range(1, min(count, MAX_CYCLES) + 1)
    ]


def main_cycle(row):
    """(cycle number, ten values): the last complete cycle, else the fullest one."""
    found = cycles(row)
    marked = int(number(row, "gas_main_cycle") or 0)
    if 1 <= marked <= len(found):
        return marked, found[marked - 1]
    if not found:
        return None, [None] * STEPS
    best = max(range(len(found)), key=lambda i: sum(v is not None for v in found[i]))
    return best + 1, found[best]


def title(row):
    return f"B{row['building']} " + ("S" + row["spot"] if row["spot"] else "no spot")


def ensure_tables(db):
    with db.transaction() as conn:
        conn.execute(
            "CREATE TABLE IF NOT EXISTS device_scans(id TEXT PRIMARY KEY,position INTEGER,"
            "imported_at TEXT,source_file TEXT,header TEXT NOT NULL,raw TEXT NOT NULL)"
        )
        conn.execute(
            "CREATE TABLE IF NOT EXISTS scan_notes(scan_id TEXT PRIMARY KEY REFERENCES "
            "device_scans(id),visit_date TEXT,wall TEXT,photo TEXT,notes TEXT,updated_at TEXT)"
        )


def import_scans(db, path):
    """Add new rows only. Importing a later export of the same device is safe."""
    path = Path(path)
    rows, damaged = parse_scans(path.read_text(encoding="utf-8-sig", errors="replace"))
    ensure_tables(db)
    added = 0
    with db.transaction() as conn:
        position = conn.execute(
            "SELECT COALESCE(MAX(position),0) FROM device_scans"
        ).fetchone()[0]
        for row in rows:
            position += 1
            added += conn.execute(
                "INSERT OR IGNORE INTO device_scans VALUES(?,?,?,?,?,?)",
                (
                    hashlib.sha256(row["_raw"].encode()).hexdigest(),
                    position,
                    utc(),
                    path.name,
                    row["_header"],
                    row["_raw"],
                ),
            ).rowcount
    return {"added": added, "known": len(rows) - added, "damaged": damaged}


def load_scans(db):
    ensure_tables(db)
    result = []
    for saved in db.rows(
        "SELECT s.*,n.visit_date,n.wall,n.photo,n.notes FROM device_scans s "
        "LEFT JOIN scan_notes n ON n.scan_id=s.id ORDER BY s.position"
    ):
        row = dict(zip(saved["header"].split(","), saved["raw"].split(",")))
        row["_id"] = saved["id"]
        row["_source"] = saved["source_file"]
        row.update({"_" + key: saved[key] or "" for key in NOTE_FIELDS})
        result.append(row)
    return result


def save_note(db, scan_id, note):
    """Notes live in their own table; the saved scan row is never edited."""
    ensure_tables(db)
    with db.transaction() as conn:
        conn.execute(
            "INSERT OR REPLACE INTO scan_notes VALUES(?,?,?,?,?,?)",
            (scan_id, *(note.get(key, "") for key in NOTE_FIELDS), utc()),
        )


def export_scans(rows, path):
    """Original columns plus the researcher's notes, in a new file."""
    columns = [key for key in rows[0] if not key.startswith("_")]
    out = io.StringIO()
    writer = csv.writer(out, lineterminator="\n")
    writer.writerow([*NOTE_FIELDS, *columns])
    for row in rows:
        writer.writerow(
            [spreadsheet_safe(row["_" + key]) for key in NOTE_FIELDS]
            + [row.get(key, "") for key in columns]
        )
    Path(path).write_text(out.getvalue(), encoding="utf-8-sig")
    return path
