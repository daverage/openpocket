#!/usr/bin/env node
// Reads a -DOP_HWBENCH image (firmware/hwbench.c) over USB MIDI: PING's extras carry hwb_w[] 12 words a page (27 pages, the page advances per PING).
//   node tools/research/hwbench.mjs [--out FILE.json]
// READ ONLY. Prints cycles per unit (the harness's own call cost removed), the speed-up of each variant over its reference, mismatches, and the
// random/edge equivalence of madd.f, msub.f, fmin, fmax. The case table below mirrors the enum in firmware/hwbench.c: keep them in step.
import { writeFileSync } from "node:fs";
import { Editor, C } from "../../docs/pxedit.js";
import { parsePing } from "../dsp.mjs";
import { nodeMidiAccess } from "../midi-node.mjs";
const MHZ = Number(process.argv[process.argv.indexOf("--mhz") + 1]) || 372, TK = MHZ / 24;   // core cycles per timer tick (TIMER4 24 MHz)
const REPS = 24, BASE = 44, PAGES = 27, HDR = 8, MAXC = 60;
// [name, units per call, unit, reference case name or null]
const T = [
  ["chain_c", 256, "madd-step", null], ["chain_madd", 256, "madd-step", "chain_c"], ["acc_c", 256, "mac", null], ["acc_madd", 256, "mac", "acc_c"],
  ["ind4_c", 256, "madd-step", null], ["ind4_madd", 256, "madd-step", "ind4_c"],
  ["clamp_br_wide", 128, "sample", null], ["clamp_mm_wide", 128, "sample", "clamp_br_wide"], ["clamp_br_in", 128, "sample", null], ["clamp_mm_in", 128, "sample", "clamp_br_in"],
  ["scale_c", 128, "sample", null], ["scale_rep", 128, "sample", "scale_c"], ["scale_unr4", 128, "sample", "scale_c"],
  ["mix_c", 128, "sample", null], ["mix_madd", 128, "sample", "mix_c"], ["mix_rep", 128, "sample", "mix_c"],
  ["interp_c", 128, "sample", null], ["interp_madd", 128, "sample", "interp_c"], ["env_c", 128, "sample", null], ["env_madd", 128, "sample", "env_c"],
  ["biquad_c", 128, "sample", null], ["biquad_madd", 128, "sample", "biquad_c"], ["biquad_madd2", 128, "sample", "biquad_c"],
  ["ap1_c", 128, "sample", null], ["ap1_madd", 128, "sample", "ap1_c"], ["ap1_rep", 128, "sample", "ap1_c"], ["ap3_c", 128, "sample", null], ["ap3_madd", 128, "sample", "ap3_c"], ["ap3_madd2", 128, "sample", "ap3_c"],
  ["tanh_c", 128, "sample", null], ["tanh_mm", 128, "sample", "tanh_c"], ["tanh_in_c", 128, "sample", null], ["tanh_in_mm", 128, "sample", "tanh_in_c"],
  ["fir_c", 4096, "mac", null], ["fir_madd", 4096, "mac", "fir_c"], ["fir_madd4", 4096, "mac", "fir_c"], ["fir_rep", 4096, "mac", "fir_c"], ["fir_q15", 4096, "mac", "fir_q15_ref"], ["fir_q15_ref", 4096, "mac", null],
  ["sum1", 1024, "word", null], ["sum_pair", 1024, "word", "sum1"], ["stride1", 128, "word", null], ["stride2", 128, "word", null], ["stride4", 128, "word", null], ["sum_lo", 1024, "word", null],
  ["press_c", 128, "sample (10 accs)", null], ["press_madd", 128, "sample (10 accs)", "press_c"],
];
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
if (!(await ed.connect())) { console.error("no pedal"); process.exit(2); }
const w = new Array(PAGES * 12).fill(null), seen = new Set();
for (let tries = 0; tries < PAGES * 6 && seen.size < PAGES; tries++) {
  const p = parsePing(await ed.request(C.PING)), R = p.extra?.slice(5);
  if (!R || R.length < BASE + 37) { console.error("this image has no OP_HWBENCH report"); process.exit(2); }
  const pg = R[BASE] & 255, n = R[BASE] >> 8;
  if (n !== PAGES || pg >= PAGES) continue;
  for (let i = 0; i < 12; i++) w[pg * 12 + i] = (R[BASE + 1 + 3 * i] + R[BASE + 2 + 3 * i] * 16384 + R[BASE + 3 + 3 * i] * 268435456) >>> 0;
  seen.add(pg);
}
ed.close(); process.exit(0);
if (seen.size < PAGES) { console.error(`only ${seen.size} of ${PAGES} pages read`); process.exit(3); }
const f32 = (u) => { const b = new DataView(new ArrayBuffer(4)); b.setUint32(0, u); return b.getFloat32(0); };
console.log(`magic ${w[0].toString(16)} (expect 48574231)  counter moves ${w[1]}  empty-call ${w[2]} ticks  cases ${w[3]} (table ${T.length})`);
console.log(`phase B (interrupts live): ${w[4]} runs, ${w[5]} output mismatches, fir_rep ticks min ${w[6]} max ${w[7]} (${(w[6]*TK).toFixed(0)}..${(w[7]*TK).toFixed(0)} cycles)`);
if (w[3] !== T.length) console.error("WARNING: the case count differs from this table: names are wrong");
const base = w[2], res = {};   // all figures are TIMER4 ticks; x TK = core cycles at --mhz
const cyc = (i) => w[HDR + 4 * i], cmaxT = (i) => w[HDR + 4 * MAXC + i], per = (i) => ((cyc(i) - REPS * base) / REPS) / T[i][1] * TK;
T.forEach((t, i) => { res[t[0]] = { cyclesPerCall: (cyc(i) / REPS - base) * TK, ticks: cyc(i), slowTicks: cmaxT(i), spreadPct: 100 * (cmaxT(i) - cyc(i)) / cyc(i), perUnit: per(i), mism: w[HDR + 4 * i + 1], maxdiff: f32(w[HDR + 4 * i + 2]), chk: w[HDR + 4 * i + 3] }; });
console.log("\ncase".padEnd(16) + "cyc/unit".padStart(9) + "  unit".padEnd(18) + "vs ref".padStart(8) + "  mism  maxdiff   spread% (7 trials)");
T.forEach((t, i) => {
  const ri = t[3] ? T.findIndex((x) => x[0] === t[3]) : -1, r = res[t[0]];
  console.log(t[0].padEnd(16) + per(i).toFixed(2).padStart(9) + ("  " + t[2]).padEnd(18) + (ri >= 0 ? (per(ri) / per(i)).toFixed(2) + "x" : "").padStart(8) + (ri >= 0 ? `  ${String(r.mism).padStart(4)}  ${r.maxdiff.toExponential(2)}` : "") + `   ${res[t[0]].spreadPct.toFixed(2)}`.padStart(ri >= 0 ? 0 : 38));
});
const s = (n) => HDR + 4 * (MAXC - n);
console.log(`\nmadd.f vs mul+add (edge, ${w[s(3) + 3]} triples): ${w[s(3)]} value mismatches, ${w[s(3) + 2]} NaN-payload differences; msub.f: ${w[s(3) + 1]}`);
console.log(`fmin/fmax vs C ternary (edge, ${w[s(2) + 3]} pairs): fmin ${w[s(2)]} mismatches, fmax ${w[s(2) + 1]}; NaN rule flags ${w[s(2) + 2]} (1: fmin(NaN,x)=x, 2: fmin(x,NaN)=x, 4/8: fmax)`);
console.log(`random (${w[s(1) + 3]} triples): madd any-bits ${w[s(1)]}, madd normal-range ${w[s(1) + 1]}, msub any-bits ${w[s(1) + 2]}`);
const out = a => a; const i = process.argv.indexOf("--out");
if (i > 0) writeFileSync(process.argv[i + 1], JSON.stringify({ base, w, res }, null, 1));
