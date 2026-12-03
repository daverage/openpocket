#!/usr/bin/env node
// irqstat under load (a -DOP_IRQSTAT image): for each preset and each kind of host traffic, a window of N seconds; prints the window's TIMER5 / ALNK0 figures.
//   node tools/research/irqmatrix.mjs [--seconds 20] [--presets "Gig,Ziggy,POG"] [--traffic none,editor,midi,both] [--out FILE.json]
// Traffic: editor = STATE and list requests back to back (read only); midi = a Timing Clock byte every 10 ms and an unmapped CC (119) every 5 ms on channel 1
// (the MIDI screen's "LAST:" line redraws). Presets are selected in RAM (never saved). The maxima are since boot, so they only ever rise: the figure that rose is the condition's.
import { writeFileSync } from "node:fs";
import { Editor, C } from "../../docs/pxedit.js";
import { parsePing } from "../dsp.mjs";
import { nodeMidiAccess } from "../midi-node.mjs";
const a = process.argv.slice(2), opt = (k, d) => { const i = a.indexOf("--" + k); return i < 0 ? d : a[i + 1]; };
const seconds = Number(opt("seconds", 20)), presets = opt("presets", "Gig,Ziggy,POG").split(","), traffics = opt("traffic", "none,editor,midi,both").split(",");
const BASE = 44, NW = 28, PAGES = 3, TK = 24;
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
if (!(await ed.connect())) { console.error("no pedal"); process.exit(2); }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
async function read() {
  const w = new Array(PAGES * 12).fill(0), seen = new Set(); let last;
  for (let t = 0; t < 60 && seen.size < PAGES; t++) {
    const p = parsePing(await ed.request(C.PING)), R = p.extra?.slice(5); last = p;
    if (!R || R.length < BASE + 37) { console.error("no OP_IRQSTAT report"); process.exit(2); }
    const pg = R[BASE] & 255; if ((R[BASE] >> 8) !== PAGES || pg >= PAGES) continue;
    for (let i = 0; i < 12; i++) w[pg * 12 + i] = (R[BASE + 1 + 3 * i] + R[BASE + 2 + 3 * i] * 16384 + R[BASE + 3 + 3 * i] * 268435456) >>> 0;
    seen.add(pg);
  }
  if (seen.size < PAGES) throw new Error("pages missing");
  return { w: w.slice(0, NW), load: last.load, peak: last.peak, late: last.xrun, c2: last.secondCore };
}
const d32 = (x, y) => (x - y) >>> 0, us = (t) => t / TK, s64 = (lo, hi) => hi * 4294967296 + lo;
let stop = false;
async function traffic(kind) {
  const out = ed.link.output, tasks = [];
  if (kind === "editor" || kind === "both") tasks.push((async () => { while (!stop) { try { await ed.state(); await ed.list(); } catch (_) { await sleep(20); } } })());
  if (kind === "midi" || kind === "both") tasks.push((async () => { let v = 0, n = 0; while (!stop) { out.send([0xF8]); if (n++ % 2 === 0) out.send([0xB0, 119, (v++) & 127]); await sleep(5); } })());
  await Promise.all(tasks);
}
const list = await ed.list(), results = [];
for (const pn of presets) {
  const pr = /^\d+$/.test(pn) ? list[Number(pn) - 1] : list.find((q) => q.name.toLowerCase().includes(pn.toLowerCase())); if (!pr) { console.error("no preset", pn); continue; }
  await ed.select(pr.slot); await sleep(2500);
  for (const tk of traffics) {
    stop = false; const r0 = await read(); const run = tk === "none" ? null : traffic(tk);
    await sleep(seconds * 1000); stop = true; if (run) await run; await sleep(100);
    const r1 = await read(), A = r0.w, B = r1.w, dd = (i) => d32(B[i], A[i]), sm = (l, h) => s64(B[l], B[h]) - s64(A[l], A[h]);
    const el = d32(B[1], A[1]), es = el / TK / 1e6, t5n = dd(2), t5s = sm(3, 4), pn_ = dd(6), ps = sm(7, 8), an = dd(13), aw = sm(14, 15), anet = sm(17, 18);
    const row = { preset: `${pr.slot + 1}:${pr.name}`, traffic: tk, window_s: +es.toFixed(2), load: r1.load, peak: r1.peak, late: r1.late, cores: r1.c2 ? 2 : 1,
      t5_rate: Math.round(t5n / es), t5_mean_us: +us(t5s / t5n).toFixed(3), t5_poll_mean_us: pn_ ? +us(ps / pn_).toFixed(2) : null, t5_max_us: +us(B[5]).toFixed(1), t5_poll_max_us: +us(B[9]).toFixed(1), t5_share_pct: +(100 * t5s / el).toFixed(3),
      t5_interval_min_us: +us(B[11]).toFixed(1), t5_interval_max_us: +us(B[12]).toFixed(1),
      alnk_rate: +(an / es).toFixed(1), alnk_wall_mean_us: +us(aw / an).toFixed(1), alnk_wall_max_us: +us(B[16]).toFixed(1), alnk_net_max_us: +us(B[19]).toFixed(1),
      alnk_preempted_pct: +(100 * dd(20) / an).toFixed(1), t5_inside_alnk_per_s: Math.round(dd(10) / es), t5_most_inside_one_alnk_us: +us(B[21]).toFixed(1),
      alnk_share_wall_pct: +(100 * aw / el).toFixed(2), alnk_share_net_pct: +(100 * anet / el).toFixed(2), alnk_interval_max_us: +us(B[23]).toFixed(1) };
    results.push(row); console.log(JSON.stringify(row));
  }
}
const o = opt("out", null); if (o) writeFileSync(o, JSON.stringify(results, null, 1));
ed.close(); process.exit(0);
