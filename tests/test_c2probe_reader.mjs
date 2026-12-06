// WP4 contention probe: the reader's decoding (tools/research/c2probe/c2lib.mjs) against the C side's record layout.
// tests/test_c2probe.c writes the record of a simulated, finished experiment (C2P_WORDS=file); this reads it as the pedal's reader would.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { decode, NWORDS, NPAGES, report, NWL, NSEG, O_F, FX, loadSymbols, symAt } from "../tools/research/c2probe/c2lib.mjs";
const words = readFileSync(process.argv[2] ?? "build/c2words.txt", "utf8").trim().split("\n").map(Number);
assert.equal(words.length, NWORDS, "the C side and the reader agree on the number of words");
assert.equal(words[22], NWORDS);
assert.equal(NPAGES, Math.ceil(NWORDS / 12));
const d = decode(words);
assert.equal(d.status.stateName, "DONE");
assert.equal(d.status.cpu1.on, 1);
assert.equal(d.params.segBlocks, 3072);
assert.equal(d.params.nseg, NSEG); assert.equal(NSEG, 10); assert.equal(NWL, 5); assert.equal(d.workloads.length, 5);
assert.equal(d.fx.wmask, 31); assert.equal(d.fx.twin, null);
for (const w of d.workloads) {
  assert.equal(w.kinds.control.blocks, 3072); assert.equal(w.kinds.probe.blocks, 3072);
  assert.equal(w.kinds.control.run.n, 3072); assert.equal(w.kinds.probe.run.n, 3072);
  assert.equal(w.stopped, false);
  // the simulation gave every job 30000 ticks (1250 us) and a makespan a little over it: the quantiles are bin edges around those
  assert.ok(Math.abs(w.kinds.control.run.meanUs - 1250) < 0.01, `mean run ${w.kinds.control.run.meanUs}`);
  assert.ok(w.kinds.control.run.p99Us >= 1250 && w.kinds.control.run.p99Us <= 1250 + 4.01);
  assert.ok(w.kinds.control.run.medianUs >= 1250 && w.kinds.control.run.medianUs <= 1250 + 4.01);
  assert.ok(Math.abs(w.sigma1.mean - 1) < 0.001);
  assert.ok(w.kinds.probe.loop.chunks > 0 && w.kinds.probe.loop.chunkUs.n === w.kinds.probe.loop.chunks);
  assert.ok(w.kinds.control.alone.n > 0);
  assert.equal(w.kinds.control.byAssignment[0].n, 1536); assert.equal(w.kinds.probe.byAssignment[1].n, 1536);
}
const txt = report("test", d, [1, 2, 3, 4, 5, 6, 7, 8, 9, 10], "");
assert.ok(txt.includes("sigma1") && txt.includes("p99.9"));
// the F region of a record that holds a fault (words as firmware/openpocket.c c2p_service writes them), with the build's symbols
const syms = loadSymbols("02002bae l     F .text\t\t 00001728 c2p_wflash\n01c612b2 l     F .ram_text\t\t 000000f2 dsp_job\n0201b250 l     F .text\t\t 00002154 erb_octaves2\n01c0fdec l       .bss\t\t 00000200 c2p_fz\n");
assert.equal(symAt(syms, 0x02002bae + 0x10), "c2p_wflash+0x10"); assert.equal(symAt(syms, 0x01c612b2), "dsp_job+0x0"); assert.equal(symAt(syms, 0x0201b250 + 0x2154 + 8), "(after erb_octaves2)"); assert.equal(symAt(syms, 0x1000), "");
const w2 = words.slice(); const F = (i, v) => { w2[O_F + i] = v >>> 0; };
F(FX.FLT, 1); F(FX.FLT + 2, 0); F(FX.FLT + 3, (1 << 6) | (1 << 7)); F(FX.FLT + 5, 0x02002bae + 0x40); F(FX.FLT + 6, 0x01c612b2 + 4); F(FX.MB, 41); F(FX.MB + 1, 40); F(FX.MB + 5, 0x01c612b2);
F(FX.C1ST, 0 | (4 << 8) | (1 << 16)); F(FX.STK, 612); F(FX.CAPT, 7); F(FX.ETM1, 1); for (let i = 0; i < 4; i++) { F(FX.ETM1 + 1 + i, 0x0201b250 + 0x100 * i); F(FX.ETM0 + 1 + i, 0x02002bae + 4 * i); }
F(FX.WHERE, 2 | (1 << 8) | (0 << 12) | (2 << 16) | (64 << 24)); F(FX.WHERE_K, 5);
for (let i = 0; i < 16; i++) { F(FX.HW + i, 100 + i); F(FX.HW + 16 + i, 100 + i + (i === 3 ? 1 : 0)); F(FX.HW + 32 + i, 100 + i + (i === 3 ? 1 : 0)); }
F(FX.CHK + 2, 0xAABBCCDD); F(FX.CHKN + 2, 4096); F(FX.CHK + 3, 0xAABBCCDD); F(FX.CHKN + 3, 4096); F(FX.CHK + 6, 0xAABBCCDD); F(FX.CHKN + 6, 4096); F(FX.CHK + 7, 0xAABBCCDD); F(FX.CHKN + 7, 4096);
const d2 = decode(w2, syms), x = d2.fx;
assert.equal(x.fault.count, 1); assert.deepEqual(x.fault.dbgBitsCPU1, [6]); assert.deepEqual(x.fault.dbgBitsCPU0, [7]);
assert.equal(x.fault.pcSym, "c2p_wflash+0x40"); assert.equal(x.fault.retsSym, "dsp_job+0x4"); assert.equal(x.mailbox.fnSym, "dsp_job+0x0");
assert.equal(x.where.w, 2); assert.equal(x.where.cls, 1); assert.equal(x.where.seg, 2); assert.equal(x.where.why, 64); assert.equal(x.c1.gaveUp, 4); assert.equal(x.c1.stackUsedBytes, 612);
assert.equal(x.captured.fault, true); assert.equal(x.captured.etm1On, true); assert.equal(x.etm1[1].sym, "erb_octaves2+0x100");
assert.deepEqual(x.hw.changedBootToStart, [3]); assert.equal(x.twin.identical, true); assert.deepEqual(x.twin.segments, [2, 3, 6, 7]);
const t2 = report("fault", d2, null, ""); assert.ok(t2.includes("SECOND CORE FAULT") && t2.includes("c2p_wflash+0x40") && t2.includes("IDENTICAL"));
F(FX.CHK + 6, 1); assert.equal(decode(w2, syms).fx.twin.identical, false);
console.log("c2probe reader: ok");
