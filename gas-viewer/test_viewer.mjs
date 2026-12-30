// Run with: node --test gas-viewer/test_viewer.mjs     All data here is made up.
import assert from "node:assert/strict";
import {readFileSync} from "node:fs";
import test from "node:test";

const here = new URL(".", import.meta.url);
const html = readFileSync(new URL("index.html", here), "utf8").replace(/\r\n/g, "\n");
const csv = readFileSync(new URL("../desktop-app/tests/fixtures/firmware_scans.csv", here), "utf8").replace(/\r\n/g, "\n");
const core = html.match(/<script id="core">([\s\S]*?)<\/script>/)[1];
const v = new Function(core + ";return {crc32,num,parseFile,values,result,csvCell,tableCsv,readNotes,ohmText}")();

test("the built-in example is the firmware's own synthetic file", () => {
  assert.equal(html.match(/id="demo">([\s\S]*?)<\/script>/)[1], csv);
});
test("firmware rows: blanks stay missing and failures have no score", () => {
  const {scans, damaged} = v.parseFile("a.csv", csv);
  assert.deepEqual([scans.length, damaged], [10, 0]);
  const moved = scans.find(s => s.raw.scan_status === "FAILED_COMB_MOVED");
  assert.equal(moved.damp, null);
  assert.equal(v.result(moved), "Failed: comb moved");
  const none = scans.find(s => s.raw.scan_status === "FAILED_NO_REFERENCE");
  assert.deepEqual(v.values(none), Array(10).fill(null));
  assert.equal(none.humidity, null);
  assert.equal(scans[0].cycles[scans[0].shown].number, 4); // Cycle marked by the firmware
  assert.equal(v.values(scans[9])[6], null); // Missing step stays a gap
});
test("damaged rows are left out, serial text is ignored", () => {
  const l = csv.split("\n");
  const pasted = ["MOLDSENSE v1", l[0], l[1].slice(0, 300), l[2].replace("901,2,", "901,7,"), l[3], "DUMP END"].join("\r\n");
  const r = v.parseFile("p", pasted);
  assert.deepEqual([r.scans.length, r.damaged], [1, 2]);
  assert.throws(() => v.parseFile("x", "hello"));
  assert.throws(() => v.parseFile("x", '{"a":1}'));
});
const columns = ["sensor_index", "temperature", "relative_humidity", "resistance_gassensor", "heater_profile_step_index", "scanning_cycle_index", "error_code"];
const capture = rows => JSON.stringify({configBody: {heaterProfiles: [{id: "h", temperatureTimeVectors: [[320, 5]]}]},
  rawDataBody: {dataColumns: columns.map(key => ({key})), dataBlock: rows}});
test("captures: cycles and sensors stay separate, errors stay missing", () => {
  const rows = [];
  for (const sensor of [0, 1]) for (const cycle of [1, 2]) for (let s = 0; s < 10; s++)
    if (!(cycle === 2 && s > 7)) rows.push([sensor, 25, 50, 1000 * cycle + s, s, cycle, sensor === 1 && s === 3 ? 2 : 0]);
  const {scans} = v.parseFile("cap.bmerawdata", capture(rows));
  assert.equal(scans.length, 2);
  assert.equal(scans[0].cycles.length, 2);
  assert.equal(scans[0].shown, 0); // Last complete cycle, not the newer partial one
  assert.deepEqual([scans[0].gas, scans[1].gas], ["COMPLETE", "INCOMPLETE"]);
  assert.equal(v.values(scans[1])[3], null);
  assert.equal(scans[0].temps[0], 320);
});
test("numbers, notes and table export", () => {
  assert.equal(v.num(""), null);
  assert.equal(v.num("0"), 0);
  assert.equal(v.ohmText(null), "missing");
  assert.equal(v.csvCell("=1+1"), "'=1+1");
  assert.equal(v.csvCell("-3.5"), "-3.5");
  const {scans} = v.parseFile("a.csv", csv);
  const lines = v.tableCsv(scans, {[scans[0].id]: {wall: 'north, "left"'}}).split("\n");
  assert.ok(lines[1].startsWith(',"north, ""left""",,,901,1,'));
  assert.equal(lines[2], ",,,," + csv.split("\n")[2]);
  assert.throws(() => v.readNotes("{}"));
  assert.deepEqual(v.readNotes(JSON.stringify({format: "moldsense-notes", notes: {"scan-1": {wall: "x", photo: 5}, __proto__x: {}}})),
    {"scan-1": {date: "", wall: "x", photo: "", notes: ""}});
});
test("the page has no outside links or requests", () => {
  assert.ok(html.includes("default-src 'none'"));
  assert.deepEqual([...new Set(html.match(/https?:\/\/[^"'\s]+/g))], ["http://www.w3.org/2000/svg"]);
});
