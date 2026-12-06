// Read-only: pedal identity, current slot, global settings, USB audio setting (no counters), the 52 slot names + a hash of all slots' presets.
//   node tools/research/wp4/state.mjs OUT.json
import { writeFileSync } from "node:fs";
import { createHash } from "node:crypto";
import { Editor } from "../../../docs/pxedit.js";
import { nodeMidiAccess } from "../../midi-node.mjs";
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
const info = await ed.connect();
if (!info) { console.error("no pedal"); process.exit(2); }
const st = await ed.state(), g = await ed.global(), ua = await ed.usbAudio();
const slots = await ed.list(), h = createHash("sha256");
for (let s = 0; s < slots.length; s++) h.update(JSON.stringify(await ed.slotGet(s)));
const out = { info, slot: st.slot, global: g, usbAudioOn: ua.on, reamp: ua.reamp, nslots: slots.length, slotNames: slots, presetsSha256: h.digest("hex") };
writeFileSync(process.argv[2], JSON.stringify(out, null, 1));
console.log(`${info.identity} slot ${st.slot} global ${JSON.stringify(g)} usbAudio ${ua.on} slots ${slots.length} presets ${out.presetsSha256.slice(0, 16)} -> ${process.argv[2]}`);
process.exit(0);
