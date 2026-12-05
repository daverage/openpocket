# UltraRig research: master register and status (authoritative)

Prepared 2026-12-05 from a review of the `ur-research` branch (45 commits ahead of `main` at `b5706c5` at head `04e298f`, plus this document), the `openpocket-iolat` `.agent-state` records, the private `Ultrarig` workspace, and the related research branches. **This document supersedes the status, ranking and priority statements in every other research document.** Where another document disagrees, this one governs and the disagreement is listed in section 4. Detailed evidence stays in the cited documents. No production code, firmware, branch or device was changed in preparing this register.

State vocabulary: **COMPLETE**, **OUTSTANDING**, **BLOCKED**, **REJECTED**, **DEFERRED**. Evidence classes: **FW** firmware verified in decoded code, **HW** measured on our BlackBox, **INF** inferred, **HYP** unverified hypothesis, **C** developer claim.

## 1. Mission statement

Understand how UltraRig Alpha 14 achieves its DSP quality, pitch-processing performance, CPU, memory and firmware efficiency, latency and speed on the M-VAVE BlackBox. Identify techniques that could independently improve OpenPocket, with measured evidence. Do not copy UltraRig code. Do not choose what to build until the relevant UltraRig techniques are understood. Keep clock and electrical qualification separate from DSP comparison, keep the qualified 372 MHz configuration as the control, and flash nothing without approval. The Roland lowest-note patent study is a **separate** investigation (section 3, workstream 8).

## 2. Consolidated status

**Understanding gained (UltraRig).** Its performance is mainly architectural: DSP in an RTOS task with the I2S interrupt doing only buffer moves and timing, 64-frame I/O with 128-frame processing, a per-unit tested clock ladder (360 to 396 MHz), DC-DC supply at raised levels, and a stable two-core arrangement. Its DSP arithmetic is scalar and unremarkable. Pitch Shifter Pro Normal is a delay-line shifter like OpenPocket's; High is a half-rate real-1024 hardware-FFT peak-region shifter with about 42.7 ms frame span that buys quality with work and latency. The 27% latency claim (C) is unexplained.

**Measured gain on OpenPocket.** One validated change set: a 6.96% combined (9.08% average) reduction in CPU1 job time over four presets at 372 MHz, from three small DSP changes. It is on a research branch with diagnostic flags in its test image, and is **not** in the default build and **not** merged. **None of it derives from UltraRig technique.** It came from OpenPocket's own hardware benchmark and profiling. UltraRig supplied the motivation (a clock-equivalent target), not the method.

**Negative and null results (all preserved).** 64-frame I/O single-core: no latency gain and silence on Ziggy. USB-timer priority change: not worth it (≤ 1% CPU0, ≤ 27 µs inside an audio run). Raised supplies: 384 MHz passed, 396 MHz failed at 513 s. `madd.f`: no gain. CPU1 event wake (`c1event`): faulted at first sleep. CPU1 back-off (`c1backoff`): one crash at 13 s. Accelerated pitch alignment: no integration case. Hardware FFT: works, no shipped effect uses it.

**Direction drift to correct.** Between 2026-12-03 and 12-04 the work moved into building experiments (candidate B, CPU1 sync variants, DC-DC and watchdog images, loop optimisations, a host phase-vocoder model) before UltraRig's pitch and scheduling had been fully understood. Several of those experiments answered OpenPocket questions rather than UltraRig questions. The register in section 3 returns the work to the original order.

## 3. Task register

Columns: ID, objective, **state**, verified findings and measured benefit, evidence documents, unresolved questions and dependencies, next justified action. Paths are relative to `docs/research/ultrarig/` (private notes), `docs/research/io-latency/` (OpenPocket-side research) or `evidence/` (preserved raw records).

### Workstream 1: UltraRig DSP algorithm research

