// SPDX-License-Identifier: GPL-3.0-only
// research/io-latency: preset switching storm, an idempotent save, then PING (late blocks, extras).  node stress.mjs SLOTS...
import { Editor, C } from "../../../docs/pxedit.js";
import { parsePing } from "../../dsp.mjs";
import { nodeMidiAccess } from "../../midi-node.mjs";
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi)); await ed.connect();
const slots = process.argv.slice(2).map((s) => Number(s) - 1);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const p0 = parsePing(await ed.request(C.PING));
for (let i = 0; i < 80; i++) { await ed.select(slots[i % slots.length]); await sleep(60 + (i % 5) * 40); }
const p1 = parsePing(await ed.request(C.PING));
await ed.select(slots[0]); await sleep(300);
const t0 = Date.now(); await ed.save(slots[0]); const tsave = Date.now() - t0;
await sleep(1500);
const p2 = parsePing(await ed.request(C.PING));
console.log(JSON.stringify({ before: p0, afterStorm: p1, afterSave: p2, saveMs: tsave }));
ed.close(); process.exit(0);
