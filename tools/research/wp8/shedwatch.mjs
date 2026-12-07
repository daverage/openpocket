#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-only
// WP8: direct read of the DSP safeguard over USB MIDI (PING): the safety bypass, a block shed for the load, the second core, the late blocks and the load, polled for a while.
// Works on any image that answers PING (production builds included, no E3 needed).
//   node tools/research/wp8/shedwatch.mjs [--seconds 20] [--slot N] [--stress] [--json]
//     (default)  read only: nothing on the pedal changes
//     --slot N   select slot N (from 1) first, RAM only, and select the slot the pedal had again at the end
//     --stress   with --slot: switch EVERY block of that preset on (RAM only, never saved) to push the load over the limit, so that the shed and the bypass can be seen to act;
//                the preset is selected again at the end (that restores it). Needs the owner's approval to run on hardware: it deliberately overloads the DSP.
// Exit: 0 finished (the figures are the finding: a shed or a bypass is reported, never hidden), 2 no pedal or bad arguments.
import { Editor, C } from "../../../docs/pxedit.js";
import { parsePing } from "../../dsp.mjs";
import { nodeMidiAccess } from "../../midi-node.mjs";

const a = process.argv.slice(2);
const opt = (k, d) => { const i = a.indexOf("--" + k); return i < 0 ? d : a[i + 1]; };
const seconds = Number(opt("seconds", 20)), slot = opt("slot", null), stress = a.includes("--stress"), json = a.includes("--json");
if (!(seconds > 0) || (stress && slot === null)) { console.error("usage: shedwatch.mjs [--seconds 20] [--slot N] [--stress (needs --slot)] [--json]"); process.exit(2); }
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
const info = await ed.connect();
if (!info) { console.error("no pedal"); process.exit(2); }
const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));
const wrap14 = (x, y) => (y - x + 16384) % 16384;
const was = (await ed.state()).slot;
const read = async () => { const r = await ed.request(C.PING); return { ...parsePing(r), shed: !!(r[1] & 4) }; };
const first = await read();
try {
  if (slot !== null) {
    await ed.select(Number(slot) - 1); await sleep(1.5);
    if (stress) for (let b = 0; b < info.nblk; b++) { try { await ed.setOn(b, true); } catch (e) { console.error("block", b, e.message); } }
  }
  const base = await read();
  let max = 0, peak = 0, anyShed = false, anyBypass = false, firstShedAt = null, firstBypassAt = null, c1Lost = false, last = base;
  const t0 = Date.now();
  while ((Date.now() - t0) / 1000 < seconds) {
    await sleep(0.5);
    last = await read();
    const t = (Date.now() - t0) / 1000;
    max = Math.max(max, last.load); peak = Math.max(peak, last.peak ?? 0);
    if (last.shed && !anyShed) { anyShed = true; firstShedAt = t; }
    if (last.bypass && !anyBypass) { anyBypass = true; firstBypassAt = t; }
    if (base.secondCore && !last.secondCore) c1Lost = true;
    if (!json) console.log(`${t.toFixed(1).padStart(5)} s  load ${String(last.load).padStart(3)}%  peak ${String(last.peak ?? "?").padStart(3)}%  late ${wrap14(base.xrun ?? 0, last.xrun ?? 0)}  shed ${last.shed ? "YES" : "no "}  bypass ${last.bypass ? "YES" : "no "}  second core ${last.secondCore ? "on" : "OFF"}`);
  }
  const res = { seconds, stress, slot: slot === null ? null : Number(slot), maxLoad: max, maxPeak: peak, late: wrap14(base.xrun ?? 0, last.xrun ?? 0), anyShed, firstShedAt, anyBypass, firstBypassAt, secondCoreLost: c1Lost, secondCoreAtEnd: last.secondCore };
  console.log(json ? JSON.stringify(res) : `RESULT ${JSON.stringify(res)}`);
} finally { if (slot !== null) await ed.select(was).catch(() => {}); ed.close(); }
process.exit(0);
