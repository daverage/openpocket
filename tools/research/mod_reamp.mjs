// SPDX-License-Identifier: GPL-3.0-only
import { execFile } from "node:child_process";
import { mkdir, mkdtemp, rename } from "node:fs/promises";
import { join, resolve } from "node:path";
import { setTimeout as sleep } from "node:timers/promises";
import { fileURLToPath } from "node:url";
import { parseArgs, promisify } from "node:util";

import { C, Editor, clonePreset } from "../../docs/pxedit.js";
import { parsePing } from "../dsp.mjs";
import { nodeMidiAccess } from "../midi-node.mjs";

const root = fileURLToPath(new URL("../../", import.meta.url));
const recorder = fileURLToPath(new URL("./reamp/playrec.py", import.meta.url));
const run = promisify(execFile);

async function main() {
  const { values } = parseArgs({ options: {
    di: { type: "string", default: join(root, "My Audio", "Di.wav") },
    output: { type: "string", default: join(root, "My Audio", "modulation-reamp") },
    effect: { type: "string", multiple: true },
    python: { type: "string", default: "python3" },
    help: { type: "boolean" },
  } });
  if (values.help) {
    console.log("Usage: node tools/research/mod_reamp.mjs [--di FILE] [--output DIRECTORY] [--effect NAME] [--python COMMAND]");
    console.log("Records dry and all MOD defaults through NUX output/input 1 at 48 kHz. Repeat --effect to select models.");
    console.log("Each run gets its own folder. Requires OpenPocket with an unedited preset and bypass off.");
    return;
  }

  const audioArgs = [recorder, "--rate", "48000", resolve(values.di)];
  await run(values.python, [...audioArgs, "--check"]);
  const midi = await import("@julusian/midi").then((m) => m.default || m, () => {
    throw new Error("Install the MIDI dependency with npm ci --prefix tools.");
  });
  const access = nodeMidiAccess(midi);
  const editor = new Editor(access);
  const stop = new AbortController();
  const interrupt = () => stop.abort();
  process.on("SIGINT", interrupt);
  process.on("SIGTERM", interrupt);

  let original;
  let changed = false;
  try {
    const info = await editor.connect();
    if (!info) throw new Error("No OpenPocket pedal answered over MIDI.");
    if (info.proto < 10) throw new Error("The pedal firmware needs an update to run this capture.");
    const { blocks } = await editor.catalog();
    const mod = blocks.findIndex((block) => block.label === "MOD");
    if (mod < 0 || blocks[mod].types.length < 2) throw new Error("The pedal has no usable MOD catalogue.");

    original = await editor.state();
    if (original.dirty) throw new Error("Save or discard the pedal's unsaved preset edits before recording.");
    if ((await editor.request(C.PING))[1] & 1) throw new Error("Turn off the pedal's global bypass before recording.");

    const preset = clonePreset(original.preset);
    preset.name = "MOD REAMP";
    preset.on.fill(0);
    preset.valveOn = false;
    preset.patchVolume = 50;

    const effects = blocks[mod].types.map((effect, id) => ({ ...effect, id }));
    const priority = ["PHASE 90", "BIAS TREMOLO"];
    const ordered = [...priority.flatMap((name) => effects.filter((effect) => effect.name === name)),
      ...effects.filter((effect) => !priority.includes(effect.name))];

    const requested = (values.effect ?? []).map((name) => name.trim().toUpperCase());
    const unknown = requested.find((name) => !effects.some((effect) => effect.name === name));
    if (unknown !== undefined) throw new Error(`Unknown MOD effect: ${unknown}`);
    const selected = requested.length ? ordered.filter((effect) => requested.includes(effect.name)) : ordered;

    const parent = resolve(values.output);
    await mkdir(parent, { recursive: true });
    const directory = await mkdtemp(join(parent, new Date().toISOString().slice(0, 10) + "-"));
    console.log(`OpenPocket ${info.version} → ${directory}`);

    let dry;
    for (const [index, effect] of [null, ...selected].entries()) {
      stop.signal.throwIfAborted();
      preset.on[mod] = effect ? 1 : 0;
      // Changing the model through SET makes the pedal apply its own type defaults.
      if (effect) preset.type[mod] = (effect.id + 1) % effects.length;
      changed = true;
      if (await editor.put(preset, true)) throw new Error("The pedal rejected the temporary preset.");
      if (effect && await editor.setType(mod, effect.id) !== effect.id) {
        throw new Error(`The pedal rejected ${effect.name}.`);
      }
      await sleep(1500, undefined, { signal: stop.signal });
      const { preset: active } = await editor.state();
      if (active.valveOn || active.on.some((on, block) => on !== preset.on[block])
          || (effect && active.type[mod] !== effect.id)) {
        throw new Error("The pedal did not apply the requested effect isolation.");
      }

      const name = effect?.name ?? "DRY";
      const settings = effect?.params.map((param, k) => `${param.name}=${active.p[mod][k]}`).join(", ");
      const slug = name.toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/-$/, "");
      const file = join(directory, `${String(index).padStart(2, "0")}-${slug}.wav`);
      for (let attempt = 1; attempt <= 2; ++attempt) {
        stop.signal.throwIfAborted();
        const before = await editor.request(C.PING);
        if (before[1] & 5) throw new Error("The pedal is bypassed or has shed a block.");
        const args = [...audioArgs, "--validate-activity", ...(dry ? ["--reference", dry] : []), file];
        const result = await run(values.python, args, { signal: stop.signal }).catch((error) => {
          if (error.code !== 3) throw error;
          return { dropout: error.stderr.trim() };
        });
        const after = await editor.request(C.PING);
        const state = await editor.state();
        if (state.slot !== original.slot || JSON.stringify(state.preset) !== JSON.stringify(active)) {
          if (!result.dropout) await rename(file, file.replace(/\.wav$/, `.rejected-${attempt}.wav`));
          throw new Error(`${name}: pedal state changed during capture.`);
        }
        const start = parsePing(before), end = parsePing(after);
        const xruns = (end.xrun - start.xrun + 16384) % 16384;
        const clips = (end.clip - start.clip + 16384) % 16384;
        const diagnostics = `load ${start.load}→${end.load}%, xruns ${xruns}, clips ${clips}`;
        if (after[1] & 5) throw new Error(`${name}: the pedal entered bypass or shed a block. ${diagnostics}`);
        if (result.dropout || xruns || clips || result.stdout.includes("(clipped)")) {
          if (!result.dropout) await rename(file, file.replace(/\.wav$/, `.rejected-${attempt}.wav`));
          const message = `${name}: ${result.dropout || "capture reported a processing or clipping fault."} ${diagnostics}`;
          if (attempt === 2) throw new Error(message);
          console.error(`${message} Retrying once.`);
          continue;
        }
        console.log(`${name}${settings ? ` (${settings})` : ""} — ${result.stdout.trim()}, ${diagnostics}`);
        if (!effect) dry = file;
        break;
      }
    }
  } finally {
    try {
      if (changed) {
        if (await editor.select(original.slot)) throw new Error("Could not restore the original pedal slot.");
        if (original.scenes?.start) {
          if (await editor.scene(2, original.scenes.active) || await editor.scene(6, Number(original.scenes.mode))) {
            throw new Error("Could not restore the original pedal scene.");
          }
        }
      }
    } finally {
      process.off("SIGINT", interrupt);
      process.off("SIGTERM", interrupt);
      editor.close();
      access.close();
    }
  }
}

main().catch((error) => {
  console.error(error.stderr?.trim() || error.message);
  process.exitCode = 1;
});
