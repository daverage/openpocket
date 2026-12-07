#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-only
// WP7: the analogue round trip of the pedal image that is running, per preset (RAM only, nothing is saved; docs/research/WP7-AUDIO-SCHEDULING.md section 8).
//   node tools/research/wp7/rt7.mjs OUTDIR LABEL [--secs 14] [--cases empty,2,28,8,18]
// Rig (the one of STAGE1-LATENCY.md section 7, plus a reference): NUX output 1 -> pedal input, pedal output -> NUX input 1, and NUX output 2 -> NUX input 2 by a short cable.
// The pedal's reamp must be OFF (the jack is the input). Each case: select the preset (chain.mjs; "empty" = slot 2 with every block off), play tools/research/wp7/rtlat.py's burst train,
// record both NUX inputs, analyse with the reference (pedal delay = onset in input 1 minus onset in input 2) and without. Uses the existing tools/research/iolat/chain.mjs.
import { spawn, spawnSync } from "node:child_process";
import { mkdirSync, existsSync, appendFileSync } from "node:fs";
const a = process.argv.slice(2), out = a[0], label = a[1];
if (!out || !label) { console.error("usage: rt7.mjs OUTDIR LABEL [--secs 14] [--cases empty,2,28,8,18]"); process.exit(2); }
const opt = (k, d) => { const i = a.indexOf("--" + k); return i < 0 ? d : a[i + 1]; };
const secs = Number(opt("secs", 14)), cases = opt("cases", "empty,2,28,8,18").split(",");
mkdirSync(out, { recursive: true });
const sh = (c, args) => spawnSync(c, args, { encoding: "utf8" });
const find = (txt, re) => { const m = txt.split("\n").map((l) => l.match(/\[(\d+)\]\s+(.*)/)).filter(Boolean).find((m) => re.test(m[2])); return m ? m[1] : null; };
const inIdx = find(sh("ffmpeg", ["-hide_banner", "-f", "avfoundation", "-list_devices", "true", "-i", ""]).stderr, /NUX NMA-3AAP/);
const outIdx = find(sh("ffmpeg", ["-hide_banner", "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-t", "0.1", "-f", "audiotoolbox", "-list_devices", "true", "-"]).stderr, /NUX NMA-3AAP/);
if (inIdx === null || outIdx === null) { console.error("NUX NMA-3AAP not found by ffmpeg"); process.exit(2); }
const stim = `${out}/stim.wav`;
if (!existsSync(stim)) { const r = sh("python3", ["-I", "tools/research/wp7/rtlat.py", "make", stim]); if (r.status) { console.error(r.stderr); process.exit(2); } }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
for (const c of cases) {
  const r = c === "empty" ? sh("node", ["tools/research/iolat/chain.mjs", "empty", "2"]) : sh("node", ["tools/research/iolat/chain.mjs", "select", c]);
  if (r.status) { console.error(`case ${c}: chain.mjs failed\n${r.stderr}`); process.exit(3); }
  const ping = JSON.parse(r.stdout.trim().split("\n").pop());
  await sleep(1000);
  const f = `${out}/${label}-${c}.wav`;
  const rec = spawn("ffmpeg", ["-y", "-hide_banner", "-loglevel", "error", "-f", "avfoundation", "-i", `:${inIdx}`, "-ar", "48000", "-ac", "2", "-t", String(secs + 2), "-c:a", "pcm_f32le", f]);
  await sleep(800);
  const play = spawn("ffmpeg", ["-hide_banner", "-loglevel", "error", "-re", "-i", stim, "-t", String(secs), "-f", "audiotoolbox", "-audio_device_index", outIdx, "-"]);
  await new Promise((r) => rec.on("close", r)); play.kill();
  const ref = sh("python3", ["-I", "tools/research/wp7/rtlat.py", "analyze", `${out}/stim.json`, f, "--ref"]).stdout.trim();
  const sum = sh("python3", ["-I", "tools/research/wp7/rtlat.py", "analyze", `${out}/stim.json`, f]).stdout.trim();
  const line = `${label} ${c}: load ${ping.load} peak ${ping.peak} late ${ping.xrun} | with reference: ${ref} | unlocked: ${sum}`;
  console.log(line); appendFileSync(`${out}/${label}-rt.txt`, line + "\n");
}
process.exit(0);
