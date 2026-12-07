#!/usr/bin/env node
// WP9 hardware: LOWEST OCTAVE HQ in the RAM copy of a slot (never saved; selecting a slot again restores it).
//   node tools/research/wp9/lowset.mjs SLOT RANGE [solo]      SLOT 1-based as setp.mjs; RANGE 0 (FULL) .. 100; solo: every other block off (a bare LOWEST OCTAVE HQ)
// DRY 0, OCT -1 100, OCT +1 0, RANGE as given, the last parameter 0: the wet-only setting of tools/research/pitch_qa.c lowest_hq.
import { Editor } from "../../../docs/pxedit.js";
import { nodeMidiAccess } from "../../midi-node.mjs";
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
const info = await ed.connect();
if (!info) { console.error("no pedal"); process.exit(2); }
const [slot, range, solo] = [Number(process.argv[2]), Number(process.argv[3] ?? 0), process.argv[4] === "solo"];
await ed.select(slot - 1);
const PITCH = 2, LOWEST = 5;
if (solo) for (let b = 0; b < info.nblk; b++) if (b !== PITCH) await ed.setOn(b, false);
await ed.setType(PITCH, LOWEST); await ed.setOn(PITCH, true);
const vals = [0, 100, 0, range, 0];
for (let k = 0; k < 5; k++) await ed.setParam(PITCH, k, vals[k]);
console.log(`slot ${slot}: PITCH = LOWEST OCTAVE HQ, DRY 0 OCT-1 100 +1 0 RANGE ${range}${solo ? ", all other blocks off" : ""} (RAM only)`);
ed.close(); process.exit(0);
