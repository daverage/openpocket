#!/usr/bin/env node
// Read-only: every slot's preset (Editor.slotGet) to a JSON file.   node tools/research/iolat/backup.mjs OUT.json
import { writeFileSync } from "node:fs";
import { Editor } from "../../../docs/pxedit.js";
import { nodeMidiAccess } from "../../midi-node.mjs";
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
const info = await ed.connect();
if (!info) { console.error("no pedal"); process.exit(2); }
const slots = await ed.list(), out = { info, slots, presets: [] };
for (let s = 0; s < slots.length; s++) { try { out.presets[s] = await ed.slotGet(s); } catch (e) { out.presets[s] = { error: String(e.message || e) }; } }
writeFileSync(process.argv[2], JSON.stringify(out, null, 1));
console.log(`${slots.length} slots, ${out.presets.filter((p) => p && !p.error).length} read -> ${process.argv[2]}`);
process.exit(0);
