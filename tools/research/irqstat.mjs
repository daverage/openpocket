#!/usr/bin/env node
// What the 10 kHz USB timer (TIMER5, priority 4) costs the audio interrupt (ALNK0, priority 3): reads a -DOP_IRQSTAT image (firmware/px_irqstat.h).
//   node tools/research/irqstat.mjs [--seconds 30] [--base 44]
// --base: index of the first figure in the register report (44: package-irqstat has no OP_C1STAT; PING's figure count is a 7-bit byte, so the two reports cannot share an image).
// READ ONLY: PING only. Times are TIMER4 ticks (24 MHz) converted to us; the TIMER5 body excludes the interrupt entry and the wrapper's save/restore.
// Counts are since boot: the figures are the change between the first and the last poll, so start it when the pedal is in the state to be measured.
import { Editor, C } from "../../docs/pxedit.js";
import { parsePing } from "../dsp.mjs";
import { nodeMidiAccess } from "../midi-node.mjs";
const a = process.argv.slice(2), opt = (k, d) => { const i = a.indexOf("--" + k); return i < 0 ? d : Number(a[i + 1]); };
const seconds = opt("seconds", 30), BASE = opt("base", 44), NW = 28, PAGES = 3, TK = 24;   // ticks per us
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
if (!(await ed.connect())) { console.error("no pedal"); process.exit(2); }
const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));
async function read() {
  const w = new Array(PAGES * 12).fill(null), seen = new Set(); let last;
  for (let t = 0; t < 40 && seen.size < PAGES; t++) {
    const p = parsePing(await ed.request(C.PING)), R = p.extra?.slice(5); last = p;
    if (!R || R.length < BASE + 37) { console.error("this image has no OP_IRQSTAT report (or --base is wrong)"); process.exit(2); }
    const pg = R[BASE] & 255; if ((R[BASE] >> 8) !== PAGES || pg >= PAGES) continue;
    for (let i = 0; i < 12; i++) w[pg * 12 + i] = (R[BASE + 1 + 3 * i] + R[BASE + 2 + 3 * i] * 16384 + R[BASE + 3 + 3 * i] * 268435456) >>> 0;
    seen.add(pg);
  }
  if (seen.size < PAGES) { console.error("pages missing"); process.exit(3); }
  return { w: w.slice(0, NW), load: last.load, peak: last.peak, late: last.xrun };
}
const d32 = (x, y) => (x - y) >>> 0, u = (t) => t / TK;
const s64 = (lo, hi) => hi * 4294967296 + lo;
const r0 = await read(); if (!r0.w[0]) { console.error("counters not valid yet"); process.exit(2); }
await sleep(seconds);
const r1 = await read(), A = r0.w, B = r1.w;
const el = d32(B[1], A[1]), elS = el / TK / 1e6;
const dd = (i) => d32(B[i], A[i]);
const sum = (lo, hi) => s64(B[lo], B[hi]) - s64(A[lo], A[hi]);
const t5n = dd(2), t5s = sum(3, 4), pn = dd(6), ps = sum(7, 8), an = dd(13), aw = sum(14, 15), anet = sum(17, 18);
console.log(`window ${elS.toFixed(2)} s   DSP load ${r1.load}%  peak ${r1.peak}%  late/xrun count ${r1.late}   (maxima below are since boot)`);
console.log(`\nTIMER5 (USB, prio 4)`);
console.log(`  rate           ${(t5n / elS).toFixed(0)} /s   (10000 nominal)   interval min ${u(B[11]).toFixed(1)} us, max ${u(B[12]).toFixed(1)} us`);
console.log(`  body, all      mean ${(u(t5s / t5n)).toFixed(2)} us   max ${u(B[5]).toFixed(1)} us`);
console.log(`  body, usb_poll mean ${pn ? u(ps / pn).toFixed(2) : "-"} us   max ${u(B[9]).toFixed(1)} us   (${(pn / elS).toFixed(0)} /s)`);
console.log(`  body, no poll  mean ${t5n > pn ? u((t5s - ps) / (t5n - pn)).toFixed(2) : "-"} us`);
console.log(`  CPU0 share (body only)  ${(100 * t5s / el).toFixed(2)} %   (add the interrupt entry + wrapper: ~30-60 cycles a tick = ~${(10000 * 45 / 372e6 * 100).toFixed(1)} % at 372 MHz)`);
console.log(`\nALNK0 (audio, prio 3)`);
console.log(`  rate           ${(an / elS).toFixed(1)} /s   interval min ${u(B[22]).toFixed(1)} us, max ${u(B[23]).toFixed(1)} us (since boot); entries > 1.125 x the shortest: ${B[24]}`);
console.log(`  wall time      mean ${u(aw / an).toFixed(2)} us   max ${u(B[16]).toFixed(1)} us`);
console.log(`  net of TIMER5  mean ${u(anet / an).toFixed(2)} us   max ${u(B[19]).toFixed(1)} us`);
console.log(`  preempted      ${dd(20)} of ${an} runs (${(100 * dd(20) / an).toFixed(1)} %), TIMER5 ran ${dd(10)} times inside; most TIMER5 time inside one run ${u(B[21]).toFixed(1)} us (since boot)`);
console.log(`  CPU0 share     ${(100 * aw / el).toFixed(2)} % wall, ${(100 * anet / el).toFixed(2)} % net`);
ed.close(); process.exit(0);
