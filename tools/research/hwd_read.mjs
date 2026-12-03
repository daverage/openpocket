// SPDX-License-Identifier: GPL-3.0-only
// Reads the hardware-math diagnostic results (firmware/hwmath_diag.h, test channel hwmath-diag) from a connected pedal over USB MIDI.
// Read only: it sends the editor protocol's DIAG request, one page (16 lines) at a time, until a page is empty.
//   node tools/research/hwd_read.mjs [--out FILE]
import { writeFileSync } from "node:fs";
import { C, Editor } from "../../docs/pxedit.js";

const midi = await import("@julusian/midi").then((m) => m.default || m, () => null);
if (!midi) { console.error("the MIDI library is not installed: run `npm ci --prefix tools` once"); process.exit(2); }
const access = (await import("../midi-node.mjs")).nodeMidiAccess(midi);
const ed = new Editor(access);
const info = await ed.connect();
if (!info) { console.error("no OpenPocket firmware answered (is the pedal in update mode, or still starting?)"); process.exit(3); }
console.error(`pedal: ${info.identity} v${info.version}`);
const lines = [];
for (let page = 0; page < 8; page++) {
  const r = await ed.request(C.DIAG, [page], 1500).catch((e) => { console.error(`DIAG page ${page}: ${e.message}`); return null; });
  if (!r) break;
  const n = r[0]; let pos = 1, got = 0;
  for (let i = 0; i < n; i++) {
    let s = ""; while (pos < r.length && r[pos] !== 0) s += String.fromCharCode(r[pos++]); pos++;
    if (s) { lines.push(s); got++; }
  }
  if (!got) break;
}
ed.close();
const text = lines.join("\n");
console.log(text);
const i = process.argv.indexOf("--out");
if (i > 0) writeFileSync(process.argv[i + 1], text + "\n");
process.exit(lines.length ? 0 : 1);
