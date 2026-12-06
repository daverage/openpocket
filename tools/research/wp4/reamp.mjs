#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-only
// WP4 hardware runs: the computer's USB playback becomes the pedal's input (reamp) so the same guitar loops drive every image. RAM only: the
// stored USB AUDIO setting is not changed (it stays on, as it was), reamp is not stored and ends at the next boot of the pedal.
//   node tools/research/wp4/reamp.mjs on|off|status
import { Editor } from "../../../docs/pxedit.js";
import { nodeMidiAccess } from "../../midi-node.mjs";
const midi = (await import("@julusian/midi")).default;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
let ed = new Editor(nodeMidiAccess(midi));
if (!(await ed.connect())) { console.error("no pedal"); process.exit(2); }
const cmd = process.argv[2] || "status";
const before = await ed.usbAudio();
if (!before.on) { console.error("USB audio is off on this pedal: not changing the stored setting"); process.exit(3); }
if (cmd === "on" || cmd === "off") {
  const r = await ed.usbAudio(true, { reamp: cmd === "on" });
  console.log(JSON.stringify({ requested: cmd, rc: r.rc, reamp: r.reamp }));
  try { ed.close(); } catch {}
  await sleep(5000);
  ed = new Editor(nodeMidiAccess(midi));
  if (!(await ed.connect())) { console.error("pedal did not come back"); process.exit(2); }
}
const after = await ed.usbAudio();
console.log(JSON.stringify({ on: after.on, reamp: after.reamp, recording: after.recording, playing: after.playing, sounding: after.sounding }));
ed.close(); process.exit(0);
