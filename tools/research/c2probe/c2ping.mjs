// Read-only: is the second core on? (PING of the production protocol.)  node tools/research/c2probe/c2ping.mjs
import { C, Editor } from "../../../docs/pxedit.js";
import { parsePing } from "../../dsp.mjs";
const midi = await import("@julusian/midi").then((m) => m.default || m);
const access = (await import("../../midi-node.mjs")).nodeMidiAccess(midi);
const ed = new Editor(access);
const info = await ed.connect();
if (!info) { console.log("no pedal"); process.exit(2); }
const p = parsePing(await ed.request(C.PING));
console.log(`${info.identity} ${info.version}: second core ${p.secondCore ? "ON" : "OFF"}, load ${p.load}%, xrun ${p.xrun}`);
process.exit(p.secondCore ? 0 : 1);
