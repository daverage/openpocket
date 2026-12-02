// SPDX-License-Identifier: GPL-3.0-only
// Reamp through the pedal's USB audio (v102 prototype): switch reamp on, play a DI into the pedal, record wet + dry, switch off.
//   node tools/research/usb_reamp.mjs DI.wav OUT_PREFIX [--gain-db N] [--python CMD]
// The pedal's USB AUDIO setting must already be on (editor: USB audio, Turn on). Reamp is not stored: it is off after a power cycle.
import { execFile } from "node:child_process";
import { writeFileSync } from "node:fs";
import { resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs, promisify } from "node:util";
import { Editor } from "../../docs/pxedit.js";
import { nodeMidiAccess } from "../midi-node.mjs";
import { C } from "../../docs/pxedit.js";
import { parsePing } from "../dsp.mjs";

const run = promisify(execFile);
const recorder = fileURLToPath(new URL("./reamp/usb_reamp.py", import.meta.url));

const { values, positionals } = parseArgs({ allowPositionals: true, options: {
  "gain-db": { type: "string", default: "0" }, python: { type: "string", default: "python3" } } });
if (positionals.length !== 2) { console.log("Usage: node tools/research/usb_reamp.mjs DI.wav OUT_PREFIX [--gain-db N] [--python CMD]"); process.exit(2); }

const midi = await import("@julusian/midi").then((m) => m.default || m, () => { throw new Error("Install the MIDI dependency with npm ci --prefix tools."); });
const editor = new Editor(nodeMidiAccess(midi));
const info = await editor.connect();
if (!info) throw new Error("No OpenPocket pedal answered over MIDI.");
let st = await editor.usbAudio();
if (!st.on) throw new Error("USB AUDIO is off on the pedal: turn it on first (the pedal then re-connects).");
const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));
const loads = async (n) => { const v = []; for (let i = 0; i < n; i++) { v.push(parsePing(await editor.request(C.PING)).load); await sleep(0.5); } return v; };
const base = await loads(6);                                  // the DSP load with reamp off, nothing playing
st = await editor.usbAudio(true, { reamp: true });
if (!st.reamp) throw new Error("This firmware has no reamp mode.");
{   // the preset and the global high-pass the pedal is running, for tools/research/reamp/compare_render.py
  const p = (await editor.state()).preset, g = await editor.global();
  writeFileSync(resolve(positionals[1]) + "_preset.txt", [p.on.length, ...p.on, ...p.type, ...p.p.flat(), ...p.order,
    p.valveOn ? 1 : 0, p.valveDrive, p.valveLevel, p.patchVolume, g.hpf].join(" ") + "\n");
}
try {
  const during = []; let going = true;
  const poll = (async () => { await sleep(3); while (going) { during.push(parsePing(await editor.request(C.PING)).load); await sleep(1); } })();
  const { stdout } = await run(values.python, [recorder, "--gain-db", values["gain-db"], resolve(positionals[0]), resolve(positionals[1])]);
  going = false; await poll;
  console.log(stdout.trim());
  const avg = (v) => (v.reduce((a, b) => a + b, 0) / (v.length || 1)).toFixed(1);
  console.log(`DSP load %: reamp off ${avg(base)} (max ${Math.max(...base)}); reamp on, playing ${avg(during)} (max ${Math.max(0, ...during)}, ${during.length} readings)`);
  console.log("counts", JSON.stringify((await editor.usbAudio()).counts));
} catch (e) {
  console.error(e.stderr || e.message);
  process.exitCode = 1;
} finally {
  await editor.usbAudio(true);          // reamp off, USB audio stays on
  process.exit(process.exitCode ?? 0);  // (the MIDI port would keep node alive)
}
