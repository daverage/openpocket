// SPDX-License-Identifier: GPL-3.0-only
// Back up every preset slot of the connected pedal over USB MIDI, in the editor's "back up all" file format (Import in the editor restores it).
//   node tools/research/preset_backup.mjs [FILE]    (default: My Audio/preset-backups/openpocket-presets-<date>-<time>.json)
// Read only: nothing on the pedal changes.
import { mkdir, writeFile } from "node:fs/promises";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

import { Editor, presetToJSON, filePresets } from "../../docs/pxedit.js";
import { nodeMidiAccess } from "../midi-node.mjs";

const root = fileURLToPath(new URL("../../", import.meta.url));
const stamp = new Date().toISOString().slice(0, 16).replace(/[:T]/g, "-");
const file = resolve(process.argv[2] || join(root, "My Audio", "preset-backups", `openpocket-presets-${stamp}.json`));
const midi = await import("@julusian/midi").then((m) => m.default || m);
const access = nodeMidiAccess(midi);
const editor = new Editor(access);
try {
  const info = await editor.connect();
  if (!info) throw new Error("No OpenPocket pedal answered over MIDI.");
  const cat = await editor.catalog();
  const slots = await editor.list();
  const all = [];
  for (const s of slots) { const g = await editor.slotGet(s.slot); all.push({ ...presetToJSON(g.preset, cat, s.slot), factory: !g.saved }); }
  await mkdir(dirname(file), { recursive: true });
  await writeFile(file, JSON.stringify(filePresets(all), null, 1), { flag: "wx" });
  console.log(`OpenPocket ${info.version}: ${all.length} slots (${all.filter((p) => !p.factory).length} saved by you) → ${file}`);
} catch (error) { console.error(error.message); process.exitCode = 1; }
finally { editor.close(); access.close(); }
