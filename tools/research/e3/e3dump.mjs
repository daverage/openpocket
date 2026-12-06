#!/usr/bin/env node
// WP2-E3 reader: assembles the per-service timing record of an -DOP_E3 image from PING (firmware/px_e3.h, docs/research/WP2-E3.md).
//   node tools/research/e3/e3dump.mjs LABEL [--seconds 30] [--poll 0.1] [--presets "8,18,28,2"] [--dwell 60] [--settle 3] [--read]
// --read: one snapshot, print the table and exit. Otherwise polls for --seconds (optionally walking presets, RAM only: selects, never saves),
// logs one JSON line per snapshot to docs/research/wp2/e3-LABEL-<utc>.log and prints the table per preset dwell at the end of each dwell.
// Read-only apart from selecting presets. Exit codes: 0 finished, 3 device lost, 2 usage.
import { appendFileSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { Editor, C } from "../../../docs/pxedit.js";
import { parsePing } from "../../dsp.mjs";
import { nodeMidiAccess } from "../../midi-node.mjs";
const a = process.argv.slice(2), label = a[0];
if (!label) { console.error("usage: e3dump.mjs LABEL [--seconds N] [--poll s] [--presets a,b] [--dwell s] [--settle s] [--read]"); process.exit(2); }
const opt = (k, d) => { const i = a.indexOf("--" + k); return i < 0 ? d : a[i + 1]; };
const seconds = Number(opt("seconds", 30)), poll = Number(opt("poll", 0.1)), dwell = Number(opt("dwell", 60)), settle = Number(opt("settle", 3));
const presets = opt("presets", "").split(",").map((s) => s.trim()).filter(Boolean);
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));
const info = await ed.connect();
if (!info) { console.error("no pedal"); process.exit(2); }
const NBLK = info.nblk, PAGEW = 12, HDR = 8, W = 10, TICKS_US = 24, WIN = 1024;
const NAMES0 = ["C1_RUN", "C1_PICK", "C1_TURN", "C0_WAIT", "C0_ENC", "C0_DEC", "C0_GAP"];
// a -DOP_WP4_ERB image (docs/research/WP4-IMPLEMENTATION.md) has six more CPU0 metrics: the master's makespan, the two join waits, the reduction, the passes it finished itself, the split
const NAMES_WP4 = [...NAMES0, "W_MAKE", "W_JOIN0", "W_JOIN1", "W_RED", "W_FELL", "W_M"];
const NAMES_CHK = [...NAMES_WP4, "W_CHK", "W_CHK_NV"];   // the parity image (-DOP_WP4_CHECK): CPU1 re-runs sampled calls on the single-core bank; over = calls that differed
// the WP5 split image (-DOP_E3_SPLIT, magic 0x45330002): the job's phases (dsp_block's, then the engine's) after C1's three, then CPU0's four
const NAMES_SPLIT = ["C1_RUN", "C1_PICK", "C1_TURN", "S_COMMIT", "S_ENG", "S_OUT", "S_LOAD", "P_PRE", "P_IN", "P_BLK", "P_POST", "C0_WAIT", "C0_ENC", "C0_DEC", "C0_GAP"];
let NAMES = NAMES0, NPAGES = 7;
const FIELDS = ["n", "max", "over", "wn", "wmax", "wsum", "lmax", "lsum", "lsum_max", "nwin"];
const us = (t) => Math.round((t / TICKS_US) * 100) / 100;
// one PING gives one page (12 words, 3 figures each); ping until all seven are in. A snapshot is then spread over >= 7 PINGs
// (words from different instants: each word whole, the set not atomic; a window can roll between pages).
async function snapshot() {
  const w = new Array(14 * PAGEW).fill(0), seen = new Set(); let p, known = NAMES !== NAMES0 || seen.has(0);
  for (let t = 0; t < 150 && !(known && seen.size >= NPAGES); t++) {
    p = parsePing(await ed.request(C.PING)); const R = p.extra?.slice(NBLK - 9);   // (parsePing names 9 block shares; the extras start after the device's nblk)
    if (!R || R.length < 1 + 3 * PAGEW || (R[0] >> 8) !== 4) continue;
    if (process.env.E3DBG) console.error("ping", t, R.length, R.slice(0, 8).join(" "));
    const pg = R[0] & 255; if (pg >= 14) continue;
    for (let i = 0; i < PAGEW; i++) w[pg * PAGEW + i] = (R[1 + 3 * i] + R[2 + 3 * i] * 16384 + R[3 + 3 * i] * 268435456) >>> 0;
    seen.add(pg);
    if (pg === 0 && (w[0] === 0x45330001 || w[0] === 0x45330002)) {
      known = true;   // the metric count (header word 3) says how many pages there are
      NAMES = w[0] === 0x45330002 ? NAMES_SPLIT : w[3] === NAMES_CHK.length ? NAMES_CHK : w[3] === NAMES_WP4.length ? NAMES_WP4 : NAMES0; NPAGES = Math.ceil((HDR + w[3] * W) / PAGEW);
    }
  }
  if (!known || seen.size < NPAGES) return { p, rec: null };
  const rec = { magic: w[0], win: w[1], period: w[2], nmetric: w[3], blocks: w[4], late: w[5], jobs: w[6], m: {},
    cal: { timerReadTicks: (w[7] >>> 16) / 16, addTicks: (w[7] & 0xFFFF) / 16 } };   // the boot self-measurement of the instrumentation's own cost
  NAMES.forEach((nm, k) => { const o = {}; FIELDS.forEach((f, j) => { o[f] = w[HDR + k * W + j]; }); rec.m[nm] = o; });
  return { p, rec };
}
function view(rec) {   // the figures worth reading, in microseconds, and the load against the block period
  const per = rec.period, out = {};
  for (const [nm, m] of Object.entries(rec.m)) {
    out[nm] = { n: m.n, lastMeanUs: m.nwin ? us(m.lsum / WIN) : null, lastMaxUs: us(m.lmax), maxUs: us(m.max), over: m.over,
      worstWinMeanUs: m.nwin ? us(m.lsum_max / WIN) : null, winLoadPct: m.nwin ? Math.round((m.lsum / WIN / per) * 1000) / 10 : null,
      worstWinLoadPct: m.nwin ? Math.round((m.lsum_max / WIN / per) * 1000) / 10 : null, nwin: m.nwin };
  }
  return out;
}
function table(rec, extra = "") {
  const v = view(rec);
  const rows = [`${"metric".padEnd(8)} ${"n".padStart(9)} ${"mean us".padStart(8)} ${"wmax us".padStart(8)} ${"max us".padStart(9)} ${"over".padStart(7)} ${"worst-win mean".padStart(15)} ${"load%".padStart(6)} ${"worst%".padStart(7)}`];
  for (const [nm, m] of Object.entries(v)) rows.push(`${nm.padEnd(8)} ${String(m.n).padStart(9)} ${String(m.lastMeanUs ?? "-").padStart(8)} ${String(m.lastMaxUs).padStart(8)} ${String(m.maxUs).padStart(9)} ${String(m.over).padStart(7)} ${String(m.worstWinMeanUs ?? "-").padStart(15)} ${String(m.winLoadPct ?? "-").padStart(6)} ${String(m.worstWinLoadPct ?? "-").padStart(7)}`);
  return `blocks ${rec.blocks} late ${rec.late} jobs ${rec.jobs} period ${us(rec.period)} us; self-cost per timer read ${rec.cal.timerReadTicks} ticks, per e3_add ${rec.cal.addTicks} ticks (${us(rec.cal.addTicks)} us) ${extra}\n` + rows.join("\n");
}
let { p: p0, rec: r0 } = await snapshot(); if (process.env.E3DBG) console.error(JSON.stringify(r0));
if (!r0 || (r0.magic !== 0x45330001 && r0.magic !== 0x45330002)) { console.error("this image has no E3 record (needs a -DOP_E3=1 image)"); ed.close(); process.exit(2); }
if (a.includes("--read")) { console.log(table(r0, `load ${p0.load} peak ${p0.peak} secondCore ${p0.secondCore}`)); ed.close(); process.exit(0); }
const dir = process.env.E3_LOGDIR || "docs/research/wp2"; mkdirSync(dir, { recursive: true });
const file = `${dir}/e3-${label}-${new Date().toISOString().replace(/[:.]/g, "").slice(0, 15)}Z.log`; writeFileSync(file, "");
const log = (o) => { const l = JSON.stringify({ t: new Date().toISOString(), ...o }); appendFileSync(file, l + "\n"); return l; };
const list = presets.length ? await ed.list() : [];
const slots = presets.map((w) => { const n = Number(w); const q = Number.isInteger(n) && n >= 1 ? list[n - 1] : list.find((x) => x.name.toLowerCase().includes(w.toLowerCase())); if (!q) { console.error("no preset", w); process.exit(2); } return q; });
console.log(log({ ev: "start", label, seconds, presets: slots.map((s) => `${s.slot + 1}:${s.name}`), rec: r0 }));
const stepsFile = opt("steps", "");
if (stepsFile) {   // --steps FILE: [{label, select (1-based slot, optional), sets: [[block, what, k, v], ...] (RAM only, Editor.set), dwell (s)}, ...]; logs "step" and "snap" events (analyze with tools/research/wp4/steps_report.mjs)
  const steps = JSON.parse(readFileSync(stepsFile, "utf8")); let n = 0, lost = 0;
  console.log(log({ ev: "start", label, steps: steps.length, rec: r0 }));
  for (const st of steps) {
    try {
      if (st.select) await ed.select(st.select - 1);
      const got = []; for (const [b, w, k, v] of st.sets || []) got.push(await ed.set(b, w, k, v));
      console.log(log({ ev: "step", label: st.label, select: st.select ?? null, sets: st.sets || [], got })); await sleep(settle);
      const t1 = Date.now(); let m = 0, ai = 0;
      while ((Date.now() - t1) / 1000 < st.dwell) {
        // optional actions between snapshots (RAM only): sweep {block, what, k, from, to, steps} = triangle sweep of one value; storm {slots} = cycle through presets (1-based);
        // toggle {block} = block off/on alternately; one action per loop turn
        if (st.sweep) { const w = st.sweep, ph = (ai % (2 * w.steps)) / w.steps, tri = ph <= 1 ? ph : 2 - ph; await ed.set(w.block, w.what ?? 0, w.k, Math.round(w.from + (w.to - w.from) * tri)); }
        else if (st.storm) await ed.select(st.storm.slots[ai % st.storm.slots.length] - 1);
        else if (st.toggle) await ed.set(st.toggle.block, 1, 0, ai % 2);
        ai++;
        const { p, rec } = await snapshot(); if (rec) { m++; n++; log({ ev: "snap", step: st.label, load: p.load, peak: p.peak, late: p.xrun, secondCore: p.secondCore, view: view(rec), blocks: rec.blocks, jobs: rec.jobs }); }
        await sleep(poll);
      }
      lost = 0;
    } catch (e) { console.log(log({ ev: "error", step: st.label, msg: String(e.message || e) })); if (++lost >= 2) { console.log(log({ ev: "DEVICE LOST", step: st.label })); process.exit(3); } }
  }
  console.log(log({ ev: "end", snaps: n, file })); ed.close(); process.exit(0);
}
const t0 = Date.now(); let si = 0, nextSwitch = 0, fails = 0, cur = null, last = r0, lastP = p0, nsnap = 0;
const finish = (why) => { if (!last) return; console.log(`\n== ${cur ? `slot ${cur.slot + 1} ${cur.name}` : "run"} (${why})\n` + table(last, `load ${lastP?.load} peak ${lastP?.peak} secondCore ${lastP?.secondCore}`)); log({ ev: "summary", preset: cur && `${cur.slot + 1}:${cur.name}`, view: view(last), blocks: last.blocks, late: last.late, jobs: last.jobs }); };
while ((Date.now() - t0) / 1000 < seconds) {
  try {
    if (slots.length && Date.now() >= nextSwitch) {
      if (cur) finish("dwell end");
      cur = slots[si++ % slots.length]; await ed.select(cur.slot); log({ ev: "select", slot: cur.slot + 1, name: cur.name });
      nextSwitch = Date.now() + dwell * 1000; await sleep(settle);
    }
    const { p, rec } = await snapshot(); fails = 0;
    if (rec) { last = rec; lastP = p; nsnap++; log({ ev: "snap", s: Math.round((Date.now() - t0) / 100) / 10, preset: cur && cur.slot + 1, load: p.load, peak: p.peak, late: p.xrun, secondCore: p.secondCore, view: view(rec), blocks: rec.blocks, jobs: rec.jobs }); }
  } catch (e) {
    fails++; console.log(log({ ev: "error", msg: String(e.message || e), fails }));
    if (fails >= 2) { console.log(log({ ev: "DEVICE LOST", elapsedS: Math.round((Date.now() - t0) / 1000) })); process.exit(3); }
  }
  await sleep(poll);
}
finish("end");
console.log(log({ ev: "end", snaps: nsnap, file })); ed.close(); process.exit(0);