| ID | Objective | State | Findings and measured benefit | Evidence | Unresolved / dependencies | Next action |
| --- | --- | --- | --- | --- | --- | --- |
| D1 | Type-29 dispatch, parameters, initialisation | **COMPLETE** | FW: dispatcher case 28, seven descriptors, slot-6 special write, planner/initialiser, mode-change ramp | `pitch-shifter-pro.md` | none | none |
| D2 | Normal mode algorithm | **COMPLETE** | FW: full-rate two-tap fractional delay, 2048-word ring, linear interpolation, polynomial crossfade; shared with Whammy and Doubler. Same family as OpenPocket's. No benefit measured or expected | `pitch-shifter-pro.md` | cents/window control formulas (D4) | none |
| D3 | High mode signal flow | **COMPLETE** | FW: half-rate decimate/interpolate, real-1024 hardware FFT, hop 512, raised-cosine window, ≤ 40 peaks from bin 2, CORDIC-class phase, Q16.16 mapping, nine-tap placement kernel, block-floating headroom, 2048-word OLA, staged over callbacks. Span 42.7 ms | `pitch-shifter-pro.md`, `architecture.md` | audible behaviour (D6) | none |
| D4 | Control-to-coefficient formulas for cents, window, blend, attack | **PARTIAL, sufficient for roadmap (static, 2026-12-05)** | A: descriptors, mode read, Q16 ramped two-gain mix with 64-bit accumulate and saturation. U: semitones/cents/window/attack/blend/level conversion to internal constants (generic param-to-state copy not located); `setShift` 0x395FA is Whammy-only | `d4-control-mappings.md` | static only | none; reopen only for a specific control |
| D5 | High-mode auxiliary time-domain path (transient and bass policy) | **COMPLETE (static, 2026-12-05); uncertainties retained** | FW: no concurrent Normal/High hybrid and no transient detector in High's path. Normal runs for mode 0 or as fallback when High storage is invalid; mode changes cross-fade through the dry copy over 8 chunks; the lag search is Normal's pitch-period tracker (coarse-to-fine, ~3 correlations per block, shared 2048-word input ring). Retained **U**: consumers of the period estimate inside Normal (B), polarity of `[state+356]`, full Normal body, index coverage not exhaustive, no audible test | `d5-high-aux-path.md` (rev 2) | static only | none (D4 next) |
| D6 | Audible behaviour of Normal and High (low-E, chords, picks, latency) | **BLOCKED** | None. Static analysis cannot answer it | none | Needs UltraRig running on a pedal: **requires flash approval** | After D4, D5 and L1; request approval then |
| D7 | Other effects (reverbs, rotary, spring, plate, shimmer) | **DEFERRED** | Reachable and share scratch; algorithms not recovered | `architecture.md` | low relevance to the mission's pitch focus | Defer until D4, D5 done |
| D8 | Host numerical model of a peak-region vocoder | **COMPLETE (supporting only)** | Resolution drives downshift quality (12% to 44–50% at −12) and costs about 46 ms; nothing reached the v96 bank (56–68%); +7 and +12 stayed 14–22% (cause unknown). **Development stopped by decision.** A model, not UltraRig behaviour | `pitch-feasibility.md` (host section), `tools/pv_host_model.py` | none | none. Do not extend |

### Workstream 2: CPU and execution architecture

| ID | Objective | State | Findings and measured benefit | Evidence | Unresolved / dependencies | Next action |
| --- | --- | --- | --- | --- | --- | --- |
| X1 | Task structure and I/O cadence of UltraRig | **COMPLETE** | FW: 48 kHz, DMA half 64 frames, 128-frame blocks, DSP in CPU0 task (priority 28), ALNK IRQ priority 6 does no DSP, four-slot rings, per-service self-timing | `architecture.md` | none | none |
| X2 | CPU1 role in UltraRig | **COMPLETE** | FW: one task (26) + IDLE1; A2-Lite layer split via four-entry ring, plus a diagnostic worker. **Not a general effects offload.** CPU1 uses the `idle` instruction | `architecture.md` | cross-core wake mechanism (X3) | none |
| X3 | How UltraRig wakes CPU1 | **COMPLETE (static; silicon semantics HYP)** — `cpu1-wake-x3.md`: kernel sem post -> scheduler `[0x1EEF1A0] \|= 1<<(7-core)`, bit 6 = CPU1; only when CPU1 idle flag set; OpenPocket used `0x1EEF3A0` bit 0 | Soft-IRQ per core exists (SOFT6/7, bank `0x1EEF1A0`); cross-core ILAT write not found as a literal. OpenPocket's `c1event` faulted at first sleep | `optimisation-register.md` (third pass §2), `evidence/` | static only; **gates** any CPU1 event-driven design | Trace the cross-core pend in the kernel scheduler and soft-IRQ path |
| X4 | Lock and synchronisation architecture | **COMPLETE** | FW: hardware `lockset/lockclr` only for RTOS kernel structures, per-core nesting counters; mailbox is single-writer + `csync` + bounded waits. OpenPocket's E2 (hardware lock) is **not** an UltraRig technique | `optimisation-register.md` P0-3 | none | none. E2 stays rejected |
| X5 | Late-refill and service realignment | **COMPLETE (understanding); value HYP** | FW: mailbox late refill (> 40K ticks left), realignment after 64 stable observations. No late block seen at 372 MHz in OpenPocket | `architecture.md` | incidence unknown | none until late blocks occur |
| X6 | OpenPocket USB-timer/audio priority | **REJECTED** | HW: USB ≤ 1% of CPU0, ≤ 27 µs inside an audio run; priority change gains almost nothing | `optimisation-register.md` §5.2, `evidence/` | none | none |
| X7 | CPU0 spinning while CPU1 works | **COMPLETE (finding)** | HW/INF: on a heavy preset CPU0's interrupt share equals CPU1's DSP load, so CPU0 is mostly spinning in `a_collect`. Whole-chain offload gives latency/isolation, not extra capacity. Not timed separately | `optimisation-register.md` §5.2 | needs a deliberate timing split | Fold into L1 and a later split-design study; **do not design a split yet** |
| X8 | Two-core work split design | **DEFERRED** | HYP only (estimated 30–40% on heavy presets, ideal split) | `optimisation-register.md` §5.4 | needs X3, K5 and a per-loop profile | Defer |

### Workstream 3: Memory and firmware efficiency

