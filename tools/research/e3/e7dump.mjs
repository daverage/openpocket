#!/usr/bin/env node
// WP2-E7 reader: assembles the read-only diagnostics record of a -DOP_E7 image from PING (firmware/px_e7.h, docs/research/WP2-E7.md).
//   node tools/research/e3/e7dump.mjs [--json] [--repeat N --every s]
//   node tools/research/e3/e7dump.mjs --soak SECONDS [--presets 8,18,28,2 --dwell s --every s]   (reads a record every --every s while walking presets in RAM; reports any change in the words that must not change)
// READ ONLY: it sends PING only. With --repeat it prints N records (to watch the live words and the collection cost).
import { Editor, C } from "../../../docs/pxedit.js";
import { parsePing } from "../../dsp.mjs";
import { nodeMidiAccess } from "../../midi-node.mjs";
const a = process.argv.slice(2);
const opt = (k, d) => { const i = a.indexOf("--" + k); return i < 0 ? d : a[i + 1]; };
const json = a.includes("--json"), repeat = Number(opt("repeat", 1)), every = Number(opt("every", 1));
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
const info = await ed.connect();
if (!info) { console.error("no pedal"); process.exit(2); }
const NBLK = info.nblk, NPAGES = 6, PAGEW = 12, NW = 72;
const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));
const hex = (v, n = 8) => (v >>> 0).toString(16).toUpperCase().padStart(n, "0");
async function record() {
  // the record is gathered when the first page is sent; ask until page 0 appears, then take the six pages in a row
  const w = new Array(NW).fill(0), seen = new Set(); let p, started = false;
  for (let t = 0; t < 80 && seen.size < NPAGES; t++) {
    p = parsePing(await ed.request(C.PING));
    // E7's figures come after the blocks' shares and after E3's page when the image has it (a 0x4xx page id): find our 0x5xx id
    const x = p.extra?.slice(NBLK - 9) ?? [], at = [0, 37].find((o) => x.length >= o + 37 && (x[o] >> 8) === 5 && (x[o] & 255) < NPAGES) ?? -1;
    if (at < 0) continue;
    const pg = x[at] & 255;
    if (!started) { if (pg !== 0) continue; started = true; }
    for (let i = 0; i < PAGEW; i++) w[pg * PAGEW + i] = (x[at + 1 + 3 * i] + x[at + 2 + 3 * i] * 16384 + x[at + 3 + 3 * i] * 268435456) >>> 0;
    seen.add(pg);
  }
  return seen.size === NPAGES ? { p, w } : null;
}
function decode(w, p) {
  const bits = (v, lo, n) => (v >>> lo) & ((1 << n) - 1);
  const crash = { count: w[11], pc: hex(w[12]), rets: hex(w[13]), vec: w[14], emu: hex(w[15]), dbg: hex(w[16]), sp: hex(w[17]), psr: hex(w[18]), icfg: hex(w[19]), uptimeMs: w[20], early: w[21], etm: [22, 23, 24, 25].map((i) => hex(w[i])) };
  const frame = w[50] ? { count: w[50], pc: hex(w[51]), r: Array.from({ length: 16 }, (_, i) => hex(w[52 + i])), usp: hex(w[68]), ssp: hex(w[69]) } : null;
  const clkreg = Object.fromEntries(["SYS_CLK_CON 0x10014", "CLK_MUX 0x1000C", "HSB_LSB_DIV 0x10008", "PLL1_CON0 0x119A8", "PLL1_CON1 0x119AC", "PLL0_CON0 0x119A0", "FLASH_DIV 0x40204", "C1_CON 0x1EEE004"].map((n, i) => [n, hex(w[41 + i])]));
  const mult = (w[45] & 0xFFF) + 2;
  return {
    magic: hex(w[0]), uptimeMs: w[1], blocks: w[2], collectCostMaxUs: Math.round((w[3] / 24) * 100) / 100, rounds: w[4],
    cpu1Fault: { pc: hex(w[70]), rets: hex(w[71]) },
    cpu1: { on: !!(w[5] & 1), why: bits(w[5], 4, 4), faults: bits(w[5], 8, 8), request: w[6], complete: w[7], rejected: w[8], misread: w[9], jobs: w[10] },
    crash: w[11] ? crash : "none recorded", crashFrame: frame,
    audioLoop: { stage: w[26], blocks: w[27], load: w[28], peak: w[29], nans: w[30], c1: w[31], loops: w[32], crashSeen: w[33], safe: w[34] },
    boot: { vdc0: bits(w[35], 0, 8), vdc1: bits(w[35], 8, 8), sys0: bits(w[35], 16, 8), sys1: bits(w[35], 24, 8), dcdc: bits(w[36], 0, 8), rstSrc: hex(bits(w[36], 8, 8), 2), pinr: hex(bits(w[36], 16, 8), 2) },
    live: { vdc14Level: bits(w[37], 0, 8), sysvddLevel: bits(w[37], 8, 8), p33RstSrc: hex(bits(w[37], 16, 8), 2), anaCon: [38, 39].flatMap((i) => [0, 8, 16, 24].map((s) => hex(bits(w[i], s, 8), 2))).concat([hex(bits(w[40], 0, 8), 2), hex(bits(w[40], 8, 8), 2)]), pinrCon: hex(bits(w[40], 16, 8), 2), systemRstSrc: hex(w[49]) },
    clocks: clkreg,
    pll1MultiplierField: w[45] & 0xFFF, derivedMHzIfPLL1x2over3: Math.round(mult * 4 / 3),
    pingLoad: p.load, pingPeak: p.peak, pingLate: p.xrun, stackFree: p.stackFree, irqStackFree: p.irqStackFree,
  };
}
if (a.includes("--soak")) {
  const seconds = Number(opt("soak", 600)), dwell = Number(opt("dwell", 150)), ev = Number(opt("every", 2));
  const list = await ed.list(), slots = opt("presets", "8,18,28,2").split(",").map((w) => list[Number(w) - 1]);
  const STATIC = [35, 36, 41, 42, 43, 44, 45, 46, 47, 48, 38, 39, 40];   // supply levels at boot, the clock registers, P33 analog registers: none of these may move
  const dyn = new Set([37]);                                                  // live levels + sticky reset source: compared separately
  let base = null, n = 0, changes = [], lastJobs = 0, maxCost = 0, maxLoad = 0, maxPeak = 0, late0 = null, lateN = 0, si = 0, nextSwitch = 0, left = 0;
  const t0 = Date.now(); let cur = null;
  while ((Date.now() - t0) / 1000 < seconds) {
    if (Date.now() >= nextSwitch) { cur = slots[si++ % slots.length]; await ed.select(cur.slot); nextSwitch = Date.now() + dwell * 1000; await sleep(2); }
    const r = await record(); if (!r) { console.log(JSON.stringify({ ev: "no record", s: (Date.now() - t0) / 1000 })); continue; }
    n++; const w = r.w;
    if (!base) base = w.slice();
    for (const i of [...STATIC, 37, 11, 12, 13, 14, 15, 16]) if (w[i] !== base[i]) changes.push({ s: Math.round((Date.now() - t0) / 100) / 10, word: i, was: hex(base[i]), now: hex(w[i]) });
    if (!(w[5] & 1) || (w[5] >> 8) & 255) left++;
    maxCost = Math.max(maxCost, w[3]); maxLoad = Math.max(maxLoad, r.p.load); maxPeak = Math.max(maxPeak, r.p.peak); late0 ??= r.p.xrun; lateN = (r.p.xrun - late0 + 16384) % 16384;
    if (n % 15 === 1) console.log(JSON.stringify({ ev: "poll", n, s: Math.round((Date.now() - t0) / 1000), slot: cur.slot + 1, load: r.p.load, peak: r.p.peak, late: lateN, collectMaxUs: Math.round(w[3] / 24 * 100) / 100, rounds: w[4], cpu1on: !!(w[5] & 1), crashCount: w[11] }));
    await sleep(ev);
  }
  console.log(JSON.stringify({ ev: "end", records: n, changesInStaticWords: changes.length, changes: changes.slice(0, 10), collectCostMaxUs: Math.round(maxCost / 24 * 100) / 100, collectCostMaxTicks: maxCost, maxLoad, maxPeak, lateBlocks: lateN, cpu1LeftSamples: left, verdict: !changes.length && !left && !lateN ? "PASS" : "CHECK" }));
  ed.close(); process.exit(0);
}
for (let n = 0; n < repeat; n++) {
  const r = await record();
  if (!r) { console.error("this image has no E7 record (needs a -DOP_E7=1 image)"); ed.close(); process.exit(2); }
  const d = decode(r.w, r.p);
  console.log(json ? JSON.stringify(d) : JSON.stringify(d, null, 1));
  if (n + 1 < repeat) await sleep(every);
}
ed.close(); process.exit(0);
