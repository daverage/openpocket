// WP4 contention probe: the record's layout and its decoding (firmware/px_c2probe.h), shared by c2dump.mjs and the test.
export const PAGEW = 12;
const TICKS_US = 24;
// the record's layout (firmware/px_c2probe.h)
export const NWL = 5, SF = ["N", "RUN_SUM", "RUN_MAX", "PICK_SUM", "PICK_MAX", "TURN_SUM", "TURN_MAX", "PUB_SUM", "PUB_MAX", "MK_SUM", "MK_MAX", "MK_O95", "MK_LATE", "DET_SUM", "DET_MAX", "WAIT_SUM", "WAIT_MAX", "LP_N", "LP_TICKS", "CK_N", "CK_SUM", "CK_MAX", "AL_N", "AL_SUM", "AL_MAX"];
export const SFN = SF.length, AFN = 3, RB = 801, MB = 401, CB = 257;
export const NFX = 168, FX = { WMASK: 0, WHY: 1, WBLK: 6, SELN: 11, LPN: 12, LPT: 13, WHERE: 14, WHERE_K: 15, ABORT_T: 16, KEY: 17, FLT: 18, MB: 25, C1ST: 31, STK: 32, SINK: 33, RNG: 34, ETM0: 35, ETM1: 40, CAPT: 45, HW: 48, HWN: 16, CHK: 96, CHKN: 106, CRASH: 128 };
export const NSEG = 10;
export const O_PAR = 12, O_BOOT = 24, O_F = O_BOOT + NWL * 4, O_S = O_F + NFX, O_A = O_S + NWL * 2 * SFN, O_HC = O_A + NWL * 4 * AFN, O_H16 = O_HC + NWL * 2 * CB;
export const NWORDS = O_H16 + Math.ceil(NWL * 2 * (RB + MB) / 2);
export const NPAGES = Math.ceil(NWORDS / PAGEW);
const WNAME = ["W0 erb (flash code, Poly Fuzz bank)", "W1 drive (Fuzz Face, x4 oversampled)", "W2 flash (64 biquads, 6 KB of flash code)", "W3 stream (16 KB RMW sweep of POOL)", "W4 ram (W2's twin: same 64 biquads, code in RAM)"];
export const ORDER = [0, 1, 2, 4, 3, 3, 4, 2, 1, 0];   // the segments (firmware/px_c2probe.h C2P_ORDER)
export const STATE = ["IDLE", "SETTLING", "RUN", "DONE", "ABORT"];
const WHY = [[1, "LATE>97%"], [2, "XRUN"], [4, "SHED/BYPASS"], [8, "GAP>1.25"], [16, "LOOP>92%"], [32, "GUARD"], [64, "CPU1"]];
export const us = (t) => t / TICKS_US;
export const r2 = (v) => Math.round(v * 100) / 100;