| ID | Objective | State | Findings and measured benefit | Evidence | Unresolved / dependencies | Next action |
| --- | --- | --- | --- | --- | --- | --- |
| M1 | High-pitch context layout | **COMPLETE** | FW: 36,512-byte context (8 regions with lifetimes) + 8 KiB delay ring; 13.1 requested 56,480 B; 19,968 B saved | `pitch-shifter-pro.md` | none | none |
| M2 | Shared scratch buffers | **COMPLETE** | FW: three CPU scratch regions shared by pitch, rotary and five reverbs. OpenPocket already shares scratch and pitch history | `architecture.md` | none | none |
| M3 | Relocating allocator and capture loan | **COMPLETE (not transferable)** | FW. No use for OpenPocket's present effects; no capture region to lend | `architecture.md`, `openpocket-roadmap.md` | none | none. Rejected as a technique |
| M4 | 27,400-byte startup shrink (13.1 vs 14) | **COMPLETE (sufficient, static, 2026-12-05)** | A: static span -27,400 B (copy -3,712, zero -23,688) equals heap window +27,424 B (24 B alignment): a rebalance of the same RAM, not freed memory. Per-object attribution U, not pursued; no OpenPocket decision depends on it | `m4-startup-memory.md` | static | none |
| M5 | OpenPocket memory headroom | **COMPLETE (finding)** | HW: 38–46 KiB RAM-code window free in all compiler variants; not binding | `optimisation-register.md` P2-1 | none | none |
| M6 | RAM placement of ERB routine | **REJECTED** | HW: 0.16% slower, +8,640 B RAM code; dropped | `io-latency/DSP-COST-372.md` | none | none |

### Workstream 4: Audio latency

| ID | Objective | State | Findings and measured benefit | Evidence | Unresolved / dependencies | Next action |
| --- | --- | --- | --- | --- | --- | --- |
| L1 | UltraRig's digital capture-to-playback latency from code | **COMPLETE (static, 2026-12-05); startup phase U, sufficient** | Buffering = k*S, S=64 frames, held by the alignment latch after startup. Start rule: output counter >= 4 and queue non-empty, so first-boot priming is >= 3 silent services; threshold word set to 2 (`0x6844`); mailbox rewrite arms the latch. Which of 3S/4S/5S occurs is not resolved (stream start phase, P). No typical playing latency claimed | `latency-l1.md` (+ startup addendum) | static; trace needed to resolve k | none |
| L2 | The 27% latency claim (C) | **BLOCKED** | Not reproduced. Matched I2S config identical between 13.1 and 14; only conditional late refill and realignment differ | `architecture.md`, `release-sources.md` | needs loopback with interface delay subtracted, UltraRig on hardware, 13.1 payload provenance | After L1; **requires flash approval** |
| L3 | OpenPocket round-trip baseline | **COMPLETE** | HW: 54.840 ms, std 0.000, constant 3–58% load. **About 44 ms is host/interface**, not pedal; only differences between pedal images are meaningful | `io-latency/STAGE1-LATENCY.md` §7, `optimisation-register.md` §4.5 | interface loopback never subtracted | Do not quote 54.84 ms as pedal latency |
| L4 | OpenPocket avoidable wait (idle result between T+P and 2T) | **COMPLETE (model); value DEFERRED** | Model: digital latency 3T = 8.71 ms; a blocking collect at 1.5T could give 5.80 ms **only with a working CPU1**, at a cost of CPU0 spinning. Never tested on hardware | `io-latency/STAGE1-LATENCY.md` §1–2, §8 | needs X3/K5; USB/tuner starvation check | Defer |
| L5 | 64-frame I/O experiment ("candidate B") | **REJECTED (single-core)** | HW: identical latency to the sample (54.840 ms), **silence on Ziggy**; diagnosis proposed (block > 50% of T overlaps next service), not proved by a second test. The CPU1 path was never exercised | `io-latency/STAGE1-LATENCY.md` §10 | would need CPU1 and a different structure | Do not repeat. Re-open only after L1 shows UltraRig's structure and X3 resolved |

### Workstream 5: Hardware capabilities and accelerators

