#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-only
// WP4: the A-B-B-A comparison's tables from the e3dump logs of one run (tools/research/wp4/abba.sh): read-only, host only.
//   node tools/research/wp4/abba_report.mjs OUTDIR        (OUTDIR/e3logs/e3-<state>-<p18|reg>-*.log)
// Per state and preset: the figures are means over the completed E3 windows (1024 calls, about 3 s) of the preset's dwell, the worst window, and
// the largest single call (max since boot: a boot's worst call can come from an earlier preset, so it is marked for regressions).
import { readdirSync, readFileSync } from "node:fs";
const dir = process.argv[2];
if (!dir) { console.error("usage: abba_report.mjs OUTDIR"); process.exit(2); }
const files = readdirSync(`${dir}/e3logs`).filter((f) => f.endsWith(".log")).sort();
const mean = (a) => (a.length ? a.reduce((s, v) => s + v, 0) / a.length : NaN);
const r1 = (v) => (Number.isFinite(v) ? Math.round(v * 10) / 10 : "-");
const PERIOD_US = 2902;
function parse(file) {
  const L = readFileSync(`${dir}/e3logs/${file}`, "utf8").split("\n").filter(Boolean).map((l) => JSON.parse(l));
  const segs = []; let cur = null; const start = L.find((x) => x.ev === "start");
  for (const x of L) {
    if (x.ev === "select") { cur = { preset: `${x.slot}:${x.name}`, snaps: [] }; segs.push(cur); }
    else if (x.ev === "snap" && cur) cur.snaps.push(x);
  }
  return { segs, late0: start?.rec?.late ?? 0 };
}
function metricWindows(snaps, name) {
  const w = new Map();
  for (const s of snaps) { const m = s.view?.[name]; if (m && m.nwin) w.set(m.nwin, m); }
  return [...w.values()];
}
function seg(snaps, name, skip = 1) {   // window means of one metric (the first window after the select is dropped: it may hold the switch)
  const w = metricWindows(snaps, name).slice(skip);
  if (!w.length) return null;
  return { mean: mean(w.map((m) => m.lastMeanUs)), worst: Math.max(...w.map((m) => m.lastMeanUs)), maxwin: Math.max(...w.map((m) => m.lastMaxUs)), over: w[w.length - 1].over - w[0].over, nw: w.length };
}
const rows = [];
for (const f of files) {
  const m = f.match(/^e3-(.+)-(p18|reg)-/); if (!m) continue;
  const { segs, late0 } = parse(f);
  for (const sg of segs) {
    const sn = sg.snaps; if (sn.length < 4) continue;
    const loads = sn.slice(3).map((s) => s.load), peaks = sn.map((s) => s.peak), last = sn[sn.length - 1];
    const q = (n) => seg(sn, n);
    const path = q("W_MAKE") ?? q("C1_TURN");
    rows.push({ state: m[1], preset: sg.preset, loadMean: mean(loads), peak: Math.max(...peaks), late: (last.late ?? 0) - late0, path, pathName: q("W_MAKE") ? "W_MAKE" : "C1_TURN",
      enc: q("C0_ENC"), dec: q("C0_DEC"), wait: q("C0_WAIT"), run: q("C1_RUN"), j0: q("W_JOIN0"), j1: q("W_JOIN1"), red: q("W_RED"), fell: q("W_FELL"), wm: q("W_M"), chk: q("W_CHK") });
  }
}
const cell = (s, k = "mean") => (s ? r1(s[k]) : "-");
const pct = (us) => (Number.isFinite(us) ? r1((us / PERIOD_US) * 100) : "-");
console.log(`# WP4 A-B-B-A: ${dir}\n`);
console.log("Window means over the dwell (us unless %). PING load/peak: dsp_block time as % of the 2,902 us block. path = the block's DSP critical path: C1_TURN (baseline: publish -> CPU1 job done) or W_MAKE (WP4: CPU0 dsp_block makespan).\n");
console.log("| state | preset | PING load mean % | peak % | late | path | path mean us (%) | path worst win us (%) | path max call us | C0_ENC mean | C0_DEC mean | C0_WAIT mean | C1_RUN mean | JOIN0 | JOIN1 | RED | FELL over | m |");
console.log("|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|");
for (const r of rows) {
  console.log(`| ${r.state} | ${r.preset} | ${r1(r.loadMean)} | ${r.peak} | ${r.late} | ${r.pathName} | ${cell(r.path)} (${pct(r.path?.mean)}) | ${cell(r.path, "worst")} (${pct(r.path?.worst)}) | ${cell(r.path, "maxwin")} | ${cell(r.enc)} | ${cell(r.dec)} | ${cell(r.wait)} | ${cell(r.run)} | ${cell(r.j0)} | ${cell(r.j1)} | ${cell(r.red)} | ${r.fell ? r.fell.over : "-"} | ${r.wm ? r1(r.wm.mean * 24) : "-"} |`);
}
