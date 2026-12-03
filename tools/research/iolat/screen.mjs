#!/usr/bin/env node
// Clock screening harness (research/io-latency). RAM only: selects presets, never saves. Read-only PING polling.
//   node tools/research/iolat/screen.mjs LABEL [--minutes 10] [--presets "Gig,Ziggy,POLY OCTAVE 2"] [--dwell 60] [--poll 3]
// Logs one JSON line per poll to docs/research/io-latency/screen-LABEL-<utc>.log, with a header of the register report (build must be a
// -DOP_REGDUMP image). Detects a lost pedal (no answer twice, or a USB drop) = crash: logs it, exits 3, keeps the log.
import { writeFileSync, appendFileSync, mkdirSync } from "node:fs";
import { Editor, C } from "../../../docs/pxedit.js";
import { parsePing } from "../../dsp.mjs";
import { nodeMidiAccess } from "../../midi-node.mjs";
const a = process.argv.slice(2), label = a[0];
if (!label) { console.error("usage: screen.mjs LABEL [--minutes N] [--presets a,b,c] [--dwell s] [--poll s]"); process.exit(2); }
const opt = (k, d) => { const i = a.indexOf("--" + k); return i < 0 ? d : a[i + 1]; };
const minutes = Number(opt("minutes", 10)), dwell = Number(opt("dwell", 60)), poll = Number(opt("poll", 3));
const want = opt("presets", "Gig,Ziggy,POLY OCTAVE 2").split(",").map((s) => s.trim());
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));
if (!(await ed.connect())) { console.error("no pedal"); process.exit(2); }
const dir = "docs/research/io-latency"; mkdirSync(dir, { recursive: true });
const file = `${dir}/screen-${label}-${new Date().toISOString().replace(/[:.]/g, "").slice(0, 15)}Z.log`;
const log = (o) => { const l = JSON.stringify({ t: new Date().toISOString(), ...o }); appendFileSync(file, l + "\n"); return l; };
writeFileSync(file, "");
const ping = async () => parsePing(await ed.request(C.PING));
const w32 = (R, i) => (R[i] | (R[i + 1] * 16384) | (R[i + 2] * 268435456)) >>> 0;
function regs(p) {
  const R = p.extra?.slice(5); if (!R || R.length < 44) return null;
  const t4 = R[40] + R[41] * 16384, pll1 = w32(R, 24);
  return { anaCon: R.slice(0, 10), rstSrc: R[11], sysClk: w32(R, 12), mux: w32(R, 15), pll1con1: pll1, multField: (pll1 & 0xFFF) + 2,
           vdc14Boot: R[36], sysvddBoot: R[37], vdc14Now: R[38], sysvddNow: R[39], loop1M_t4: t4, bootSeq: R[42], rstAtBoot: R[43] };
}
const list = await ed.list();
const slots = want.map((w) => { const n = Number(w); const p = Number.isInteger(n) && n >= 1 ? list[n - 1] : list.find((q) => q.name.toLowerCase().includes(w.toLowerCase())); if (!p) { console.error("no preset", w); process.exit(2); } return p; });
let p0 = await ping();
console.log(log({ ev: "start", label, minutes, presets: slots.map((s) => `${s.slot + 1}:${s.name}`), regs: regs(p0), secondCore: p0.secondCore, c1d: p0.extra?.slice(1, 5), load: p0.load }));
const c1d0 = p0.extra?.slice(1, 5);
const seq0 = p0.extra?.[5 + 42];
let fails = 0, late0 = p0.xrun, maxLoad = 0, maxPeak = 0, n = 0, si = 0, nextSwitch = 0, c1bad = false;
const t0 = Date.now();
while ((Date.now() - t0) / 60000 < minutes) {
  try {
    if (Date.now() >= nextSwitch) { const s = slots[si++ % slots.length]; await ed.select(s.slot); log({ ev: "select", slot: s.slot + 1, name: s.name }); nextSwitch = Date.now() + dwell * 1000; await sleep(1.5); }
    const p = await ping(); fails = 0; n++;
    const c1d = p.extra?.slice(1, 5);
    maxLoad = Math.max(maxLoad, p.load); maxPeak = Math.max(maxPeak, p.peak ?? 0);
    if (!p.secondCore) c1bad = true;
    const seq = p.extra?.[5 + 42];
    if (seq !== undefined && seq !== seq0) { console.log(log({ ev: "RESET SEEN", bootSeq0: seq0, bootSeq: seq, note: "a reset the poller missed" })); c1bad = true; }
    console.log(log({ ev: "poll", load: p.load, peak: p.peak, late: (p.xrun - late0 + 16384) % 16384, clip: p.clip, secondCore: p.secondCore, c1d, vdc14: p.extra?.[43], sysvdd: p.extra?.[44] }));
  } catch (e) {
    fails++; console.log(log({ ev: "error", msg: String(e.message || e), fails }));
    if (fails >= 2) { console.log(log({ ev: "DEVICE LOST", elapsedS: Math.round((Date.now() - t0) / 1000), note: "crash suspected: photograph the screen, do not power cycle yet" })); process.exit(3); }
  }
  await sleep(poll);
}
const pe = await ping().catch(() => null);
console.log(log({ ev: "end", polls: n, maxLoad, maxPeak, lateTotal: pe ? (pe.xrun - late0 + 16384) % 16384 : null, secondCoreAlways: !c1bad, c1dStart: c1d0, c1dEnd: pe?.extra?.slice(1, 5), verdict: !c1bad && pe ? "PASS" : "FAIL" }));
ed.close(); process.exit(0);