| ID | Objective | State | Findings and measured benefit | Evidence | Unresolved / dependencies | Next action |
| --- | --- | --- | --- | --- | --- | --- |
| H1 | FFT/vector unit capability | **COMPLETE** | HW: real-512 15.04 µs, real-1024 36.41 µs (diagnostic scale; the later probe measured 38.9 µs per call including setup and ack), complex-512 29.87 µs, round trip 185.62 µs of which 108.70 µs is format conversion. Plain C FFT+IFFT in flash 2,411 µs (untuned). Precision −118 dB at amplitude 0.5, −64 dB at 0.001. Complex-512 wraps at input ≥ 2²⁶. DC/Nyquist strict-shape mismatches (counts only) | `WL82-MATH-CAPABILITIES.md`, `hwmath-diag-1007-results.txt`, `evidence/dsp-accelerator-372.md` | timeout leaves outputs changed; DMA lifetime after timeout unverified | none |
| H2 | Hardware dot-product accelerating the pitch alignment search ("SOLA" investigation) | **COMPLETE; integration REJECTED on present evidence** | HW: probe bit-exact (4,064 outputs); hardware beats the CPU even at one row (prepacked integer) and 3.4× at 64 rows/16 taps, but a 32-tap/32-row case had a 100 µs outlier. Real alignment cost (gathering, scaling, float rerank) unmeasured. WHAMMY +12 job is only 216 µs (7% load), so the target is small. Fixed Q12 changed 49/512 offsets on guitar | `evidence/dsp-accelerator-372.md` | contention, timeout DMA, end-to-end cost | **Deferred** per the mission: do not continue SOLA optimisation |
| H3 | Instruction-level costs and loop primitives | **COMPLETE** | HW (hwbench, 47 cases): `madd.f` bit-identical to mul+add, no gain alone (0.77–1.0×); `rep`/unroll 1.4–2.1× on short loops; fmin/fmax 1.28×; Q15 SIMD FIR 7× (integer only). Taken branch 7.5 cycles. **OpenPocket-side finding; UltraRig does not use these** | `optimisation-register.md` §5.1, `evidence/` | production kernel gain was far smaller than microbenchmarks (see O1) | none |
| H4 | UltraRig use of accelerators | **COMPLETE** | FW: FFT for pitch High (real-1024) and cabinet (real-256); vector MAC only in capture (deleted in OpenPocket); scalar float elsewhere | `architecture.md` | none | none |
| H5 | Fifth/other accelerators, undocumented capabilities | **OUTSTANDING (low)** | Not investigated beyond FFT/vector | none | none | Defer |

### Workstream 6: Clock management and reliability

| ID | Objective | State | Findings and measured benefit | Evidence | Unresolved / dependencies | Next action |
| --- | --- | --- | --- | --- | --- | --- |
| K1 | UltraRig clock ladder, set-clock, selection | **SUFFICIENT for current objectives (2026-12-05); details preserved as unresolved** | FW: 360/372/384/396 ladder, live PLL from RAM with CPU1 parked and flash paused, per-unit step array, strike/hold, readback check, host `CLKTEST` and `CLKSTATE BAD/RESET/RETRY/HOLD/CRASH`, manual clock-set text command (`0x18A20`, N <= 396). **Unresolved (not pursued):** per-step pass rule, numeric meaning of states 7/8/9, storage backend/format, invalid start-up-word path | `clock-stability.md` | static only; index gives no call graph in `0x86E0..0x2808C` | none; reopen only if a clock-qualification design (K7) needs it |
| K2 | UltraRig supply sequence | **COMPLETE** | FW: VDC14 7 (1.60 V) then SYSVDD 15 (1.38 V) at all four steps; LDO→DC-DC with 1 ms waits; ANA_CON7 0xA5, CON8 0x96. Variable-level RAM routines are the SDK **sleep path**, not clock-following. Exceeds datasheet maxima | `clock-stability.md`, `optimisation-register.md` P0-2 | which element keeps UltraRig's two cores stable is HYP | none |
| K3 | OpenPocket clock qualification | **COMPLETE** | HW: 360 and 372 pass 5 cold starts and two 10-min soaks, 0 late blocks. 384 on boot-loader supplies stalls (173 s, 53 s); 384 with raised supplies passes 10 min (and about 35 min); 396 raised-supply stalls at 513 s. **372 MHz is the qualified control** (+3.3% over 360). Load × clock is constant (26,640–26,880) | `io-latency/CLOCK-QUALIFICATION.md` §8 | one unit only | none |
| K4 | DC-DC regulator mode | **DEFERRED (never flashed)** | Images built (`dcdc`, `dcdcc1base`); datasheet 70 mA LDO vs 120 mA DC-DC rating is not a board measurement; needs board inspection and approval | `io-latency/CLOCK-QUALIFICATION.md` §9, `optimisation-register.md` §4.3, §4.6 | electrical risk, approval | Defer; blocked on approval |
| K5 | CPU1 stability on this unit | **OUTSTANDING (reframed, see §4.1)** | HW: early crashes (3.7, 11.1, 6.5 s) were at the **396 MHz production default** on boot-loader supplies. At 372 MHz: `c1base` passed 60 s + 10 min; the cumulative image ran 60 min (1,240,337 jobs, 0 faults) and three cold starts; a 9-min Poly Octaves soak at 372 passed (about 380,000 jobs). **One** `c1backoff` crash at 13 s (n = 1) and `c1event` fault remain. Fault of the earlier c1diag record unresolved | `io-latency/STAGE1-LATENCY.md` §11, `DSP-COST-372.md`, `evidence/cpu1-*` | n = 1 unexplained crash; no controlled 360-vs-372-vs-396 CPU1 comparison; no 3-cold-start rule applied to the early cases | Re-analyse existing logs only; any new flash needs approval |
| K6 | Watchdog capture (WDT v2) | **DEFERRED (built, never flashed)** | Design and images exist; v1 captured nothing; reset-source register is sticky (RST_SRC) | `io-latency/WDT-V2.md`, `CLOCK-QUALIFICATION.md` §8 | needs approval | Defer |
| K7 | Per-unit tested clock step for OpenPocket | **DEFERRED** | Design only (reboot qualification, strike counter, golden kernel written independently). v106 default is 396, which is **not** qualified on this unit | `clock-stability.md` | depends on K5 | Decide only after UltraRig clock pass rule (K1) is understood |

