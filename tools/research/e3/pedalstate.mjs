#!/usr/bin/env node
// Read-only: the pedal's current slot, global settings and USB audio setting (reamp flag included) to a JSON file.   node tools/research/e3/pedalstate.mjs OUT.json
import { writeFileSync } from "node:fs";
import { Editor } from "../../../docs/pxedit.js";
import { nodeMidiAccess } from "../../midi-node.mjs";
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
const info = await ed.connect();
if (!info) { console.error("no pedal"); process.exit(2); }
const out = { info, slot: (await ed.state()).slot, global: await ed.global(), usbAudio: await ed.usbAudio() };   // global() with no argument only reads
writeFileSync(process.argv[2], JSON.stringify(out, null, 1));
console.log(JSON.stringify({ identity: info.identity, slot: out.slot, global: out.global, usbOn: out.usbAudio.on, reamp: out.usbAudio.reamp }));
process.exit(0);
