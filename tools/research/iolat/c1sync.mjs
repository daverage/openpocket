#!/usr/bin/env node
// CPU1 synchronisation experiments (research/io-latency): polls PING of a -DOP_C1STAT image and decodes the second core's counters
// (firmware/bsp/chip/fm1_cpu1.h op_c1s0/op_c1s1, exported by openpocket.c op_rd_snap after the 44 register figures).
//   node tools/research/iolat/c1sync.mjs LABEL [--seconds 60] [--poll 1] [--presets "Gig,Ziggy,POLY OCTAVE 2"] [--dwell 60] [--read]
// --read: one PING, print the counters and exit (after a crash and restart: the counters of the failed run are still in RAM until the next CPU1 start).
// RAM only: selects presets (never saves); read-only otherwise. Logs one JSON line per poll to docs/research/io-latency/c1sync-LABEL-<utc>.log.
// Exit codes: 0 finished, 3 device lost or CPU1 left (a crash or a retirement), 2 usage.
import { appendFileSync, mkdirSync, writeFileSync } from "node:fs";
import { Editor, C } from "../../../docs/pxedit.js";
import { parsePing } from "../../dsp.mjs";
import { nodeMidiAccess } from "../../midi-node.mjs";
const a = process.argv.slice(2), label = a[0];
if (!label) { console.error("usage: c1sync.mjs LABEL [--seconds N] [--poll s] [--presets a,b] [--dwell s] [--read]"); process.exit(2); }
const opt = (k, d) => { const i = a.indexOf("--" + k); return i < 0 ? d : a[i + 1]; };
const seconds = Number(opt("seconds", 60)), poll = Number(opt("poll", 1)), dwell = Number(opt("dwell", 60));
const presets = opt("presets", "").split(",").map((s) => s.trim()).filter(Boolean);
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));
if (!(await ed.connect())) { console.error("no pedal"); process.exit(2); }
const BASE = 44, NW = 25, TICKS_US = 24, BLOCK_US = (128 / 44100) * 1e6;
const file = a.includes("--read") ? null : (() => {
  const dir = "docs/research/io-latency"; mkdirSync(dir, { recursive: true });
  const f = `${dir}/c1sync-${label}-${new Date().toISOString().replace(/[:.]/g, "").slice(0, 15)}Z.log`; writeFileSync(f, ""); return f;
})();
const log = (o) => { const l = JSON.stringify({ t: new Date().toISOString(), ...o }); if (file) appendFileSync(file, l + "\n"); return l; };
const ping = async () => {   // the counters come 12 words a PING, 3 pages (openpocket.c OP_C1S_PAGES): ping until all three are in
  const w = new Array(36).fill(0), seen = new Set(); let p;
  for (let t = 0; t < 30 && seen.size < 3; t++) {
    p = parsePing(await ed.request(C.PING)); const R = p.extra?.slice(5);
    if (!R || R.length < BASE + 37) break;
    const pg = R[BASE] & 255; if ((R[BASE] >> 8) !== 3 || pg > 2) continue;
    for (let i = 0; i < 12; i++) w[pg * 12 + i] = (R[BASE + 1 + 3 * i] + R[BASE + 2 + 3 * i] * 16384 + R[BASE + 3 + 3 * i] * 268435456) >>> 0;
    seen.add(pg);
  }
  p.c1w = seen.size === 3 ? w : null; return p;
};
function words(p) {
  const w = p.c1w; if (!w) return null;
  const f = w[0];
  return { valid: !!(f & 1), on: !!(f & 2), why: (f >> 4) & 15, faults: (f >> 8) & 255, sync: (f >> 16) & 7,
           pubs: w[1], req: w[2], comp: w[3], rej: w[4], jobs: w[5],
           c0: { n: w[6], sum: w[7], max: w[8], hold: w[9] }, c1: { n: w[10], sum: w[11], max: w[12], hold: w[13] },
           pickSum: w[14], pickMax: w[15], turnSum: w[16], turnMax: w[17], runSum: w[18], runMax: w[19], hintDis: w[20], rejects: w[21], polls: w[22], blocks: w[23], idles: w[24] };
}
const us = (t) => Math.round((t / TICKS_US) * 10) / 10;
const d32 = (x, y) => (x - y) >>> 0;
function derive(w, w0) {   // since the previous poll
  if (!w || !w0) return null;
  const dj = d32(w.jobs, w0.jobs), db = d32(w.blocks, w0.blocks), el = db * BLOCK_US;
  const avg = (s, s0, n) => (n ? us(d32(s, s0) / n) : null);
  return { jobs: dj, blocks: db,
    c1LoadPct: el ? Math.round((d32(w.runSum, w0.runSum) / TICKS_US / el) * 1000) / 10 : null,
    runAvgUs: avg(w.runSum, w0.runSum, dj), pickAvgUs: avg(w.pickSum, w0.pickSum, dj), turnAvgUs: avg(w.turnSum, w0.turnSum, dj),
    lock0AvgUs: avg(w.c0.sum, w0.c0.sum, d32(w.c0.n, w0.c0.n)), lock1AvgUs: avg(w.c1.sum, w0.c1.sum, d32(w.c1.n, w0.c1.n)),
    locks0: d32(w.c0.n, w0.c0.n), locks1: d32(w.c1.n, w0.c1.n), waitPolls: d32(w.polls, w0.polls) };
}
const show = (w) => w && ({ ...w, c0: { ...w.c0, maxUs: us(w.c0.max), holdUs: us(w.c0.hold) }, c1: { ...w.c1, maxUs: us(w.c1.max), holdUs: us(w.c1.hold) },
  pickMaxUs: us(w.pickMax), turnMaxUs: us(w.turnMax), runMaxUs: us(w.runMax) });
