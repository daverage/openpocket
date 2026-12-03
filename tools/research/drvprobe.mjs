import { C, Editor } from "../../docs/pxedit.js";
import { parsePing } from "../dsp.mjs";
const midi = await import("@julusian/midi").then((m) => m.default || m);
const access = (await import("../midi-node.mjs")).nodeMidiAccess(midi);
const ed = new Editor(access); await ed.connect(); const cat = await ed.catalog();
const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));
const list = await ed.list(); const was = (await ed.state()).slot;
const zs = list.find((p) => p.name.includes("Ziggy"));
const D = cat.blocks.findIndex((b) => /DRIVE|DRV/i.test(b.label));
async function read(tag) {
  await sleep(3); let load = [], drv = [];
  for (let i = 0; i < 6; i++) { const p = parsePing(await ed.request(C.PING)); load.push(p.load); drv.push(p.profAll[D]); await sleep(0.5); }
  const a = (x) => (x.reduce((s, v) => s + v, 0) / x.length).toFixed(1);
  console.log(`${tag.padEnd(34)} load ${a(load)}%  DRIVE block ${a(drv)}%`);
}
try {
  await ed.select(zs.slot); await sleep(1.5);
  const st = (await ed.state()).preset; console.log("drive block", D, cat.blocks[D].label, "type", cat.blocks[D].types[st.type[D]].name, "on", st.on[D], "params", st.p[D].join(","));
  await read("Ziggy as stored");
  await ed.setOn(D, false); await read("DRIVE block off");
  await ed.setOn(D, true);
  await ed.setParam(D, 0, 0); await ed.setParam(D, 1, 0); await read("DOWN=0 UP=0 (octave bank idle)");
  await ed.setParam(D, 2, 0); await read("  + FUZZ=0");
  await ed.setParam(D, 2, 100); await read("  + FUZZ=100");
} finally { await ed.select(was).catch(() => {}); ed.close(); access.close?.(); console.log("restored slot", was + 1); }
