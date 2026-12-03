#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-only
// research/io-latency: repeatable NUX recording procedure for the matched regulator comparison. RAM only on the pedal (selects presets, never saves).
//   node tools/research/iolat/audiotest.mjs LABEL [--secs 30] [--only c0,c2] [--yes]
// Needs ffmpeg, the NUX NMA-3AAP (AVFoundation input, AudioToolbox output; indexes are looked up by name), the cabling of the NUX rig of STAGE1-LATENCY.md
// (NUX out 1 -> pedal in, pedal out -> NUX in 1+2). Records unnormalised 32-bit float 48 kHz stereo WAVs into docs/research/io-latency/audio/LABEL/.
// Same interface gain and pedal output setting for every LABEL: do not touch the knobs between labels.
import { spawn, spawnSync } from "node:child_process";
import { mkdirSync, writeFileSync, appendFileSync, existsSync } from "node:fs";
import readline from "node:readline/promises";
import { Editor, C } from "../../../docs/pxedit.js";
import { parsePing } from "../../dsp.mjs";
import { nodeMidiAccess } from "../../midi-node.mjs";
const a = process.argv.slice(2), label = a[0];
if (!label) { console.error("usage: audiotest.mjs LABEL [--secs 30] [--only c0,c1] [--yes]"); process.exit(2); }
const opt = (k, d) => { const i = a.indexOf("--" + k); return i < 0 ? d : a[i + 1]; };
const secs = Number(opt("secs", 30)), only = opt("only", "").split(",").filter(Boolean), yes = a.includes("--yes");
const dir = `docs/research/io-latency/audio/${label}`; mkdirSync(dir, { recursive: true });
const sh = (c, args) => spawnSync(c, args, { encoding: "utf8" });
const find = (txt, re) => { const m = txt.split("\n").map((l) => l.match(/\[(\d+)\]\s+(.*)/)).filter(Boolean).find((m) => re.test(m[2])); return m ? m[1] : null; };
const inIdx = find(sh("ffmpeg", ["-hide_banner", "-f", "avfoundation", "-list_devices", "true", "-i", ""]).stderr, /NUX NMA-3AAP/);
const outIdx = find(sh("ffmpeg", ["-hide_banner", "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-t", "0.1", "-f", "audiotoolbox", "-list_devices", "true", "-"]).stderr, /NUX NMA-3AAP/);
const usbIdx = find(sh("ffmpeg", ["-hide_banner", "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-t", "0.1", "-f", "audiotoolbox", "-list_devices", "true", "-"]).stderr, /OpenPocket.*:1$/);
if (inIdx === null || outIdx === null) { console.error("NUX NMA-3AAP not found by ffmpeg"); process.exit(2); }
// stimuli, fixed: a 1 kHz tone at -20 dBFS (spurs, THD+N) and silence
const tone = `${dir}/stim-1k-20dBFS.wav`;
if (!existsSync(tone)) sh("ffmpeg", ["-y", "-hide_banner", "-loglevel", "error", "-f", "lavfi", "-i", `sine=f=1000:r=48000:d=${secs + 4}`, "-af", "volume=-20dB", "-ac", "2", "-c:a", "pcm_f32le", tone]);
const conds = [
  { id: "c0", what: "interface loopback: NUX out 1 cabled straight to NUX in 1, silence", cable: "NUX output 1 -> NUX input 1 directly (pedal not in the path)", slot: null, stim: null },
  { id: "c1", what: "pedal input terminated, EMPTY chain, silence", cable: "pedal input: shorting/terminating plug (no cable); pedal output -> NUX in 1", slot: "empty", stim: null },
  { id: "c2", what: "EMPTY chain, 1 kHz -20 dBFS", cable: "NUX out 1 -> pedal in, pedal out -> NUX in 1", slot: "empty", stim: tone },
  { id: "c3", what: "heavy preset (POLY OCTAVES, about 70-75 % load), 1 kHz -20 dBFS", cable: "as c2", slot: "POLY OCTAVES", stim: tone },
  { id: "c4", what: "heavy preset, terminated input, silence", cable: "as c1", slot: "POLY OCTAVES", stim: null },
  { id: "c5", what: "heavy preset, 1 kHz, USB audio active (the pedal's USB output playing silence at 48 kHz at the same time)", cable: "as c2 and USB connected", slot: "POLY OCTAVES", stim: tone, usb: true },
].filter((c) => !only.length || only.includes(c.id));
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi)); const info = await ed.connect();
if (!info) { console.error("no pedal"); process.exit(2); }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const rl = readline.createInterface({ input: process.stdin, output: process.stdout });
const ping = async () => parsePing(await ed.request(C.PING));
const log = (o) => appendFileSync(`${dir}/log.jsonl`, JSON.stringify({ t: new Date().toISOString(), ...o }) + "\n");
const p0 = await ping(); log({ ev: "start", label, secs, regs: p0.extra?.slice(5), load: p0.load, secondCore: p0.secondCore });
let cur = null;
for (const c of conds) {
  console.log(`\n== ${c.id}: ${c.what}\n   cabling: ${c.cable}`);
  if (!yes) await rl.question("   ready? press Enter ");
  if (c.slot) {
    const list = await ed.list(); const s = c.slot === "empty" ? (cur ?? 26) : list.findIndex((p) => p.name.toLowerCase().includes(c.slot.toLowerCase()));
    await ed.select(typeof s === "number" && c.slot !== "empty" ? list[s].slot : s); await sleep(800);
    if (c.slot === "empty") { for (let b = 0; b < info.nblk; b++) { try { await ed.setOn(b, false); } catch (_) {} } if (ed.hasValve) { try { await ed.setOn(10, false); } catch (_) {} } }
    cur = typeof s === "number" ? s : cur; await sleep(1500);
  }
  const before = await ping();
  const f = `${dir}/${c.id}.wav`;
  const rec = spawn("ffmpeg", ["-y", "-hide_banner", "-loglevel", "error", "-f", "avfoundation", "-i", `:${inIdx}`, "-ar", "48000", "-ac", "2", "-t", String(secs), "-c:a", "pcm_f32le", f]);
  const procs = [];
  if (c.stim) procs.push(spawn("ffmpeg", ["-hide_banner", "-loglevel", "error", "-re", "-i", c.stim, "-t", String(secs), "-f", "audiotoolbox", "-audio_device_index", outIdx, "-"]));
  if (c.usb && usbIdx !== null) procs.push(spawn("ffmpeg", ["-hide_banner", "-loglevel", "error", "-re", "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-t", String(secs), "-f", "audiotoolbox", "-audio_device_index", usbIdx, "-"]));
  const polls = []; const t0 = Date.now();
  while (Date.now() - t0 < secs * 1000 + 500) { try { const p = await ping(); polls.push({ load: p.load, peak: p.peak, late: p.xrun, clip: p.clip, c1: p.secondCore }); } catch (e) { polls.push({ err: String(e.message || e) }); } await sleep(2000); }
  await new Promise((r) => rec.on("close", r)); procs.forEach((p) => p.kill());
  const after = await ping();
  log({ ev: "cond", id: c.id, what: c.what, file: f, beforeLate: before.xrun, afterLate: after.xrun, clipBefore: before.clip, clipAfter: after.clip, maxLoad: Math.max(...polls.map((p) => p.load ?? 0)), errors: polls.filter((p) => p.err).length, bootSeq: after.extra?.[5 + 42] });
  console.log(`   recorded ${f}  late ${before.xrun}->${after.xrun}  load max ${Math.max(...polls.map((p) => p.load ?? 0))}  errors ${polls.filter((p) => p.err).length}`);
}
rl.close(); ed.close(); process.exit(0);
