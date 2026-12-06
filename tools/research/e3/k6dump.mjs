#!/usr/bin/env node
// WP2-K6 reader: the watchdog capture record of a -DOP_K6 image from PING (firmware/px_k6.h, fm1_sys.h op_wd). READ ONLY (PING only).
//   node tools/research/e3/k6dump.mjs [--json]    (run it after a reset as well: "previous boot" is the boot before)
import { Editor, C } from "../../../docs/pxedit.js";
import { parsePing } from "../../dsp.mjs";
import { nodeMidiAccess } from "../../midi-node.mjs";
const json = process.argv.includes("--json");
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
const info = await ed.connect();
if (!info) { console.error("no pedal"); process.exit(2); }
const NBLK = info.nblk, NPAGES = 6, PAGEW = 12, NW = 72;
const hex = (v, n = 8) => (v >>> 0).toString(16).toUpperCase().padStart(n, "0");
const w = new Array(NW).fill(0), seen = new Set(); let p, started = false;
for (let t = 0; t < 100 && seen.size < NPAGES; t++) {
  p = parsePing(await ed.request(C.PING));
  const x = p.extra?.slice(NBLK - 9) ?? [], at = [0, 37, 74].find((o) => x.length >= o + 37 && (x[o] >> 8) === 6 && (x[o] & 255) < NPAGES) ?? -1;
  if (at < 0) continue;
  const pg = x[at] & 255;
  if (!started) { if (pg !== 0) continue; started = true; }
  for (let i = 0; i < PAGEW; i++) w[pg * PAGEW + i] = (x[at + 1 + 3 * i] + x[at + 2 + 3 * i] * 16384 + x[at + 3 + 3 * i] * 268435456) >>> 0;
  seen.add(pg);
}
if (seen.size < NPAGES) { console.error("this image has no K6 record (needs a -DOP_K6=1 image)"); ed.close(); process.exit(2); }
const MK = ["ARM", "CLR", "TMO", "IRQ", "FEEDBIT", "EXPT", "EN", "SYS", "IRQINIT", "ROUTE", "MAIN", "LOOP", "TEST", "ENTER", "VEC10", "VEC1", "CAPTURED", "FALLBACK", "STRIKES_CLR"];
const markers = (m) => MK.filter((_, i) => m & (1 << i));
const boot = (c) => ({
  seq: c[0], markers: markers(c[1]), p33RstSrc: hex(c[2], 2), systemRstSrc: hex(c[3]), wdtConBefore: hex(c[4], 2), wdtConAfter: hex(c[5], 2),
  vldKeepBefore: hex(c[6], 2), vldKeepAfter: hex(c[7], 2), sysWdtRegBefore: hex(c[8]), sysWdtRegAfter: hex(c[9]),
  icfgVec10: hex(c[10]), icfgVec1: hex(c[11]), vec10: hex(c[12]), vec1: hex(c[13]), t4AtLastFeed: c[14], feeds: c[15], mainLoops: c[16], audioBlocks: c[17], stage: c[18], t4AtSnapshot: c[19],
  cpu1JobsDone: c[20], cpu1JobsSubmitted: c[21], t4AtHandlerEntry: c[22], vectorAndFlags: { vector: c[23] >> 8, routed: !!(c[23] & 1), resetModeFallback: !!(c[23] & 2), handlerEntered: !!(c[23] & 4) },
  icfgAtSnapshot: hex(c[24]), strikes: c[25], testMode: c[26],
  msBetweenLastFeedAndSnapshot: (c[19] - c[14]) / 24000, secondsAlive: c[19] / 24e6,
});
const out = { magic: hex(w[0]), strikesNow: w[1], sysWdtRegNow: hex(w[2]), deliberateFaultDone: !!w[3], builtTestMode: w[4], previousBoot: boot(w.slice(6, 36)), thisBoot: boot(w.slice(36, 66)) };
console.log(json ? JSON.stringify(out) : JSON.stringify(out, null, 1));
ed.close(); process.exit(0);
