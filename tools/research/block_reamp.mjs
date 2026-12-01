// SPDX-License-Identifier: GPL-3.0-only
// Re-amp a DI through one block alone (everything else off, Valve off) through NUX output/input 1 at 48 kHz, reading the DSP load
// (PING: load, peak, late blocks, overload bypass) while each take plays. The preset is never saved; the original slot is selected again.
//   node tools/research/block_reamp.mjs --block PIT --type "POG OCTAVE HQ" --take "pog+1:DRY=0,OCT -1=0,OCT +1=100" [--take ...] [--di FILE]
// A take written "dry" records with the block off.
import { execFile } from "node:child_process";
import { mkdir, mkdtemp } from "node:fs/promises";
import { join, resolve } from "node:path";
import { setTimeout as sleep } from "node:timers/promises";
import { fileURLToPath } from "node:url";
import { parseArgs, promisify } from "node:util";

import { C, Editor, clonePreset } from "../../docs/pxedit.js";
import { nodeMidiAccess } from "../midi-node.mjs";
import { parsePing } from "../dsp.mjs";

const root = fileURLToPath(new URL("../../", import.meta.url));
const recorder = fileURLToPath(new URL("./reamp/playrec.py", import.meta.url));
const run = promisify(execFile);

async function main() {
  const { values } = parseArgs({ options: {
    di: { type: "string", default: join(root, "My Audio", "DI-3.wav") },
    output: { type: "string", default: join(root, "My Audio", "block-reamp") },
    block: { type: "string" }, type: { type: "string" },
    take: { type: "string", multiple: true },
    python: { type: "string", default: "python3" },
    "drop-edits": { type: "boolean" },
  } });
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
    const blk = blocks.findIndex((b) => b.label === values.block);
    if (blk < 0) throw new Error(`No block ${values.block}: ${blocks.map((b) => b.label).join(" ")}`);
    const type = blocks[blk].types.findIndex((t) => t.name === values.type);
    if (type < 0) throw new Error(`No type ${values.type}: ${blocks[blk].types.map((t) => t.name).join(", ")}`);
    const names = blocks[blk].types[type].params.map((p) => p.name);
    original = await editor.state();
    if (original.dirty && !values["drop-edits"]) throw new Error("Save or discard the pedal's unsaved preset edits before recording.");
    if ((await editor.request(C.PING))[1] & 1) throw new Error("Turn off the pedal's global bypass before recording.");

    const base = clonePreset(original.preset);
    base.name = "REAMP"; base.on.fill(0); base.valveOn = false; base.patchVolume = 50;
    // type defaults: select the type through SET once, read back what the pedal applied
    base.on[blk] = 1; base.type[blk] = (type + 1) % blocks[blk].types.length;
    changed = true;
    if (await editor.put(base, true)) throw new Error("The pedal rejected the temporary preset.");
    if (await editor.setType(blk, type) !== type) throw new Error("The pedal rejected the type.");
    await sleep(500);
    const defaults = [...(await editor.state()).preset.p[blk]];

    const parent = resolve(values.output);
    await mkdir(parent, { recursive: true });
    const directory = await mkdtemp(join(parent, new Date().toISOString().slice(0, 10) + "-"));
    console.log(`OpenPocket ${info.version} → ${directory}`);
    for (const [index, take] of (values.take ?? []).entries()) {
      const [label, spec = ""] = take.split(":");
      const preset = clonePreset(base);
      preset.on[blk] = label === "dry" ? 0 : 1; preset.type[blk] = type; preset.p[blk] = [...defaults];
      for (const kv of spec.split(",").filter(Boolean)) {
        const [k, v] = kv.split("="); const i = names.indexOf(k.trim());
        if (i < 0) throw new Error(`No param ${k}: ${names.join(", ")}`);
        preset.p[blk][i] = Number(v);
      }
      if (await editor.put(preset, true)) throw new Error("The pedal rejected the temporary preset.");
      await sleep(1500);
      const { preset: active } = await editor.state();
      if (active.valveOn || active.on.some((on, b) => on !== preset.on[b]) || (preset.on[blk] && (active.type[blk] !== type
          || preset.p[blk].some((v, k) => active.p[blk][k] !== v)))) throw new Error("The pedal did not apply the settings.");
      const file = join(directory, `${String(index).padStart(2, "0")}-${label.replace(/[^a-z0-9+-]+/gi, "_")}.wav`);
      const rec = run(values.python, [...audioArgs, file]);
      const a = parsePing(await editor.request(C.PING)); let b = a, peak = a.load, bypass = !!a.bypass;
      let done = false; rec.finally(() => { done = true; });
      while (!done) { await sleep(500); b = parsePing(await editor.request(C.PING)); peak = Math.max(peak, b.load); bypass ||= !!b.bypass; }
      const { stdout } = await rec;
      const late = b.xrun === undefined ? "?" : (b.xrun - a.xrun + 16384) % 16384;
      const set = preset.on[blk] ? names.map((n, k) => `${n}=${preset.p[blk][k]}`).join(", ") : "off";
      console.log(`${label} (${set}) — ${stdout.trim()}; load ${b.load}% peak ${b.peak ?? peak}% late ${late} bypass ${bypass ? "YES" : "no"}`);
    }
  } finally {
    if (changed && original && await editor.select(original.slot)) console.error("Could not restore the original pedal slot.");
    editor.close(); access.close();
  }
}

main().catch((error) => { console.error(error.stderr?.trim() || error.message); process.exitCode = 1; });
