#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-only
// Stage 1 latency rig helper (research/io-latency). RAM only, never saves.
//   node tools/research/iolat/chain.mjs empty SLOT   select SLOT (from 1) and switch every block off (empty active chain)
//   node tools/research/iolat/chain.mjs select SLOT  select SLOT again (restores the saved preset)
//   node tools/research/iolat/chain.mjs ping         print load / peak / late blocks
import { Editor } from "../../../docs/pxedit.js";
import { parsePing } from "../../dsp.mjs";
import { C } from "../../../docs/pxedit.js";
import { nodeMidiAccess } from "../../midi-node.mjs";
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
const info = await ed.connect();
if (!info) { console.error("no pedal"); process.exit(2); }
const [cmd, arg] = process.argv.slice(2);
if (cmd === "empty" || cmd === "select") {
  await ed.select(Number(arg) - 1);
  await new Promise((r) => setTimeout(r, 800));
  if (cmd === "empty") {
    for (let b = 0; b < info.nblk; b++) { try { await ed.setOn(b, false); } catch (e) { console.error("block", b, e.message); } }
    if (ed.hasValve) { try { await ed.setOn(10, false); } catch (_) {} }
  }
}
await new Promise((r) => setTimeout(r, 1500));
const p = parsePing(await ed.request(C.PING));
console.log(JSON.stringify(p));
ed.close();
process.exit(0);
