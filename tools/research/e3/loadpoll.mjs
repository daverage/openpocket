#!/usr/bin/env node
// Plain PING load/peak/late poller (any image): the E3-off side of the overhead comparison.
//   node tools/research/e3/loadpoll.mjs LABEL --presets 28,8,18,2 --dwell 40 [--settle 5] [--poll 0.2]
// Per preset: mean and max of PING's load and peak (percent of the block time, 1 % steps), the block shares, late blocks. RAM-only preset selection.
import { appendFileSync, mkdirSync, writeFileSync } from "node:fs";
import { Editor, C } from "../../../docs/pxedit.js";
import { parsePing } from "../../dsp.mjs";
import { nodeMidiAccess } from "../../midi-node.mjs";
const a = process.argv.slice(2), label = a[0];
const opt = (k, d) => { const i = a.indexOf("--" + k); return i < 0 ? d : a[i + 1]; };
const dwell = Number(opt("dwell", 40)), settle = Number(opt("settle", 5)), poll = Number(opt("poll", 0.2));
const presets = opt("presets", "28,8,18,2").split(",").map((s) => s.trim());
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi)); const info = await ed.connect();
if (!info) { console.error("no pedal"); process.exit(2); }
const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));
const list = await ed.list();
mkdirSync("docs/research/wp2", { recursive: true });
const file = `docs/research/wp2/load-${label}-${new Date().toISOString().replace(/[:.]/g, "").slice(0, 15)}Z.log`; writeFileSync(file, "");
const out = [];
for (const w of presets) {
  const q = list[Number(w) - 1]; await ed.select(q.slot); await sleep(settle);
  const L = [], P = [], S = []; let late0 = null, late1 = null; const t0 = Date.now();
  while ((Date.now() - t0) / 1000 < dwell) {
    const p = parsePing(await ed.request(C.PING)); L.push(p.load); P.push(p.peak); S.push(p.prof?.join("/")); late0 ??= p.xrun; late1 = p.xrun;
    await sleep(poll);
  }
  const mean = (x) => Math.round((x.reduce((s, v) => s + v, 0) / x.length) * 100) / 100;
  const r = { slot: q.slot + 1, name: q.name, n: L.length, loadMean: mean(L), loadMax: Math.max(...L), peakMean: mean(P), peakMax: Math.max(...P), late: (late1 - late0 + 16384) % 16384, shares: S[S.length - 1], image: info.identity };
  out.push(r); appendFileSync(file, JSON.stringify(r) + "\n"); console.log(JSON.stringify(r));
}
ed.close(); process.exit(0);
