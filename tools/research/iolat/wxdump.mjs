#!/usr/bin/env node
// READ ONLY. Decodes the reset-source log (OP_RSTCLR builds) and the exception record (OP_WDTEXC builds) from PING.   node tools/research/iolat/wxdump.mjs
// Extras layout: R[0..43] register report (regdump.mjs), then OP_RSTCLR block (25 figures), then OP_WDTEXC block (37 figures: page, 12 words x 3 figures).
import { Editor, C } from "../../../docs/pxedit.js";
import { parsePing } from "../../dsp.mjs";
import { nodeMidiAccess } from "../../midi-node.mjs";
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
if (!(await ed.connect())) { console.error("no pedal"); process.exit(2); }
const h = (v, w = 2) => (v >>> 0).toString(16).toUpperCase().padStart(w, "0");
const ping = async () => { const x = parsePing(await ed.request(C.PING)).extra; return x.slice(5); };
let R = await ping();
const len = R.length;
const hasRs = len === 69 || len === 106, hasWx = len === 81 || len === 106;
if (!hasRs && !hasWx) { console.error(`extras length ${len}: not an OP_RSTCLR (69) / OP_WDTEXC (81) / both (106) build`); process.exit(1); }
const SRC = ["power-on", "VDDIO low", "watchdog", "VCM", "long press", "1.2 V", "soft"];
const src = (v) => { const s = SRC.filter((_, i) => v & (1 << i)); return s.length ? s.join("+") : "none"; };
let off = 44;
if (hasRs) {
  const n = R[off]; console.log(`reset log: ${n} boot(s) since RAM power loss (first 4 kept)`);
  for (let i = 0; i < Math.min(n, 4); i++) {
    const b = off + 1 + 6 * i, sys = (R[b + 4] | (R[b + 5] * 16384)) >>> 0;
    console.log(`  boot ${i + 1}: P33 RST_SRC before 0x${h(R[b])} (${src(R[b])}) after clear 0x${h(R[b + 1])} | PMU_CON1 0x${h(R[b + 2])} -> 0x${h(R[b + 3])} | SYS reset reg 0x${h(sys, 8)}`);
  }
  off += 25;
}
if (hasWx) {
  const pages = new Map(); let cur = R;
  for (let t = 0; t < 40 && pages.size < 5; t++) {
    const base = 44 + (hasRs ? 25 : 0), pg = cur[base];
    if (pg < 5) pages.set(pg, cur.slice(base + 1, base + 37));
    cur = await ping();
  }
  if (pages.size < 5) { console.error(`only got pages ${[...pages.keys()]}`); process.exit(1); }
  const w = [];
  for (let p = 0; p < 5; p++) { const f = pages.get(p); for (let i = 0; i < 12; i++) w.push(((f[3 * i] | (f[3 * i + 1] * 16384) | (f[3 * i + 2] * 268435456)) >>> 0)); }
  const X = (i) => "0x" + h(w[i], 8);
  if (!w[0]) { console.log("exception record: empty (no capture since last power loss)"); }
  else {
    console.log(`exception record: ${w[0]} capture(s) since power loss; boot seq ${w[54]}; test mode ${w[55]}`);
    console.log(`  cpu ${w[1]} vec ${X(2)}  pc ${X(3)} rete ${X(4)} retx ${X(5)} rets ${X(6)}`);
    console.log(`  sp ${X(7)} usp ${X(8)} ssp ${X(9)} psr ${X(10)} icfg ${X(11)}`);
    console.log(`  emu0 ${X(12)} emu1 ${X(13)} dbg ${X(14)}  etm pc ${[15, 16, 17, 18].map(X).join(" ")}`);
    console.log(`  mailbox req ${w[19]} done ${w[20]} rej ${w[21]} misread ${w[22]} jobs ${w[23]} ready ${w[24]} fn ${X(25)} arg ${X(26)}`);
    console.log(`  a_blocks ${w[27]} loops ${w[28]} stage ${w[29]} load ${w[30]} uptime ${w[31]} ms  t4 ${w[32]}`);
    console.log(`  clock SYS_CON ${X(33)} PLL1_CON1 ${X(34)} HSB ${X(35)}  supplies vdc ${w[36] & 255} sys ${(w[36] >> 8) & 255} rst ${(w[36] >> 16) & 255}`);
    console.log(`  cpu1 on ${w[37] & 255} faults ${w[37] >> 8}`);
    console.log("  r0-r15 " + Array.from({ length: 16 }, (_, i) => X(38 + i)).join(" "));
  }
}
process.exit(0);