let p0 = await ping(), w0 = words(p0);
if (a.includes("--read")) { console.log(JSON.stringify({ load: p0.load, peak: p0.peak, late: p0.xrun, secondCore: p0.secondCore, w: show(w0) }, null, 1)); ed.close(); process.exit(0); }
if (!w0) { console.error("this image has no OP_C1STAT counters"); process.exit(2); }
const list = presets.length ? await ed.list() : [];
const slots = presets.map((w) => { const n = Number(w); const p = Number.isInteger(n) && n >= 1 ? list[n - 1] : list.find((q) => q.name.toLowerCase().includes(w.toLowerCase())); if (!p) { console.error("no preset", w); process.exit(2); } return p; });
console.log(log({ ev: "start", label, seconds, sync: w0.sync, on: w0.on, secondCore: p0.secondCore, presets: slots.map((s) => `${s.slot + 1}:${s.name}`), w: show(w0) }));
let prev = w0, last = w0, fails = 0, late0 = p0.xrun, maxLoad = 0, maxPeak = 0, n = 0, si = 0, nextSwitch = 0, left = false;
const agg = { c1Load: [], turnMaxUs: 0, pickMaxUs: 0, lock0MaxUs: 0, lock1MaxUs: 0, hold0MaxUs: 0, hold1MaxUs: 0 };
const t0 = Date.now();
while ((Date.now() - t0) / 1000 < seconds) {
  try {
    if (slots.length && Date.now() >= nextSwitch) { const s = slots[si++ % slots.length]; await ed.select(s.slot); log({ ev: "select", slot: s.slot + 1, name: s.name }); nextSwitch = Date.now() + dwell * 1000; await sleep(1.5); }
    const p = await ping(); fails = 0; n++;
    const w = words(p); const dv = derive(w, prev);
    if (w) { last = w; prev = w; }
    maxLoad = Math.max(maxLoad, p.load); maxPeak = Math.max(maxPeak, p.peak ?? 0);
    if (dv?.c1LoadPct != null) agg.c1Load.push(dv.c1LoadPct);
    if (w) { agg.turnMaxUs = Math.max(agg.turnMaxUs, us(w.turnMax)); agg.pickMaxUs = Math.max(agg.pickMaxUs, us(w.pickMax));
      agg.lock0MaxUs = Math.max(agg.lock0MaxUs, us(w.c0.max)); agg.lock1MaxUs = Math.max(agg.lock1MaxUs, us(w.c1.max));
      agg.hold0MaxUs = Math.max(agg.hold0MaxUs, us(w.c0.hold)); agg.hold1MaxUs = Math.max(agg.hold1MaxUs, us(w.c1.hold)); }
    if (!p.secondCore || (w && (!w.on || w.rej || w.faults))) left = true;
    console.log(log({ ev: "poll", s: Math.round((Date.now() - t0) / 100) / 10, load: p.load, peak: p.peak, late: (p.xrun - late0 + 16384) % 16384, clip: p.clip, secondCore: p.secondCore,
      on: w?.on, why: w?.why, req: w?.req, comp: w?.comp, rej: w?.rej, faults: w?.faults, hintDis: w?.hintDis, idles: w?.idles, d: dv,
      lockMaxUs: w && { c0: us(w.c0.max), c1: us(w.c1.max) }, holdMaxUs: w && { c0: us(w.c0.hold), c1: us(w.c1.hold) }, turnMaxUs: w && us(w.turnMax) }));
    if (left) { console.log(log({ ev: "CPU1 LEFT", note: "retired or faulted: read --read after the restart for the record" })); break; }
  } catch (e) {
    fails++; console.log(log({ ev: "error", msg: String(e.message || e), fails, lastCounters: show(last) }));
    if (fails >= 2) { console.log(log({ ev: "DEVICE LOST", elapsedS: Math.round((Date.now() - t0) / 1000), lastCounters: show(last), note: "crash suspected: wait for the restart, then run with --read (the failed run's counters stay in RAM until CPU1 next starts)" })); process.exit(3); }
  }
  await sleep(poll);
}
const pe = await ping().catch(() => null);
const c1 = agg.c1Load; const mean = c1.length ? Math.round((c1.reduce((x, y) => x + y, 0) / c1.length) * 10) / 10 : null;
console.log(log({ ev: "end", polls: n, maxLoad, maxPeak, lateTotal: pe ? (pe.xrun - late0 + 16384) % 16384 : null, secondCoreAlways: !left, c1LoadMeanPct: mean, c1LoadMaxPct: c1.length ? Math.max(...c1) : null,
  agg, final: show(last), verdict: !left && pe ? "PASS" : "FAIL" }));
ed.close(); process.exit(left ? 3 : 0);
