# UltraRig Alpha 14 research: what was achieved and what made a real difference

> **Status note 2026-12-05:** the authoritative status, ranking and task register is [MASTER-REGISTER.md](MASTER-REGISTER.md). Where this document disagrees (stale CPU1 statements, rankings, 'nothing validated', SOLA location), the master register governs. Detail below is retained as the historical record.


Prepared 2026-12-04. Companion to [technical-assessment.md](technical-assessment.md) (what UltraRig does) and [optimisation-register.md](optimisation-register.md) (full evidence log). This page answers two questions only: what has the work achieved, and what has measurably improved OpenPocket.

## 1. Short answer

**Measured improvement to OpenPocket: one validated change set, on a research branch, not merged.** It is a 7–9% reduction in CPU1 job time on the heavy presets and 15% on a light one, bit-identical on the host, 0 late blocks, and it passed a 60-minute soak and three cold starts at 372 MHz. Source: `openpocket-iolat` `docs/research/io-latency/DSP-COST-372.md`.

**Everything else from the UltraRig comparison is understanding or measured negatives, with no change to the shipping firmware.** The two ideas UltraRig suggested most strongly (a 64-frame I/O service, and raised supplies for 384/396 MHz) were tested and did not deliver.

## 2. Improvements that made a real difference (measured on the BlackBox, 372 MHz, CPU1 on)

Branch `research/io-latency` in `openpocket-iolat`. **Not on main** (`b5706c5`); nothing is flashed to the production channel.

| Change | Commit | Measured effect | Equivalence |
| --- | --- | --- | --- |
| Half-band oversampling filter: strided 32-iteration hardware repeat / C unroll (opt-in) | `6d958b4`, `9c13689` | Ziggy job time −51 to −55 µs; four presets average −1.5% | Host engine byte-identical; target kernel bit-exact |
| ERB octave-bank FIR: hardware-repeat option | `ab22423` | Further −3.1% average; Poly Octaves −3.6% | 0 differing output words |
| Skip mute and fade passes on steady output blocks | `4fd1571` | Further −1.7% combined; Studio Clean −12.7% | 6,000 blocks matched, including mute, fade, clipping |
| **Cumulative image** | all three | **−6.96% combined, −9.08% average** over Ziggy, Poly Fuzz, Poly Octaves, Studio Clean. Ziggy 1764→1638 µs (median load 60→56%); Poly Fuzz −9.3%; Poly Octaves −4.6%; Studio Clean −15.2% | 435,200 host floats identical to original |

Costs: +812 B linked code, +412 B RAM code, no data RAM change. Qualification: 60-minute rotating-preset soak, 1,240,337 CPU1 jobs, 0 faults/rejections/late blocks, peak 72%; three cold starts passed. Target set beforehand was 6.06% (equal to a 372→396 MHz clock raise); it was met without touching the clock or supplies.

**Caveats.**
- Poly Fuzz and Poly Octaves USB-capture residuals were noisy even between repeats of one image, so audio equivalence there rests on the bit-exact host and kernel tests, not on the captures.
- The gain was attributed partly to the compiler inlining the repeat variant. C-only forced inlining gave 2.9% against repeat's 3.1%.
- Moving the ERB routine into RAM was 0.16% slower and was dropped.
- None of this came from copying UltraRig. The loop-overhead findings came from OpenPocket's own hardware benchmark. UltraRig does not use these techniques.

## 3. What the UltraRig comparison did and did not contribute

| Item | Outcome | Evidence |
| --- | --- | --- |
| Loop-overhead removal (`rep`, unrolling) | **Delivered** (section 2). Origin: OpenPocket's `hwbench`, not UltraRig | `hwbench-20261203` |
| `madd.f` in recurrences | **Rejected**: 0.77–1.0×, no gain alone | hwbench |
| Q15 SIMD FIR | 7× on the kernel; **not used** (no Q15 kernel in a shipping effect) | hwbench |
| 64-frame I/O with 128-frame DSP (UltraRig's I/O shape) | **Failed single-core**: no latency gain, silence on Ziggy. Needs a second core to help | candidate B |
| USB-timer / audio priority rearrangement | **Not worth doing**: USB ≤ ~1% of CPU0, ≤ 27 µs inside one audio run | irqstat |
| Raised supplies for 384/396 MHz | **Not adopted**: 384 passed on raised supplies, 396 failed at 513 s; levels exceed datasheet maxima. 372 kept | clock soaks |
| DC-DC regulator at unchanged levels | Built, **never flashed**; still hypothesis | `dcdc` images |
| CPU1 stability | `c1base` passed 10 min then 60 min + 3 cold starts on the cumulative image. The early 3-of-3 crashes were at the 396 MHz production default (see MASTER-REGISTER section 4.1); `c1backoff` crashed once; `c1event` (idle/wake) faulted at first sleep. Intermittent fault **still open** | c1sync logs, DSP-COST-372 |
| Hardware FFT unit | Measured (real-1024 36.4 µs; 33× over untuned C). **No shipped effect uses an FFT**, so no benefit yet | `55f7e8a` |
| FFT pitch (UltraRig High) | Assessed only; host model shows resolution against latency. No build | `pitch-feasibility.md` |
| Latency 27% claim | **Not reproduced or explained** | architecture.md |
| 54.84 ms round trip | ~44 ms is host/interface, so it is **not** a pedal baseline | STAGE1-LATENCY |

Findings that corrected our own earlier beliefs: the "DELAY 38%" profile label was stale (it was the octave fuzz drive block); CPU0 spends ~60% of a heavy preset spinning while CPU1 works; the profiler now reads block names from the pedal.

## 4. What the research achieved (understanding)

- Recovered UltraRig Alpha 14's architecture from the binary: startup and memory layout, I2S/DMA timing model, deadline recovery, CPU0/CPU1 task split, lock design, accelerator drivers, allocator, pitch Normal/High algorithms, clock ladder and supply sequence. Graded evidence in `architecture.md`, `pitch-shifter-pro.md`, `clock-stability.md`.
- Built and validated tooling: the PI32v2 decoder index with 11 jump tables, oracle checks, `audio-phase-check.py`, host and hardware benchmarks, PING/irqstat/hwbench readers.
- Characterised our hardware: clock tree, supply map, FFT/vector unit, loop costs, interrupt costs, CPU1 behaviour.
- Established which UltraRig ideas do **not** transfer, which is as useful as what does.

## 5. Open, not yet earned

- No UltraRig-derived technique has yet produced a measured OpenPocket gain. The gain in section 2 came from OpenPocket's own measurements prompted by the comparison.
- The largest potential lever, a real two-core split, is blocked by the unexplained intermittent CPU1 fault. Success so far is on one unit.
- The branch has not been merged or reviewed for main. Decision belongs to the owner.
