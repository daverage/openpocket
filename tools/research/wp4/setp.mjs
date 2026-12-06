// RAM only (never saves): select a slot (1-based) and apply Editor.set(block, what, k, v) quadruples.   node tools/research/wp4/setp.mjs SLOT [block what k v]...
import { Editor } from "../../../docs/pxedit.js";
import { nodeMidiAccess } from "../../midi-node.mjs";
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
if (!(await ed.connect())) { console.error("no pedal"); process.exit(2); }
const a = process.argv.slice(2).map(Number);
await ed.select(a[0] - 1);
for (let i = 1; i + 3 < a.length + 0; i += 4) console.log("set", a.slice(i, i + 4).join(" "), "->", await ed.set(a[i], a[i + 1], a[i + 2], a[i + 3]));
ed.close(); process.exit(0);