### Workstream 7: Independent OpenPocket optimisations (found by OpenPocket's own profiling; **not UltraRig-derived**)

| ID | Objective | State | Findings and measured benefit | Evidence | Unresolved / dependencies | Next action |
| --- | --- | --- | --- | --- | --- | --- |
| O1 | DSP loop optimisations (half-band unroll/`rep`, ERB FIR `rep`) | **COMPLETE; validated, awaiting integration** | HW (372 MHz, CPU1 on): with steady-output skip, combined job time −6.96%, average −9.08% (Ziggy −7.24%, Poly Fuzz −9.31%, Poly Octaves −4.59%, Studio Clean −15.19%). Host engine output identical (435,200 floats); target kernels bit-exact; 60-min soak and 3 cold starts passed. +812 B code. **Caveats:** gain not attributable to `rep` itself (forced-inline C gave 2.90% vs 3.14%); microbenchmarks suggested 2×, production gave ~3% per change; USB-capture equivalence inconclusive on Poly Fuzz/Octaves | `io-latency/DSP-COST-372.md` | opt-in flags (`PX_HB_BR1_UNROLL`, `PX_ERB_HB_REP`) are **default off**; the validated image also carried diagnostics (`OP_C1DIAG`, `OP_REGDUMP`, `OP_C1STAT`) | Integration decision; first re-measure a production-configuration build (no diagnostics) |
| O2 | Skip mute/fade on steady blocks | **COMPLETE; validated, awaiting integration** | HW: −1.2 to −12.7% per preset; host match over 6,000 blocks. This change is **unconditional** in `px_audio.h` (not flag-guarded) | `DSP-COST-372.md` | shares a file with research instrumentation | Cherry-pick separately |
| O3 | Profiler labels and Ziggy drive attribution | **COMPLETE** | HW: "DELAY 38%" was stale; block 7 is DRIVE (octave bank ≈ 23% + fuzz path ≈ 15%). Tool now reads names from the pedal | `optimisation-register.md` §3.1 | none | none |
| O4 | `fmin/fmax` clamp, `madd.f`, Q15 FIR | **REJECTED / DEFERRED** | `madd.f`: rejected. fmin/fmax clamp 1.28× on a clamp loop but tanh-clamp slower. Q15 SIMD 7× kernel-only: deferred until a Q15-acceptable kernel exists | `optimisation-register.md` §5.1 | none | none |
| O5 | Compiler flag comparison | **DEFERRED** | Static comparison only (-Os/-O2/-O3); hardware untested | `optimisation-register.md` P2-1 | approval | Defer |
| O6 | Interrupt cost instrumentation | **COMPLETE** | HW: see X6 | `io-latency/irqstat-matrix-20261203.json` | none | none |

### Workstream 8: Roland OC-5-inspired lowest-note extraction (separate investigation)

| ID | Objective | State | Findings | Evidence | Unresolved / dependencies | Next action |
| --- | --- | --- | --- | --- | --- | --- |
| R1 | Read US 12,236,927 and EP 3,929,910 in full | **OUTSTANDING** | Not performed in this record. The existing `low-note.md` is an earlier, partly web-derived summary of the EP patent (33 bands from 55 Hz, cumulative lower-band energy, pass/fade/block), flagged as not proof of the OC-5 algorithm | `docs/research/low-note.md`, `evidence/PHASE2-RESEARCH-TASKS.md` §B1 | **qualified legal review required before any public distribution** | Read both patents and write a claims-versus-disclosure note |
| R2 | OpenPocket source/prior-work review | **PARTIAL** | Prior benches exist (`LOWEST-OCTAVE-BENCH.md`: v51 resonator detector + HQ phase-halving shifter, with oracle modes); not reconciled to B3 | `docs/research/LOWEST-OCTAVE-BENCH.md` | none | Summarise findings against the patent method |
| R3 | Offline reference model, refinements, benchmarks | **DEFERRED** | No implementation exists for the patent method. **Workstream B has not started** | `evidence/PHASE2-RESEARCH-TASKS.md` | R1, R2; this is implementation | Not before R1/R2 and an explicit instruction |
| R4 | IP review | **BLOCKED** | Counsel needed | `.agent-state/handoff.md` | external | none |

## 4. Reconciled contradictions and corrections

