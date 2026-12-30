"""Spot-scan view: import, compare, annotate and export saved device scans."""

from .ui_common import *
from . import scans as sc
from .plots import scans_figure, SCAN_LIMIT


class Scans:
    COLUMNS = (
        ("spot", "Scan", 110),
        ("result", "Result", 190),
        ("damp", "Damp reading", 170),
        ("humidity", "Humidity", 80),
        ("temperature", "Temp.", 75),
        ("gas", "Gas scan", 95),
        ("warm", "Warmed up", 85),
        ("date", "Date", 95),
        ("wall", "Wall", 140),
        ("notes", "Notes", 220),
    )

    def _scans(self):
        frame = self.views["Scans"]
        self.scan_rows = []
        self.scan_open = None
        bar = ttk.Frame(frame)
        bar.pack(fill="x")
        self.button(bar, "Import scan file", self.import_scan_file, "Primary.TButton")
        self.button(bar, "Download from device", self.download_scans)
        self.button(bar, "Export table", self.export_scan_table)
        self.button(bar, "Export chart", self.export_scan_chart)
        self.scan_building = tk.StringVar(value="All buildings")
        self.scan_filter = tk.StringVar(value="All results")
        self.scan_filter_box = ttk.Combobox(
            bar,
            textvariable=self.scan_filter,
            state="readonly",
            width=13,
            values=["All results", "Scored", "Failed"],
        )
        self.scan_building_box = ttk.Combobox(
            bar, textvariable=self.scan_building, state="readonly", width=16
        )
        for box in (self.scan_filter_box, self.scan_building_box):
            box.pack(side="right", padx=4)
            box.bind("<<ComboboxSelected>>", lambda e: self.show_scans())
        tiles = ttk.Frame(frame)
        tiles.pack(fill="x", pady=(8, 4))
        self.scan_tiles = {}
        for key in ("Scans", "Scored", "Failed", "Buildings"):
            card = tk.Frame(tiles, bg=CARD, highlightthickness=1, highlightbackground=LINE)
            card.pack(side="left", fill="x", expand=True, padx=4)
            var = tk.StringVar(value="0")
            self.scan_tiles[key] = var
            tk.Label(card, text=key, bg=CARD, fg=MUTED, font=(FONT, 9)).pack(
                anchor="w", padx=14, pady=(8, 0)
            )
            tk.Label(
                card, textvariable=var, bg=CARD, fg=INK, font=(FONT + " Semibold", 18)
            ).pack(anchor="w", padx=14, pady=(0, 8))
        split = ttk.Panedwindow(frame, orient="vertical")
        split.pack(fill="both", expand=True, pady=6)
        top = ttk.Frame(split)
        self.scan_tree = ttk.Treeview(
            top,
            columns=[c[0] for c in self.COLUMNS],
            show="headings",
            selectmode="extended",
            height=8,
        )
        for key, label, width in self.COLUMNS:
            self.scan_tree.heading(key, text=label, anchor="w")
            self.scan_tree.column(key, width=width, minwidth=60, stretch=key == "notes")
        self.scan_tree.tag_configure("failed", foreground="#8a2f2f")
        scroll = ttk.Scrollbar(top, orient="vertical", command=self.scan_tree.yview)
        self.scan_tree.configure(yscrollcommand=scroll.set)
        scroll.pack(side="right", fill="y")
        self.scan_tree.pack(fill="both", expand=True)
        self.scan_tree.bind("<<TreeviewSelect>>", lambda e: self.scan_selected())
        bottom = ttk.Frame(split)
        split.add(top, weight=2)
        split.add(bottom, weight=3)
        side = ttk.Frame(bottom, padding=(10, 0, 0, 0))
        side.pack(side="right", fill="y")
        self.scan_heading = tk.StringVar(value="Select a scan")
        head = ttk.Frame(side)
        head.pack(fill="x")
        ttk.Label(head, textvariable=self.scan_heading, style="Head.TLabel").pack(side="left")
        ttk.Button(head, text="Save notes", command=self.save_scan_note).pack(side="right")
        self.scan_detail = tk.StringVar(
            value="Import /ms_scans.csv or download it from the device."
        )
        ttk.Label(
            side, textvariable=self.scan_detail, wraplength=300, justify="left"
        ).pack(anchor="w", pady=(4, 8))
        form = ttk.Frame(side)
        form.pack(fill="x")
        self.scan_note = {}
        for i, (key, label) in enumerate(
            zip(sc.NOTE_FIELDS, ("Date", "Wall", "Photo name", "Notes"))
        ):
            ttk.Label(form, text=label).grid(row=i, column=0, sticky="w", pady=3)
            var = tk.StringVar()
            self.scan_note[key] = var
            entry = ttk.Entry(form, textvariable=var, width=27)
            entry.grid(row=i, column=1, padx=(8, 0), pady=3)
            entry.bind("<Return>", lambda e: self.save_scan_note())
        self.scan_fig = Figure(figsize=(9, 4), dpi=100, layout="constrained")
        self.scan_canvas = FigureCanvasTkAgg(self.scan_fig, master=bottom)
        self.scan_canvas.get_tk_widget().pack(side="left", fill="both", expand=True)
        self.reload_scans()

    def reload_scans(self):
        self.scan_rows = sc.load_scans(self.db)
        numbers = sorted({int(r["building"]) for r in self.scan_rows})
        self.scan_building_box["values"] = ["All buildings"] + [
            f"Building {n}" for n in numbers
        ]
        self.show_scans()

    def visible_scans(self):
        building = self.scan_building.get().removeprefix("Building ")
        want = self.scan_filter.get()
        return [
            r
            for r in self.scan_rows
            if building in ("All buildings", r["building"])
            and (want == "All results" or (want == "Scored") == (r["scan_status"] == "OK"))
        ]

    def show_scans(self):
        rows = self.visible_scans()
        scored = sum(r["scan_status"] == "OK" for r in rows)
        for key, value in (
            ("Scans", len(rows)),
            ("Scored", scored),
            ("Failed", len(rows) - scored),
            ("Buildings", len({r["building"] for r in rows})),
        ):
            self.scan_tiles[key].set(str(value))
        keep = set(self.scan_tree.selection())
        self.scan_tree.delete(*self.scan_tree.get_children())
        for r in rows:
            index = sc.number(r, "damp_index")
            level = sc.LEVELS.get(r["damp_level"], r["damp_level"])
            self.scan_tree.insert(
                "",
                "end",
                iid=r["_id"],
                tags=() if r["scan_status"] == "OK" else ("failed",),
                values=(
                    sc.title(r),
                    sc.REASONS.get(r["scan_status"], r["scan_status"]),
                    level if index is None else f"{index:.0f}/100 · {level}",
                    self.unit(r, "raw_humidity_percent", "%"),
                    self.unit(r, "raw_temperature_c", " °C"),
                    r["gas_status"].capitalize(),
                    r["warmed_up"].capitalize(),
                    r["_visit_date"],
                    r["_wall"],
                    r["_notes"],
                ),
            )
        chosen = [r["_id"] for r in rows if r["_id"] in keep] or [r["_id"] for r in rows[:1]]
        self.scan_tree.selection_set(chosen)
        self.scan_selected()

    @staticmethod
    def unit(row, key, unit, digits=1):
        value = sc.number(row, key)
        return "—" if value is None else f"{value:.{digits}f}{unit}"

    def scan_selected(self):
        ids = self.scan_tree.selection()
        chosen = [r for r in self.scan_rows if r["_id"] in ids]
        if len(chosen) > SCAN_LIMIT:
            self.status.set(f"The chart shows the first {SCAN_LIMIT} selected scans.")
        scans_figure(chosen[:SCAN_LIMIT], self.scan_fig)
        self.scan_canvas.draw_idle()
        current = chosen[0] if chosen else None
        ident = current["_id"] if current else None
        if ident == self.scan_open:
            return  # Keep what is being typed
        self.scan_open = ident
        for key, var in self.scan_note.items():
            var.set(current["_" + key] if current else "")
        if not current:
            self.scan_heading.set("Select a scan")
            self.scan_detail.set("Import /ms_scans.csv or download it from the device.")
            return
        self.scan_heading.set(sc.title(current))
        cycle, _ = sc.main_cycle(current)
        self.scan_detail.set(
            f"{sc.REASONS.get(current['scan_status'], current['scan_status'])}\n"
            f"Comb {self.unit(current, 'comb_filtered', '')} · dry reference "
            f"{self.unit(current, 'reference_median', '')}\n"
            f"Gas cycle shown: {cycle or '—'} of {current['gas_cycles']}, "
            f"{current['gas_status'].lower()}\n"
            f"Sensor warm-up {self.unit(current, 'warmup_minutes', ' min')}\n"
            f"Firmware {current['firmware_version']} · settings {current['settings_id']}\n"
            f"From {current['_source']}"
        )

    def save_scan_note(self):
        if not self.scan_open:
            return
        sc.save_note(
            self.db, self.scan_open, {k: v.get().strip() for k, v in self.scan_note.items()}
        )
        self.reload_scans()
        self.status.set("Notes saved. The original scan row was not changed.")

    def import_scan_file(self, path=None):
        path = path or filedialog.askopenfilename(
            parent=self, filetypes=[("Scan files", "*.csv *.txt"), ("All files", "*.*")]
        )
        if path:
            self.work("Scan import", lambda: sc.import_scans(self.db, path), self.scans_imported)

    def scans_imported(self, result):
        self.reload_scans()
        message = f"{result['added']} new scan(s) added"
        if result["known"]:
            message += f", {result['known']} already here"
        if result["damaged"]:
            message += f", {result['damaged']} damaged row(s) left out (the file is unchanged)"
        self.status.set(message + ".")

    def download_scans(self):
        if self.acq.recording:
            messagebox.showinfo("Scans", "Pause acquisition before downloading scans.")
            return
        if self.send("DUMP_SCANS"):
            self.status.set("Downloading saved scans. The device keeps its own copy.")

    def scan_download_done(self, path):
        """True when a finished device download was the scan file."""
        if not path or not Path(path).is_file() or not sc.is_scan_file(path):
            return False
        self.tabs.select(self.views["Scans"])
        self.import_scan_file(path)
        return True

    def export_scan_table(self):
        rows = self.visible_scans()
        if not rows:
            return
        path = filedialog.asksaveasfilename(parent=self, defaultextension=".csv")
        if path:
            self.work(
                "Scan export",
                lambda: sc.export_scans(rows, path),
                lambda p: self.status.set("Exported " + str(p)),
            )

    def export_scan_chart(self):
        path = filedialog.asksaveasfilename(
            parent=self,
            defaultextension=".png",
            filetypes=[("PNG", "*.png"), ("SVG", "*.svg")],
        )
        if path:
            ids = self.scan_tree.selection()[:SCAN_LIMIT]
            save_figure(self.scan_fig, path, {"scan_ids": list(ids)})
            self.status.set("Chart exported: " + path)
