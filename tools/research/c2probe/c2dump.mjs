#!/usr/bin/env node
// WP4 contention probe reader/driver (firmware/px_c2probe.h, docs/research/WP4-PROBE.md). For each preset: select it (RAM only, nothing is
// saved), wait for the experiment to finish (it starts 2 s after a full preset change and takes ~75 s), dump the record through PING
// pages, decode it, print the report and log JSON.
//   node tools/research/c2probe/c2dump.mjs LABEL [--presets 8,18,28,2] [--w 0+1+3,4,2] [--from N] [--symbols firmware/build/symbols.txt]
//                                           [--home 2] [--timeout 240] [--dir docs/research/wp4] [--read | --raw]
// Revision 2 (BlackBox_1015): --w lists the runs, a run being the workloads that run together (W0 erb, W1 drive, W2 flash, W3 stream, W4 the RAM twin of
// W2): "0+1+3,4,2" is three runs. Every (preset, run) pair is its own experiment, in the order given: a fault of the second core ends the pair it happens in
// and the script stops there (exit 4): the second core stays off until the pedal is power-cycled (switch off, on; USB unplugged for a full cold start), then
// continue with --from N (the pair's index, printed). Nothing is worked around.
// --read: only the status words. Exit codes: 0 finished, 1 an experiment stopped (any workload), 3 device lost, 2 usage.
// READ-ONLY apart from selecting presets (it restores the preset that was selected).
import { appendFileSync, mkdirSync, writeFileSync } from "node:fs";
import { Editor, C } from "../../../docs/pxedit.js";
import { parsePing } from "../../dsp.mjs";
import { nodeMidiAccess } from "../../midi-node.mjs";
const a = process.argv.slice(2), label = a[0];
if (!label) { console.error("usage: c2dump.mjs LABEL [--presets a,b] [--home n] [--timeout s] [--dir d] [--read]"); process.exit(2); }
const opt = (k, d) => { const i = a.indexOf("--" + k); return i < 0 ? d : a[i + 1]; };
const timeout = Number(opt("timeout", 240)), dir = opt("dir", "docs/research/wp4"), homeN = Number(opt("home", 2));
const runs = opt("w", "0+1+3,4,2").split(",").map((r) => r.trim().split("+").reduce((m, d) => m | (1 << Number(d)), 0));
const from = Number(opt("from", 0)), symFile = opt("symbols", "firmware/build/symbols.txt");
const presets = opt("presets", "8,18,28,2").split(",").map((s) => s.trim()).filter(Boolean);
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));
const info = await ed.connect();
if (!info) { console.error("no pedal"); process.exit(2); }
import { readFileSync, existsSync } from "node:fs";
import { NPAGES, PAGEW, STATE, status, decode, report, r2, us, loadSymbols } from "./c2lib.mjs";
const syms = existsSync(symFile) ? loadSymbols(readFileSync(symFile, "utf8")) : null;
const CC_SEL = 119;
const NBLK = info.nblk;
async function ping() {
  const p = parsePing(await ed.request(C.PING));
  const x = p.extra?.slice(NBLK - 9) ?? [];
  for (const o of [0, 37, 74]) {
    if (x.length >= o + 37 && (x[o] >> 12) === 2 && (x[o] & 0xFFF) < 4096) {
      const pg = x[o] & 0xFFF, w = [];
      for (let i = 0; i < PAGEW; i++) w.push((x[o + 1 + 3 * i] + x[o + 2 + 3 * i] * 16384 + x[o + 3 + 3 * i] * 268435456) >>> 0);
      return { p, pg, w };
    }
  }
  return { p, pg: -1, w: null };
}
async function readStatus(tries = 60) {
  for (let t = 0; t < tries; t++) { const r = await ping(); if (r.pg === 0) { const s = status(r.w); s.p = r.p; return s; } }
  throw new Error("no status page (is this the c2probe image?)");
}
async function dump() {
  const words = new Array(NPAGES * PAGEW).fill(0), seen = new Set(); let pings = 0, last = null;
  const t0 = Date.now();
  while (seen.size < NPAGES - 1 && pings < 6 * NPAGES) {
    const r = await ping(); pings++; last = r.p;
    if (r.pg < 0) continue;
    if (r.pg === 0) { for (let i = 0; i < PAGEW; i++) words[i] = r.w[i]; seen.add(0); seen.delete(0); continue; }
    if (r.pg >= NPAGES) throw new Error(`page ${r.pg} out of range (layout mismatch)`);
    for (let i = 0; i < PAGEW; i++) words[r.pg * PAGEW + i] = r.w[i];
    seen.add(r.pg);
  }
  if (seen.size < NPAGES - 1) throw new Error(`only ${seen.size} of ${NPAGES - 1} data pages after ${pings} pings`);
  return { words, pings, sec: (Date.now() - t0) / 1000, p: last };
}
// ---- main ----
mkdirSync(dir, { recursive: true });
const stamp = new Date().toISOString().replace(/[:.]/g, "").slice(0, 15) + "Z";
const file = `${dir}/c2-${label}-${stamp}.log`; writeFileSync(file, "");
const log = (o) => appendFileSync(file, JSON.stringify({ t: new Date().toISOString(), ...o }) + "\n");
const first = await readStatus();
if (first.magic !== 0xC2500001) { console.error("this image has no contention probe record (needs a -DOP_C2PROBE=1 image)"); ed.close(); process.exit(2); }
if (a.includes("--read")) { const s = first; delete s.p; console.log(JSON.stringify({ ...s, stateName: STATE[s.state] })); ed.close(); process.exit(0); }
if (a.includes("--raw")) {      // read-only: the record exactly as the pedal holds it now (no preset is selected), words and the last ping
  const st = await readStatus(); const d = await dump(); const f = `${dir}/c2-${label}-raw-${stamp}.json`;
  writeFileSync(f, JSON.stringify({ t: new Date().toISOString(), status: { ...st, p: undefined }, ping: st.p, words: d.words, pings: d.pings, last: d.p }));
  console.log(`raw ${f} (${d.words.length} words, ${d.pings} pings)  state ${STATE[st.state]} seq ${st.seq}`); ed.close(); process.exit(0);
}
const list = await ed.list();
const slotOf = (w) => { const n = Number(w); const q = Number.isInteger(n) && n >= 1 ? list[n - 1] : list.find((x) => x.name.toLowerCase().includes(String(w).toLowerCase())); if (!q) { console.error("no preset", w); process.exit(2); } return q; };
const was = (await ed.state()).slot, home = slotOf(homeN);
const select = (mask) => ed.link.output.send([0xB0, CC_SEL, mask & 0x7F]);      // the workloads (a Control Change the probe image takes: px_midi_io.h)
let exitCode = 0, pair = 0;
console.log(`pairs: ${presets.length} presets x ${runs.length} runs, symbols ${syms ? symFile : "none"}, starting at ${from}`);
try {
  outer: for (const w of presets) {
    for (const mask of runs) {
      const idx = pair++;
      if (idx < from) continue;
      const q = slotOf(w);
      const tag = `[pair ${idx}] ${q.name} mask 0x${mask.toString(16)} (${[0, 1, 2, 3, 4].filter((i) => mask >> i & 1).map((i) => "W" + i).join("+")})`;
      console.log(tag);
      select(mask); await sleep(0.5);
      const hm = home.slot === q.slot ? list.find((x) => x.slot !== q.slot) : home;   // never the target itself: selecting the same preset changes nothing
      await ed.select(hm.slot); await sleep(1.5);                                      // a full change away from the target, so selecting it is one
      const before = await readStatus(); const x0 = before.p.xrun;
      await ed.select(q.slot);
      const t0 = Date.now(); let s = null;
      for (;;) {
        s = await readStatus();
        if (s.seq !== before.seq && (s.state === 3 || s.state === 4)) break;
        if ((Date.now() - t0) / 1000 > timeout) { console.error(`timeout waiting for the experiment on ${q.name} (state ${STATE[s.state]} seg ${s.seg} k ${s.k} seq ${s.seq}, was ${before.seq})`); exitCode = 1; break; }
        process.stdout.write(`\r${q.name}: ${STATE[s.state]} seg ${s.seg}/10 k ${s.k}   `);
        await sleep(1);
      }
      process.stdout.write("\n");
      if (s.seq === before.seq) continue;
      const prof = s.p.prof ? [...s.p.prof, s.p.extra?.[0]].map((v) => v ?? 0) : null;
      await sleep(1.2);                                                              // the main loop's capture of the fault's evidence (c2p_service) runs a pass after the stop
      const d = await dump();
      const after = await readStatus();
      const consistent = after.seq === s.seq && (after.state === 3 || after.state === 4);
      const dec = decode(d.words, syms);
      const late = (after.p.xrun - x0 + 16384) % 16384;
      const txt = report(`slot ${q.slot + 1} ${q.name}`, dec, prof, `dump ${d.pings} pings ${r2(d.sec)} s${consistent ? "" : "  INCONSISTENT (the record changed during the dump)"}  late blocks (a_xrun) +${late}  load ${after.p.load} peak ${after.p.peak}`);
      console.log(txt);
      log({ ev: "run", pair: idx, mask, slot: q.slot + 1, name: q.name, consistent, late, prof, load: after.p.load, peak: after.p.peak, secondCore: after.p.secondCore, rec: dec });
      const c1lost = dec.status.state === 4 && (dec.status.cpu1.faults || dec.status.cpu1.gaveUp || !dec.status.cpu1.on);
      if (dec.status.state === 4 || dec.workloads.some((o) => o.stopped) || !consistent || late) exitCode = Math.max(exitCode, 1);
      if (c1lost) {
        exitCode = 4;
        console.error(`\nSTOP at pair ${idx}: the second core was retired (${dec.workloads.filter((o) => o.stopped).map((o) => o.name + " " + o.why.join(",")).join("; ")}). Power-cycle the pedal, then continue with --from ${idx + 1} (or --from ${idx} to repeat this pair).`);
        break outer;
      }
    }
  }
} catch (e) { console.error(String(e.stack || e)); log({ ev: "error", msg: String(e.message || e) }); exitCode = 3; }
finally { try { select(0); await sleep(0.3); } catch {} await ed.select(was).catch(() => {}); ed.close(); }   // nothing selected, then the user's preset back: nothing probes it
console.log(`log ${file}`);
process.exit(exitCode);