1. **CPU1 "intermittent, unexplained" (earlier summaries) vs the data.** The early failures were all at the 396 MHz production default on boot-loader supplies (`STAGE1-LATENCY.md` §11: production v106 and `c1diag`, both default `OP_CPU_MULT` 297). At 372 MHz every run completed except one `c1backoff` crash at 13 s. So the better statement is *clock-margin failure at 396; stable at 372 with one unexplained crash*. The earlier "unexplained 3-of-3 versus 25+ minutes" wording in `optimisation-register.md` §5.3 and `results-summary.md` is corrected here. It remains a hypothesis, not proof, because one unit was tested and 396 was never run with CPU1 off.
2. **"This BlackBox runs CPU0 only; CPU1 barred"** (`STAGE1-LATENCY.md` §10–11, `optimisation-register.md` header) is **stale**. CPU1 now runs at 372 MHz with a 60-minute soak.
3. **"SOLA experiment location unknown"** (`results-summary.md`, the earlier handoff) was wrong. It is `.agent-state/dsp-accelerator-372.md` in `openpocket-iolat` (untracked and git-ignored; now preserved under `evidence/`). It is the pitch-alignment dot-product probe (H2).
4. **"Nothing validated yet"** (`optimisation-register.md` §3 header) predates the validated O1/O2 results.
5. **Ranking conflict.** `openpocket-roadmap.md` ranks "separating I/O service from compute" first as the strongest latency candidate; the hardware test (L5) failed single-core, and the model gain needs CPU1 and an unresolved wake design. It is **demoted to DEFERRED (L4/L5)**. `optimisation-register.md` §4.7 puts `c1event` first; it faulted (K5). **Superseded.**
6. **Microbenchmark vs production.** The register estimated 4–12% from loop macros (assumed loop share) and microbenchmarks showed 2×. Production gain was 3% per kernel change, with some of it from compiler inlining. Treat microbenchmark ratios as upper bounds.
7. **Evidence-class mislabel.** `optimisation-register.md` §3.2 states "CPU1 only … not a general effects offload" correctly for UltraRig but §5.4's two-core split estimate (30–40%) is **HYP**, built on the CPU0-spin inference (X7) that was never timed.
8. **Clock default.** `ur-research` and v106 default to **396 MHz**, which is not qualified on the unit. Every validated result uses 372 MHz via a build flag. `main` (b5706c5) does not contain v106.
9. **The 54.84 ms figure** is not a pedal latency (L3).
10. **UltraRig attribution.** Several register entries in `optimisation-register.md` read as if loop and `madd` techniques came from UltraRig. They did not (H3). UltraRig contains no `madd.f` and only 2 `fmin/fmax`.

Document headers carrying these corrections are added to `openpocket-roadmap.md`, `optimisation-register.md`, `results-summary.md`, `technical-assessment.md` and `clock-stability.md` by reference to this register. Their detailed text is left in place as the historical record.

## 5. UltraRig-derived versus independently discovered

| Origin | Item | Outcome |
| --- | --- | --- |
| **UltraRig-derived (understanding only, no OpenPocket gain yet)** | Architecture, High pitch, clock ladder, supply sequence, lock design, memory layout | D1–D3, X1–X5, M1–M3, K1–K2 |
| **UltraRig-motivated experiment** | 64-frame I/O (candidate B) | Failed (L5) |
| **UltraRig-motivated experiment** | Raised supplies / 384–396 MHz | 384 passed, 396 failed (K3) |
| **UltraRig-motivated experiment** | CPU1 back-off, event wake, hardware lock | Crash n=1; fault; E2 never run (K5, X4) |
| **UltraRig-motivated experiment** | DC-DC mode, watchdog v2 | Built, never flashed (K4, K6) |
| **Independent OpenPocket profiling** | Loop primitives, half-band and ERB FIR, steady-output skip, profiler labels, irqstat, hwbench | **The only measured OpenPocket gains** (O1–O3) |
| **Platform characterisation (neutral)** | FFT/vector unit, dot-product probe | H1, H2 |

## 6. Branch audit and recommended separation (recommendation only; nothing changed)

`ur-research` (pushed, 45 commits over `main` at `04e298f`). Contents by category:

| Category | Contents | Recommendation |
| --- | --- | --- |
| **Validated improvement candidates** | `6d958b4`, `9c13689`, `ab22423` (engine, flag-guarded), `4fd1571` (unconditional, `px_audio.h`) | Cherry-pick into a small, separate PR branch off `main` after re-measuring a production build (no diagnostics). Take `4fd1571` separately: it sits beside research instrumentation in the same file |
| **Experimental firmware (guarded)** | `OP_IO64`, `OP_C1SYNC`/`E1`/`E2`/`E4`, `OP_C1DIAG`, `OP_C1STAT`, `OP_WDTV2`/`OP_WDTEXC`/`OP_WDTTEST`/`OP_RSTCLR`, `OP_REGDUMP`, `OP_VRAISE`, `OP_DCDC`/`OP_DCDC_ONLY`, `OP_HWBENCH`, `OP_IRQSTAT`, `OP_HWMATH_DIAG`, `OP_CLOCK_PROBE`; `hwbench.c`, `hwmath_diag.h`, `px_irqstat.h`; BSP changes (`fm1_cpu1.h` +305 lines, `fm1_sys.h`, `fm1_clock.h`, `fm1_irq.h`) | Keep on a research branch; do not merge. Confirm the default build is byte-identical to `main` plus v106 |
| **Unrelated or bundled changes** | v106 (396 MHz default) as base; research tool scripts; `px_uaudio.h`/`px_usb.h` edits (OP_UAUDIO-guarded); `tools/sim/px_engine.wasm.sources` | Review the v106 inclusion separately; v106 default clock is unqualified |
| **Raw measurements and docs** | `docs/research/io-latency/*`, `WL82-MATH-CAPABILITIES.md`, logs, `hwbench-*.json`, `irqstat-matrix-*.json` | Keep; they are the evidence base |
| **Private research material** | `docs/research/ultrarig/*` (assessment, reports, scripts, this register) | **Not for public release**: quotes and paraphrases a proprietary binary (PolyForm Strict). Move to a private repository or strip before any merge. The branch is already pushed to the public `daverage/openpocket` remote; owner decision required |
| **Local-only records (at risk)** | `.agent-state/` (git-ignored): `dsp-accelerator-372.md`, CPU1 bring-up logs, handoffs | Preserved under `docs/research/ultrarig/evidence/` in this commit |
| **Related branches** | `research/wl82-math` (merged into `ur-research`), `research/phase2-spectral-lowest` (same commit as the old `io-latency`; carries the untracked Phase 2 task spec) | No action without approval |

