#!/usr/bin/env node
// READ ONLY. Decodes the register report of a build made with package-regdump (-DOP_REGDUMP=1) from PING.   node tools/research/iolat/regdump.mjs
import { Editor, C } from "../../../docs/pxedit.js";
import { parsePing } from "../../dsp.mjs";
import { nodeMidiAccess } from "../../midi-node.mjs";
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
if (!(await ed.connect())) { console.error("no pedal"); process.exit(2); }
const p = parsePing(await ed.request(C.PING));
const x = p.extra, V = x[0], c1d = x.slice(1, 5), R = x.slice(5);
if (R.length < 44) { console.error(`extras ${x.length}: this build has no register report`); process.exit(1); }
const h = (v, w = 2) => v.toString(16).toUpperCase().padStart(w, "0");
const w32 = (i) => (R[i] | (R[i + 1] * 16384) | (R[i + 2] * 268435456)) >>> 0;
const names = ["SYS_CLK_CON 0x10014", "CLK_MUX 0x1000C", "HSB/LSB_DIV 0x10008", "PLL1_CON0 0x119A8", "PLL1_CON1 0x119AC", "PLL0_CON0 0x119A0", "FLASH_DIV 0x40204", "C1_CON 0x1EEE004"];
console.log(`load ${p.load}%  secondCore ${p.secondCore}  c1diag branch/calls/count/echoes ${c1d.join("/")}`);
for (let i = 0; i < 10; i++) console.log(`P33 ANA_CON${i}  0x${h(R[i])}`);
console.log(`P33 PINR_CON(0x94) 0x${h(R[10])}   P33 RST_SRC(0x12) 0x${h(R[11])} (bit0 power-on, 1 VDDIO low, 2 watchdog, 3 VCM, 4 long press, 5 1.2 V, 6 soft)`);
names.forEach((n, i) => console.log(`${n.padEnd(22)} 0x${h(w32(12 + 3 * i), 8)}`));
const v = R.slice(36, 40);
console.log(`VDC14 level: boot ${v[0]} now ${v[2]} (1.25 V + 50 mV a level);  SYSVDD level: boot ${v[1]} now ${v[3]}`);
const t4 = R[40] + R[41] * 16384;
console.log(`timed loop: 1M iterations = ${t4} T4 ticks (24 MHz) = ${(t4 / 24000).toFixed(3)} ms; compare builds: loop time x clock is constant`);
console.log(`boot counter since RAM power loss: ${R[42]} (a power loss restarts it at 1); reset source read at boot 0x${h(R[43])}`);
const pll1 = w32(12 + 12), mult = (pll1 & 0xFFF) + 2;
console.log(`PLL1 multiplier field ${pll1 & 0xFFF} -> mult ${mult} -> ${(mult * 4 / 3).toFixed(0)} MHz if the system clock is PLL1 x 2/3 (cross-check with the timing probe)`);
process.exit(0);
