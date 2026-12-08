#!/usr/bin/env node
// WP10 hardware: DOWN TUNE or PRO PITCH SHIFT in the RAM copy of a slot (never saved; selecting the slot again restores it). Needs an image built with -DPX_DROPTUNE -DPX_PROPITCH.
//   node tools/research/wp10/wp10set.mjs SLOT droptune|propitch [SHIFT_KNOB [FINE [MIX]]]     SLOT 1-based as setp.mjs; knobs 0..100 (droptune: 17 = -2 st, 100 = -12; propitch: 100 = +12, 50 = 0, 0 = -12)
import { Editor } from "../../../docs/pxedit.js";
import { nodeMidiAccess } from "../../midi-node.mjs";
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
const info = await ed.connect();
if (!info) { console.error("no pedal"); process.exit(2); }
const [slot, which] = [Number(process.argv[2]), process.argv[3]];
const TYPE = { droptune: 10, propitch: 11 }[which];
if (!TYPE) { console.error("droptune or propitch"); process.exit(2); }
const dflt = which === "droptune" ? [17, 50, 100] : [100, 50, 100];
const vals = [0, 1, 2].map((k) => Number(process.argv[4 + k] ?? dflt[k]));
const PITCH = 2;
await ed.select(slot - 1);
await ed.setType(PITCH, TYPE); await ed.setOn(PITCH, true);
for (let k = 0; k < 3; k++) await ed.setParam(PITCH, k, vals[k]);
console.log(`slot ${slot}: PITCH = ${which} (type ${TYPE}) SHIFT ${vals[0]} FINE ${vals[1]} MIX ${vals[2]} (RAM only)`);
ed.close(); process.exit(0);