## 7. Lists

**Completed investigations:** D1, D2, D3, D5 (static), D8 (supporting), X1, X2, X3 (static), X4, X5, X6, X7, M1, M2, M3, M5, L1 (static), L3, H1, H2, H3, H4, K1 (sufficient), K2, K3, O3, O6.

**Rejected:** 64-frame single-core I/O (L5); USB-timer/audio priority change (X6); `madd.f` rewrite (O4); ERB RAM placement (M6); E2 hardware lock on the mailbox (X4); relocating allocator (M3); raised supplies as a fix (396 failed).

**Unresolved research questions:** the 27% claim (L2); UltraRig's typical startup phase, hence which of 3S/4S/5S occurs (L1 residual); silicon semantics of the CPU1 wake write and the cause of the `c1event` fault (X3/K5, hardware); control mappings beyond the mix law (D4 residual); audible behaviour (D6); K1 details (pass rule, state numerics, storage); consumers of Normal's period estimate (D5 residual); the 27,400-byte startup shrink (M4); whether DC-DC mode matters (K4); cause of the single `c1backoff` crash and the `c1event` fault (K5); the converter model and group delay; the patents' exact disclosure and any claim scope (R1); vendor decoder cross-check (pending).

**Validated improvements awaiting integration:** O1 (half-band unroll/`rep` and ERB FIR `rep`; opt-in flags off by default) and O2 (steady-output skip; unconditional). Measured combined −6.96% CPU1 job time at 372 MHz. Pre-integration conditions: re-measure without diagnostic flags, take the production default clock decision (372 vs v106's 396), and resolve audio-equivalence evidence on Poly Fuzz and Poly Octaves (host and kernel tests are bit-exact; USB captures were inconclusive).

**Deferred implementation candidates:** spectral/FFT pitch effect; hybrid delay-line/spectral pitch; accelerated alignment search (H2); two-core work split (X8); event-driven CPU1 (X3-dependent); 64-frame I/O redesign (L5); per-unit clock step (K7); DC-DC regulator mode (K4); watchdog capture (K6); Q15 SIMD kernels; compiler-flag study (O5); Roland spectral lowest-note reference model (R3).

## 8. Transferable techniques recorded (research only; none implemented, none validated on OpenPocket)

| Technique | Evidence | Why it may matter | Constraint |
|---|---|---|---|
| Coarse-to-fine period tracker (Normal): 11 coarse candidates 12 samples apart around the previous estimate, then stride-4 refinement and a sub-sample step; normalised correlation x64 stored as bytes; score penalises distance from the previous estimate | A flow, B purpose (`d5-high-aux-path.md`) | Bounds per-block cost and favours continuity of the estimate (pitch quality, CPU) | Consumers of the estimate untraced; no audible evidence |
| Distributed search workload: about 3 correlations per block, progress kept in state, hold-off after failure (2 blocks, 40 after repeated failures), silence floor | A | Flat, predictable CPU instead of a per-block peak (CPU utilisation, reliability) | Same |
| Shared input-history ring (2048 words, input >> 2) used by both Normal and High, so a mode change needs no new capture | A | Memory efficiency; seamless switching | Ring size tied to the lag range (12..1180) |
| Dry-mediated mode transition: dry copy, old mode faded to dry over 4 chunks, then new mode faded in over 4 (never two wet paths at once) | A | Click-free algorithm switches at the cost of one 128-word copy per chunk, no doubled DSP | About 21 ms transition at 48 kHz |

**Audio buffering latency versus tracker response time (do not conflate).** *Buffering latency* is how late a sample leaves relative to its capture: derived in L1 as k*S with S = 64 frames, 3S to 5S+ (4.0 to 6.67 ms+ at 48 kHz), independent of the tracker. *Tracker response time* is how long the pitch-period estimate takes to follow a change: a full coarse pass is 11 candidates at 3 per block, i.e. 4 blocks; at one tracker step per 128-frame block (2.667 ms, **assumed**: the call frequency per block was not proven) that is about 10.7 ms plus refinement rounds, a 2-block (5.3 ms) or 40-block (about 107 ms) hold-off after a failed measurement, and a correlation span of up to 800 samples of history with lags to 1180 samples (16.7 to 24.6 ms at 48 kHz). The tracker steers read positions inside Normal; it does not add buffering delay (A: it reads history, writes only state). Response time affects how quickly pitch follows note changes (quality), not the round-trip latency number.

## 9. Mission review (state of the whole register, 2026-12-05)

| Mission area | Established (grade) | Material open questions | Gate |
|---|---|---|---|
| **DSP quality** | D1-D3, D5: structure of Normal (time-domain, tracker) and High (real FFT 1024 @24 kHz, 512 hop, peak placement) and their switching; UltraRig has no transient detector in High (A, with index limits) | D4 control mappings (cents/window/blend/attack); consumers of the period estimate; **audible behaviour D6** | D4 static; D6 needs flash approval |
| **Pitch processing** | Host model D8 (supporting); H2 rejects accelerated alignment on present evidence; Roland lowest-note workstream not started | R1 patents unread; R2 prior-work reconciliation; D4 | R1 on owner's choice |
| **CPU utilisation** | O1+O2 validated (-6.96% / -9.08% at 372 MHz, independent of UltraRig); X1-X7: UltraRig DSP is task-level, ISR does no DSP, CPU1 is a split-layer helper; X3: wake chain understood | OpenPocket CPU0 spin (X7) remedy needs a working CPU1 (K5, hardware); X8 split design deferred | K5 hardware |
| **Memory efficiency** | M1/M2/M5: High context 36,512 B + 8 KiB ring, scratch sharing, OpenPocket 38-46 KiB RAM-code window free (not binding) | **M4** 27,400-byte startup shrink 13.1 vs 14 unattributed; run-time queue/ring memory of UltraRig not totalled per preset | static |
| **Latency** | L1: 3S-5S+ (192-320+ frames) vs OpenPocket 384; L3 round-trip baseline (44 ms of 54.84 ms is host); L4 avoidable wait modelled (1.45-2.90 ms); L5 candidate B failed single-core | L1 residual: typical startup phase (which k); converter delay; L2 27% claim | static (residual) / hardware |
| **Speed** | H1/H3/H4 (FFT/vector unit, loop primitives), O4/O5 | H5 other accelerators (low); O5 compiler flags (needs flash) | approval |
| **Reliability** | K2/K3 clock and supply; early CPU1 crashes were at 396 MHz; 372 MHz 60-min soak passed; K1 UltraRig strike/hold design understood | K5: one `c1backoff` crash, `c1event` fault record never read; K4 DC-DC, K6 watchdog never flashed | hardware, flash approval |

The remaining material questions fall into three groups: (1) **hardware-gated** (K5/X3 fault record and wake-bit test, D6, L2, K4, K6, O5): all need flash approval and are deferred; (2) **static and cheap** (D4, M4, L1 residual, D5 residual, K1 details): bounded, no flash; (3) **separate** (Roland R1/R2/R4). Nothing here requires a new development task.

## 10. Recommendation for the next research task

**D4: recover the control-to-coefficient mappings for cents, window, blend, attack and level (static, no hardware).** It is the only outstanding static item that bears directly on DSP quality and pitch processing, it is already in the register, and every other pitch conclusion (D5 residual, transient behaviour, how attack interacts with the tracker or the FFT frame) is currently capped by not knowing what those controls do numerically. Method: trace the descriptors at `0x66C2C` into the setter paths (`0x395FA-0x396C6`, `0x54594-0x546E4`, High's ratio load `0x40E52`), producing a table of control value -> internal constant, with units. Expected cost: moderate; the decoder and index exist.

Runner-up, with a specific justification for touching a completed item: **L1 residual (startup phase).** L1's result spans 3S to 5S+ (a factor 1.7), and the 27% claim and any latency redesign depend on which applies; tracing the startup order (when the output stream is enabled relative to the first input block and the 4th-callback rule, `0x97CCE`, `0x97E38`) could narrow it without hardware. Do it after D4 if the owner wants the latency roadmap tightened.

Not recommended now: M4 (low value), H5, K1 details, anything requiring flash.

## 11. Static phase closed

The static UltraRig research phase is closed on 2026-12-05. The consolidated, decision-ready view is `FINAL-DECISION-REGISTER.md`; it governs engineering priorities. Remaining items are hardware-gated or separate (G1, Roland).

## Governance (open, 2026-12-05)

- **G1 Publication review (OUTSTANDING; remediation plan written, not approved): see `G1-remediation-plan.md` (private, not in the repository).** `daverage/openpocket` is public. Commit `04e298f` (and `b5c0cd8`, already pushed on `ur-research`) contain UltraRig-derived analysis whose own text says it is private and not for publication without review. Do not push anything further. Separate later (no restructuring now): (a) UltraRig reverse-engineering evidence and binary-specific analysis -> private repository; (b) independent OpenPocket benchmarks/diagnostics -> OpenPocket research branches; (c) validated independent improvements -> production after review. Needs the owner's decision on whether to remove/rewrite the already-pushed commits.
- **Hold:** CPU1 hardware verification (wake bit, fault record, stack-limit experiment), phase-vocoder work, SOLA acceleration, production changes, public push.
