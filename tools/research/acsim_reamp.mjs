// SPDX-License-Identifier: GPL-3.0-only
// Re-amp a DI through SFX ACOUSTIC SIM alone (everything else off, Valve off) at chosen settings, through NUX output/input 1.
// Usage: node tools/research/acsim_reamp.mjs [--di FILE] [--output DIRECTORY] [--set "BLEND,MODEL,BODY,TOP,LEVEL"]...
// Without --set: dry, then BLEND 100, 50, 0 on DREAD at defaults. Restores the original slot afterwards (the preset is never saved).
import { execFile } from "node:child_process";
import { mkdir, mkdtemp } from "node:fs/promises";
import { join, resolve } from "node:path";
import { setTimeout as sleep } from "node:timers/promises";
import { fileURLToPath } from "node:url";
import { parseArgs, promisify } from "node:util";

import { C, Editor, clonePreset } from "../../docs/pxedit.js";
import { nodeMidiAccess } from "../midi-node.mjs";

const root = fileURLToPath(new URL("../../", import.meta.url));
const recorder = fileURLToPath(new URL("./reamp/playrec.py", import.meta.url));
const run = promisify(execFile);

async function main() {
  const { values } = parseArgs({ options: {
    di: { type: "string", default: join(root, "My Audio", "DI-3.wav") },
    output: { type: "string", default: join(root, "My Audio", "acsim-reamp") },
    set: { type: "string", multiple: true },
    python: { type: "string", default: "python3" },
  } });
  const sets = (values.set?.length ? values.set : ["dry", "100,0,50,50,50", "50,0,50,50,50", "0,0,50,50,50"])
    .map((s) => (s === "dry" ? null : s.split(",").map(Number)));

  const audioArgs = [recorder, "--rate", "48000", resolve(values.di)];
  await run(values.python, [...audioArgs, "--check"]);
  const midi = await import("@julusian/midi").then((m) => m.default || m);
  const access = nodeMidiAccess(midi);
  const editor = new Editor(access);
  let original, changed = false;
  try {
    const info = await editor.connect();
    if (!info) throw new Error("No OpenPocket pedal answered over MIDI.");
    const { blocks } = await editor.catalog();
    const sfx = blocks.findIndex((b) => b.label === "SFX");
    const type = sfx < 0 ? -1 : blocks[sfx].types.findIndex((t) => t.name === "ACOUSTIC SIM");
    if (type < 0) throw new Error("The pedal has no SFX ACOUSTIC SIM.");
    original = await editor.state();
    if (original.dirty) throw new Error("Save or discard the pedal's unsaved preset edits before recording.");
    if ((await editor.request(C.PING))[1] & 1) throw new Error("Turn off the pedal's global bypass before recording.");

    const preset = clonePreset(original.preset);
    preset.name = "ACSIM REAMP"; preset.on.fill(0); preset.valveOn = false; preset.patchVolume = 50;
    preset.type[sfx] = type;
    const parent = resolve(values.output);
    await mkdir(parent, { recursive: true });
    const directory = await mkdtemp(join(parent, new Date().toISOString().slice(0, 10) + "-"));
    console.log(`OpenPocket ${info.version} → ${directory}`);

    for (const [index, p] of sets.entries()) {
      preset.on[sfx] = p ? 1 : 0;
      if (p) preset.p[sfx] = [...p];
      changed = true;
      if (await editor.put(preset, true)) throw new Error("The pedal rejected the temporary preset.");
      await sleep(1500);
      const { preset: active } = await editor.state();
      if (active.valveOn || active.on.some((on, b) => on !== preset.on[b]) || (p && (active.type[sfx] !== type
          || p.some((v, k) => active.p[sfx][k] !== v)))) {
        throw new Error("The pedal did not apply the requested settings: " + JSON.stringify(active.p[sfx]));
      }
      const name = p ? `blend${p[0]}-model${p[1]}-body${p[2]}-top${p[3]}-level${p[4]}` : "dry";
      const file = join(directory, `${String(index).padStart(2, "0")}-${name}.wav`);
      const { stdout } = await run(values.python, [...audioArgs, file]);
      console.log(`${name} — ${stdout.trim()}`);
    }
  } finally {
    if (changed && original && await editor.select(original.slot)) console.error("Could not restore the original pedal slot.");
    editor.close(); access.close();
  }
}

main().catch((error) => { console.error(error.stderr?.trim() || error.message); process.exitCode = 1; });