export function status(w) {
  return { magic: w[0], seq: w[1], state: w[2], seg: w[3], k: w[4], amask: w[5], why: [0, 1, 2, 3].map((i) => (w[6] >>> (8 * i)) & 255).concat(w.length > O_F + FX.WHY + 4 ? [w[O_F + FX.WHY + 4] & 255] : []), cpu1: { on: w[7] & 255, rejected: (w[7] >>> 8) & 255, faults: (w[7] >>> 16) & 255, gaveUp: (w[7] >>> 24) & 255 },
    xrun0: w[8], gapMaxUs: r2(us(w[9])), blockTick: w[10], loopOver: w[11] };
}
// ---- decoding ----
const hist16 = (w, idx) => { const word = w[O_H16 + (idx >> 1)]; return idx & 1 ? word >>> 16 : word & 0xFFFF; };
function histOf(w, base, n) { const h = new Array(n); for (let i = 0; i < n; i++) h[i] = hist16(w, base + i); return h; }
function quant(h, width, n, q) {          // the upper edge of the bin where the cumulative count reaches q (us)
  let c = 0; const need = Math.max(1, Math.ceil(q * n));
  for (let i = 0; i < h.length; i++) { c += h[i]; if (c >= need) return us((i + 1) * width); }
  return NaN;
}
function stats(h, width, exactMax, sum, nHint) {
  const n = h.reduce((s, v) => s + v, 0);
  if (!n) return { n: 0 };
  const mean = us(sum / (nHint ?? n));
  return { n, meanUs: r2(mean), medianUs: r2(quant(h, width, n, 0.5)), p95Us: r2(quant(h, width, n, 0.95)), p99Us: r2(quant(h, width, n, 0.99)), p999Us: r2(quant(h, width, n, 0.999)), maxUs: r2(us(exactMax)) };
}
function histStats32(w, base, n, width, exactMax, sum) {
  const h = []; for (let i = 0; i < n; i++) h.push(w[base + i]);
  return stats(h, width, exactMax, sum);
}
// ---- revision 2: the F region (the state, the fault's evidence, the hardware snapshots) ----
const DBG_C1 = [6, 8, 10, 11, 16, 17, 18], DBG_C0 = [7, 9, 12, 13, 19, 20, 21];   // fm1_irq.h FM1_DBG_C1 / FM1_DBG_C0: which DBG_MSG bits are about which core
const bitsOf = (v, list) => list.filter((b) => (v >>> b) & 1);
const f32 = (u) => { const b = Buffer.alloc(4); b.writeUInt32LE(u >>> 0); return b.readFloatLE(0); };
const hex = (v) => "0x" + (v >>> 0).toString(16).padStart(8, "0");
export function loadSymbols(text) {          // firmware/build/symbols.txt (objdump -t): functions with their size, sorted
  const out = [];
  for (const l of text.split("\n")) { const m = l.match(/^([0-9a-f]{8}) .* F \S+\s+([0-9a-f]{8}) (\S+)$/); if (m) out.push({ a: parseInt(m[1], 16), n: parseInt(m[2], 16), name: m[3] }); }
  return out.sort((x, y) => x.a - y.a);
}
export function symAt(syms, a) {
  if (!syms || !a) return "";
  let lo = 0, hi = syms.length - 1, best = -1;
  while (lo <= hi) { const mid = (lo + hi) >> 1; if (syms[mid].a <= a) { best = mid; lo = mid + 1; } else hi = mid - 1; }
  if (best < 0) return "";
  const s = syms[best];
  return a < s.a + Math.max(s.n, 2) ? `${s.name}+0x${(a - s.a).toString(16)}` : `(after ${s.name})`;
}
export function fxDecode(w, syms) {
  const f = (i) => w[O_F + i] >>> 0;
  const hw = [0, 1, 2].map((k) => Array.from({ length: FX.HWN }, (_, i) => f(FX.HW + k * FX.HWN + i)));
  const dbg = f(FX.FLT + 3), c1st = f(FX.C1ST), wh = f(FX.WHERE);
  const etm = (b) => ({ con: f(b), pcs: [1, 2, 3, 4].map((i) => f(b + i)) });
  const chk = ORDER.map((wl, seg) => ({ seg, w: wl, n: f(FX.CHKN + seg), sum: f(FX.CHK + seg) }));
  const pairs = chk.filter((c) => c.w === 2 || c.w === 4);
  const twin = pairs.length >= 2 && pairs.every((c) => c.n > 0) ? { segments: pairs.map((c) => c.seg), n: pairs.map((c) => c.n), sums: pairs.map((c) => hex(c.sum)), identical: pairs.every((c) => c.sum === pairs[0].sum && c.n === pairs[0].n) } : null;
  const changed = (a, b) => a.map((v, i) => (v !== b[i] ? i : -1)).filter((i) => i >= 0);
  return { wmask: f(FX.WMASK), selN: f(FX.SELN), lastLoop: { chunks: f(FX.LPN), us: r2(us(f(FX.LPT))) },
    where: { w: wh & 255, cls: (wh >>> 8) & 15, asg: (wh >>> 12) & 15, seg: (wh >>> 16) & 255, why: wh >>> 24, k: f(FX.WHERE_K), sinceBlockStartUs: r2(us(f(FX.ABORT_T))) },
    captured: { key: f(FX.KEY), flags: f(FX.CAPT), fault: !!(f(FX.CAPT) & 1), final: !!(f(FX.CAPT) & 2), etm1On: !!(f(FX.CAPT) & 4) },
    fault: { count: f(FX.FLT), echoes: f(FX.FLT + 1), cpu: f(FX.FLT + 2), dbg: hex(dbg), dbgBitsCPU1: bitsOf(dbg, DBG_C1), dbgBitsCPU0: bitsOf(dbg, DBG_C0), emu: hex(f(FX.FLT + 4)), pc: hex(f(FX.FLT + 5)), pcSym: symAt(syms, f(FX.FLT + 5)), rets: hex(f(FX.FLT + 6)), retsSym: symAt(syms, f(FX.FLT + 6)) },
    mailbox: { request: f(FX.MB), complete: f(FX.MB + 1), rejected: f(FX.MB + 2), misread: hex(f(FX.MB + 3)), jobs: f(FX.MB + 4), fn: hex(f(FX.MB + 5)), fnSym: symAt(syms, f(FX.MB + 5)) },
    c1: { on: c1st & 255, gaveUp: (c1st >>> 8) & 255, barred: (c1st >>> 16) & 255, stackUsedBytes: f(FX.STK) },
    w2: { sink: f32(f(FX.SINK)), rng: hex(f(FX.RNG)) },
    etm0: etm(FX.ETM0).pcs.map((p, i) => ({ pc: hex(p), sym: symAt(syms, p) })), etm0Con: hex(f(FX.ETM0)),
    etm1: etm(FX.ETM1).pcs.map((p, i) => ({ pc: hex(p), sym: symAt(syms, p) })), etm1Con: hex(f(FX.ETM1)),
    hw: { boot: hw[0].map(hex), start: hw[1].map(hex), last: hw[2].map(hex), changedBootToStart: changed(hw[0], hw[1]), changedStartToLast: changed(hw[1], hw[2]) },
    prevCrash: (() => { const c = (i) => f(FX.CRASH + i); return c(0) ? { count: c(1), vec: c(2), pc: hex(c(3)), pcSym: symAt(syms, c(3)), rets: hex(c(4)), retsSym: symAt(syms, c(4)), emu: hex(c(5)), dbg: hex(c(6)), sp: hex(c(7)), psr: hex(c(8)), icfg: hex(c(9)), uptimeMs: c(10), early: c(11), ctxCount: c(16), ctxPc: hex(c(17)), ctxPcSym: symAt(syms, c(17)), r: Array.from({ length: 16 }, (_, i) => hex(c(18 + i))), usp: hex(c(34)), ssp: hex(c(35)) } : null; })(),
    checksums: chk, twin };
}
export function decode(w, syms) {
  const par = { segBlocks: w[O_PAR], flip: w[O_PAR + 1], nseg: w[O_PAR + 2], runBin: w[O_PAR + 3], mkBin: w[O_PAR + 4], ckBin: w[O_PAR + 5], nwords: w[O_PAR + 10] };
  if (par.nwords !== NWORDS) throw new Error(`layout mismatch: device ${par.nwords} words, reader ${NWORDS}`);
  const st = status(w), out = { status: { ...st, stateName: STATE[st.state] }, params: par, workloads: [], fx: fxDecode(w, syms) };
  for (let wl = 0; wl < NWL; wl++) {
    const boot = { minChunkUs: r2(us(w[O_BOOT + wl * 4])), meanChunkUs: r2(us(w[O_BOOT + wl * 4 + 1] / Math.max(1, w[O_BOOT + wl * 4 + 2]))), maxChunkUs: r2(us(w[O_BOOT + wl * 4 + 3])), n: w[O_BOOT + wl * 4 + 2] };
    const o = { name: WNAME[wl], boot, why: WHY.filter(([b]) => st.why[wl] & b).map(([, n]) => n), stopped: !!(st.amask >> wl & 1), kinds: {} };
    for (let cls = 0; cls < 2; cls++) {
      const s = {}; SF.forEach((f, i) => { s[f] = w[O_S + (wl * 2 + cls) * SFN + i]; });
      const run = stats(histOf(w, (wl * 2 + cls) * RB, RB), par.runBin, s.RUN_MAX, s.RUN_SUM);
      const mkBase = NWL * 2 * RB + (wl * 2 + cls) * MB;
      const mk = stats(histOf(w, mkBase, MB), par.mkBin, s.MK_MAX, s.MK_SUM, s.N);
      const mean = (sum, n) => (n ? r2(us(sum / n)) : null);
      const chunkC = histStats32(w, O_HC + (wl * 2 + 0) * CB, CB, par.ckBin, s.CK_MAX, s.CK_SUM);
      const asg = [0, 1].map((g) => { const b = O_A + ((wl * 2 + g) * 2 + cls) * AFN; return { n: w[b], meanUs: w[b] ? r2(us(w[b + 1] / w[b])) : null, maxUs: r2(us(w[b + 2])) }; });
      o.kinds[cls ? "probe" : "control"] = { blocks: s.N, run, makespan: mk, makespanOver95: s.MK_O95, makespanLate: s.MK_LATE, byAssignment: asg,
        pickUs: { mean: mean(s.PICK_SUM, run.n), max: r2(us(s.PICK_MAX)) }, turnUs: { mean: mean(s.TURN_SUM, run.n), max: r2(us(s.TURN_MAX)) },
        publishUs: { mean: mean(s.PUB_SUM, s.N), max: r2(us(s.PUB_MAX)) }, waitUs: { mean: mean(s.WAIT_SUM, s.N), max: r2(us(s.WAIT_MAX)) }, detectUs: { mean: mean(s.DET_SUM, s.N), max: r2(us(s.DET_MAX)) },
        loop: cls ? { chunks: s.LP_N, chunksPerBlock: s.N ? r2(s.LP_N / s.N) : null, chunkUs: chunkC } : undefined,
        alone: !cls && s.AL_N ? { n: s.AL_N, chunkUs: histStats32(w, O_HC + (wl * 2 + 1) * CB, CB, par.ckBin, s.AL_MAX, s.AL_SUM) } : undefined };
    }
    const c = o.kinds.control, p = o.kinds.probe;
    if (c.run.n && p.run.n) {
      const se = (st2) => st2; void se;
      o.sigma1 = { mean: r2(p.run.meanUs / c.run.meanUs), median: r2(p.run.medianUs / c.run.medianUs), p99: r2(p.run.p99Us / c.run.p99Us), p999: r2(p.run.p999Us / c.run.p999Us), max: r2(p.run.maxUs / c.run.maxUs),
        byAssignment: [0, 1].map((g) => (p.byAssignment[g].meanUs && c.byAssignment[g].meanUs ? r2(p.byAssignment[g].meanUs / c.byAssignment[g].meanUs) : null)) };
      o.makespanRatio = { mean: r2(p.makespan.meanUs / c.makespan.meanUs), p99: r2(p.makespan.p99Us / c.makespan.p99Us), max: r2(p.makespan.maxUs / c.makespan.maxUs) };
    }
    if (p.loop?.chunkUs.n) {
      const conc = p.loop.chunkUs.meanUs, alone = c.alone?.chunkUs.meanUs;
      o.sigma0 = { vsBootAlone: r2(conc / boot.meanChunkUs), vsBootMin: r2(conc / boot.minChunkUs), vsInServiceAlone: alone ? r2(conc / alone) : null,
        p99vsInService: alone ? r2(p.loop.chunkUs.p99Us / c.alone.chunkUs.p99Us) : null };
    }
    out.workloads.push(o);
  }
  return out;
}
export function reportFx(d) {
  const x = d.fx, L = [];
  L.push(`   selection: mask 0x${x.wmask.toString(16)} (${[0, 1, 2, 3, 4].filter((i) => x.wmask >> i & 1).map((i) => "W" + i).join("+") || "none"}), ${x.selN} selections received; last probe loop ${x.lastLoop.chunks} chunks in ${x.lastLoop.us} us`);
  if (x.twin) L.push(`   W2 / W4 twin checksums (first chunks of each segment, segments ${x.twin.segments.join(",")}): ${x.twin.sums.join(" ")}  n ${x.twin.n.join(",")}  ${x.twin.identical ? "IDENTICAL: the two compute the same numbers" : "DIFFER"}`);
  if (x.captured.fault || d.status.cpu1.faults || d.status.cpu1.gaveUp) {
    L.push(`   SECOND CORE FAULT: count ${x.fault.count} (echoes ${x.fault.echoes}) taken by CPU${x.fault.cpu}  DBG_MSG ${x.fault.dbg} (CPU1 bits ${x.fault.dbgBitsCPU1.join(",") || "-"}; CPU0 bits ${x.fault.dbgBitsCPU0.join(",") || "-"})  EMU_MSG ${x.fault.emu}`);
    L.push(`     pc ${x.fault.pc} ${x.fault.pcSym}   rets ${x.fault.rets} ${x.fault.retsSym}   (CPU${x.fault.cpu === 0 ? "0's: the debug unit raised it on CPU0" : "1's own"})`);
    L.push(`     where: workload W${x.where.w} (${x.where.cls ? "probe" : "control"} block ${x.where.k} of segment ${x.where.seg}, assignment ${x.where.asg}), ${x.where.sinceBlockStartUs} us after a_block began; the last probe loop ran ${x.lastLoop.chunks} chunks in ${x.lastLoop.us} us`);
    L.push(`     mailbox: request ${x.mailbox.request} complete ${x.mailbox.complete} rejected ${x.mailbox.rejected} misread ${x.mailbox.misread} jobs ${x.mailbox.jobs} fn ${x.mailbox.fn} ${x.mailbox.fnSym}   CPU1 on ${x.c1.on} gave-up ${x.c1.gaveUp} barred ${x.c1.barred}  stack used ${x.c1.stackUsedBytes} B of 2816`);
    L.push(`     W2 last result ${x.w2.sink}  rng ${x.w2.rng}`);
    L.push(`     CPU0 branch trace (CON ${x.etm0Con}; when the capture ran): ${x.etm0.map((e) => `${e.pc} ${e.sym}`).join("  |  ")}`);
    L.push(`     CPU1 branch trace (${x.captured.etm1On ? "on" : "NOT on"}, CON ${x.etm1Con}): ${x.etm1.map((e) => `${e.pc} ${e.sym}`).join("  |  ")}`);
  }
  if (x.prevCrash) { const p = x.prevCrash; L.push(`   PREVIOUS BOOT'S CRASH RECORD (fm1_crash, kept in .noinit): count ${p.count} vec ${p.vec} pc ${p.pc} ${p.pcSym} rets ${p.rets} ${p.retsSym} emu ${p.emu} dbg ${p.dbg} sp ${p.sp} psr ${p.psr} icfg ${p.icfg} uptime ${p.uptimeMs} ms early ${p.early}`); if (p.ctxCount) L.push(`     register frame (crash ${p.ctxCount}): pc ${p.ctxPc} ${p.ctxPcSym}  r0..r15 ${p.r.join(" ")}  usp ${p.usp} ssp ${p.ssp}`); }
  L.push(`   hardware snapshots (boot / run start / last), words: clk 0x10014 0x1000C 0x10008 0x119A8 0x119AC 0x119A0 0x40204 CACHE_CON | vdc14,sysvdd,rst | p33 0-3 | p33 4-7 | p33 8,9,94 | op_pwr | op_pwr2 | battery(raw,chg,pct+1) | a_blocks`);
  for (const [n, a] of [["boot ", x.hw.boot], ["start", x.hw.start], ["last ", x.hw.last]]) L.push(`     ${n} ${a.join(" ")}`);
  L.push(`     changed boot->start: [${x.hw.changedBootToStart.join(",")}]  start->last: [${x.hw.changedStartToLast.join(",")}]  (word 14 is the battery reading; 15 the block count: both always move)`);
  return L.join("\n");
}
export function report(name, d, pf, extra) {
  const L = [`== ${name}  seq ${d.status.seq} ${d.status.stateName}  seg ${d.status.seg}/${d.params.nseg}  gap max ${d.status.gapMaxUs} us  second core ${d.status.cpu1.on ? "on" : "OFF"} rejected ${d.status.cpu1.rejected} faults ${d.status.cpu1.faults}${extra ? "  " + extra : ""}`];
  if (pf) L.push(`   block shares (GATE COMP PITCH SYN SFX EQ MOD DRIVE FILTER BST, %): ${pf.join(" ")}`);
  for (const o of d.workloads) {
    const c = o.kinds.control, p = o.kinds.probe;
    if (!c.blocks && !p.blocks && !o.stopped) { L.push(`-- ${o.name}   (not run)   boot alone: min ${o.boot.minChunkUs} mean ${o.boot.meanChunkUs} max ${o.boot.maxChunkUs} us/chunk`); continue; }
    L.push(`-- ${o.name}${o.stopped ? `   STOPPED: ${o.why.join(",") || "?"}` : ""}   boot alone: min ${o.boot.minChunkUs} mean ${o.boot.meanChunkUs} max ${o.boot.maxChunkUs} us/chunk`);
    const row = (t, s) => `   ${t.padEnd(26)} n ${String(s.n).padStart(5)}  mean ${String(s.meanUs).padStart(8)}  med ${String(s.medianUs).padStart(8)}  p95 ${String(s.p95Us).padStart(8)}  p99 ${String(s.p99Us).padStart(8)}  p99.9 ${String(s.p999Us).padStart(8)}  max ${String(s.maxUs).padStart(8)}`;
    if (c.run.n) L.push(row("C1 RUN control (us)", c.run));
    if (p.run.n) L.push(row("C1 RUN probe   (us)", p.run));
    if (c.makespan.n) L.push(row("makespan control (us)", c.makespan));
    if (p.makespan.n) L.push(row("makespan probe   (us)", p.makespan));
    if (o.sigma1) L.push(`   sigma1 (CPU1 slowdown): mean ${o.sigma1.mean}  median ${o.sigma1.median}  p99 ${o.sigma1.p99}  p99.9 ${o.sigma1.p999}  max ${o.sigma1.max}   by assignment ${o.sigma1.byAssignment.join(" / ")}   makespan x${o.makespanRatio.mean} (p99 x${o.makespanRatio.p99})`);
    if (p.loop?.chunkUs.n) L.push(row("W chunk, CPU1 busy (us)", p.loop.chunkUs) + `   ${p.loop.chunksPerBlock} chunks / probe block`);
    if (c.alone) L.push(row("W chunk, alone, in service", c.alone.chunkUs));
    if (o.sigma0) L.push(`   sigma0 (CPU0 slowdown): vs boot-alone mean ${o.sigma0.vsBootAlone} (vs min ${o.sigma0.vsBootMin})   vs in-service alone ${o.sigma0.vsInServiceAlone ?? "-"} (p99 ${o.sigma0.p99vsInService ?? "-"})`);
    L.push(`   control: publish ${c.publishUs.mean}/${c.publishUs.max}  wait ${c.waitUs.mean}/${c.waitUs.max}  detect ${c.detectUs.mean}/${c.detectUs.max}  pick ${c.pickUs.mean}/${c.pickUs.max}  turn ${c.turnUs.mean}/${c.turnUs.max}  (mean/max us)  >95% ${c.makespanOver95}  late ${c.makespanLate}`);
    L.push(`   probe  : publish ${p.publishUs.mean}/${p.publishUs.max}  wait ${p.waitUs.mean}/${p.waitUs.max}  detect ${p.detectUs.mean}/${p.detectUs.max}  pick ${p.pickUs.mean}/${p.pickUs.max}  turn ${p.turnUs.mean}/${p.turnUs.max}  (mean/max us)  >95% ${p.makespanOver95}  late ${p.makespanLate}`);
  }
  L.push(reportFx(d));
  return L.join("\n");
}
