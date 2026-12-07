// WP6 research: the clock selection of an OP_CLKSEL image (command 34, firmware/openpocket.c ck_cmd).
//   node tools/research/wp6/clocksel.mjs status | select 372 | clear [--json]   |   peek [all | 0..10] [--hex]
// peek reads (never writes) the sectors 0xE5000 + 4 KiB x n, n = 0..10 (0xEF000 is n = 10), to see what a sector holds before the log uses it.
// status reads only; select appends one SELECT record to the log sector; clear erases that sector (stock clock again).
import { Editor } from "../../../docs/pxedit.js";
import { nodeMidiAccess } from "../../midi-node.mjs";
const NOTE = ["none", "ATTEMPT", "HOLD", "BAD", "LATE", "SUPPLY", "FULL"];
const WR = { 0: "-", 2: "ATTEMPT", 4: "HOLD", 5: "BAD" };
const args = process.argv.slice(2).filter((a) => a !== "--json"), json = process.argv.includes("--json");
const [op, arg] = args;
if (!["status", "select", "clear", "peek"].includes(op) || (op === "select" && !(Number(arg) >= 300 && Number(arg) <= 500))) {
  console.error("usage: clocksel.mjs status | select <MHz> | clear [--json] | peek [all|0..10] [--hex]"); process.exit(64);
}
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi));
const info = await ed.connect();
if (!info) { console.error("no pedal"); process.exit(2); }
if (op === "peek") {
  const secs = arg === undefined || arg === "all" ? [...Array(11).keys()] : [Number(arg)], hex = process.argv.includes("--hex");
  for (const sec of secs) {
    const d = new Uint8Array(4096);
    for (let blk = 0; blk < 64; blk++) {
      const r = await ed.request(34, [3, blk, sec]);
      if (r[0]) { console.error(`peek ${sec} block ${blk}: rc ${r[0]}`); process.exit(1); }
      for (let i = 0; i < 64; i++) d[blk * 64 + i] = (r[1 + 2 * i] << 4) | r[2 + 2 * i];
    }
    const cnt = (v) => d.reduce((n, x) => n + (x === v), 0), addr = 0xE5000 + sec * 0x1000;
    console.log(`sector ${sec} 0x${addr.toString(16)}: FF ${cnt(0xFF)}/4096, 00 ${cnt(0)}, first 0xF00 bytes FF ${d.slice(0, 0xF00).reduce((n, x) => n + (x === 0xFF), 0)}/3840, first 32: ${Buffer.from(d.slice(0, 32)).toString("hex")}`);
    if (hex) for (let o = 0; o < 4096; o += 32) console.log(`  ${(addr + o).toString(16)}: ${Buffer.from(d.slice(o, o + 32)).toString("hex")}`);
  }
  process.exit(0);
}
// the multiplier is MHz / 1.333 (372 MHz = mult 279, 360 MHz = mult 270): the firmware's own table decides which are allowed
const mult = op === "select" ? Math.round(Number(arg) * 0.75) : 0;
let r;
try { r = await ed.request(34, op === "status" ? [0, 0, 0] : op === "select" ? [1, mult >> 7, mult & 0x7F] : [2, 0, 0]); }
catch (e) { console.error(`${info.identity} ${info.version}: no answer to command 34 (${e.message}); not an OP_CLKSEL image`); process.exit(3); }
let i = 0; const b = () => r[i++], w = () => (b() << 7) | b();
const o = { identity: info.identity, version: info.version, rc: b(), applied_mult: w(), selected_mult: w(), strikes: b(), open: b(), records: w(), full: b(),
  note: NOTE[b()] || "?", late: b(), supply: b(), okdone: b() };
const wr = b(); o.write = WR[wr] || `error 0x${wr.toString(16)}`; o.clk_rc = b(); o.pll1_field = w(); o.vdc14 = b(); o.sysvdd = b();
o.pll_mhz = +((o.pll1_field + 2) / 0.75).toFixed(1);
if (json) console.log(JSON.stringify(o));
else console.log(`${o.identity} ${o.version}${o.records === 0 && o.full ? " [sector NOT BLANK: select refuses, clear first]" : ""}: rc ${o.rc}  applied mult ${o.applied_mult} (${o.applied_mult ? (o.applied_mult / 0.75).toFixed(0) : "stock"} MHz)  selected ${o.selected_mult}  PLL1 field ${o.pll1_field} (~${o.pll_mhz} MHz)\n` +
  `  log: ${o.records} records, open ${o.open}, strikes ${o.strikes}, full ${o.full}  decision ${o.note}, late ${o.late}, supply ${o.supply}, okdone ${o.okdone}, write ${o.write}, clk_rc ${o.clk_rc}  VDC14 ${o.vdc14}  SYSVDD ${o.sysvdd}`);
process.exit(o.rc ? 1 : 0);
