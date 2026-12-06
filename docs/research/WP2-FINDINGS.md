# WP2 findings: where the firmware spends its time

Branch `wp2-e3-e7-k6`, based on main 751e1a5. Three independent research flags, all default off; a build without them is byte-identical to main (`openpocket.bin` sha256 27ac21d2..., `BlackBox_1005.fwsc` 7247ec2a..., rechecked at the end). Details: `WP2-E3.md`, `WP2-E7.md`, `WP2-K6.md`. Raw logs: `docs/research/wp2/`.

All numbers: BlackBox, stock 360 MHz, CPU1 on, no USB reamp unless stated. Block = 128 frames; actual I2S rate is about 44,118 Hz, so the block period is 2,902 us (69,648 timer ticks).

## 1. Where the time goes

| preset | CPU1 job (RUN) | share of block | main contributors (share of block) |
|---|---|---|---|
| Ziggy | 1,721.6 us | 59.3 % | DRIVE 35, BST 5, FILTER 1 |
| Poly Fuzz | 1,258 us | 43.4 % | DRIVE 40 |
| Poly Octaves | 2,081.7 us | 71.7 % (worst window about 74 %) | PITCH 68 |
| Studio Clean | 150.9 us | 5.2 % | EQ 1 |

- **No late block on any preset, in any soak.** The block deadline is met with 26-95 % of the period spare. The worst case measured is Poly Octaves at about 74 %.
- **The DSP is on CPU1; CPU0 does not use that time.** CPU0 sits in the audio interrupt waiting for CPU1's job for the whole job: C0_WAIT is RUN - 1 us, C0_DEC is RUN + 5 us. The main loop on CPU0 only gets the remainder (1 - load) of each block.
- **CPU1 spins while idle.** It polls the mailbox continuously (C1_PICK 0.12 us), so "idle" is 28-95 % of the period burnt in a poll loop, not sleeping.
- **Fixed per-block cost.** Studio Clean (nearly nothing running) still costs 150.9 us on CPU1, 5.2 %. Block shares sum to 1 % there, so about 150 us is the fixed cost of the block path (`dsp_block` entry, buffers, dispatch, mix, limiter), not any effect. On heavy presets 3-18 % of the block is likewise not attributed to a named engine block.
- **Input/output conversion on CPU0 (ENC)** is 68.5 us (2.4 %), 110.8 us with USB reamp.
- **Jitter and scheduling are not a problem.** CPU1 pickup latency 0.12 us mean; GAP window maxima 2,905-2,907 us (2,915-2,919 us with USB reamp) against a 2,901.3 us mean, i.e. interrupt lateness of a few us.

## 2. Underused hardware

1. **CPU0, 59-72 % of every block on the heavy presets.** It spins in the audio ISR. The only DSP it does is ENC.
2. **CPU1 idle time**, spinning, 28-95 % depending on preset.
3. **Hardware the shipped effects do not use:** the FFT/vector unit (H1: real-512 in 15 us, but 108 us of the round trip is format conversion), `rep`/unrolled loops (H3: 1.4-2.1x on short loops), `madd.f` (no gain alone), Q15 SIMD (7x on FIR, integer only). Register entries H1/H3/H5. Not tested here.
4. **Clock**: 372/384 are available as headroom, 396 failed in earlier work. This is a reliability decision, not an optimisation, and is separate.

## 3. Ranked next optimisations

Estimates are from the measurements above, not from experiments.

1. **Two-core split of heavy chains (register X8).** Biggest lever. CPU0 is blocked for 59-72 % of the block on exactly the presets that are tight. Poly Octaves' 68 % PITCH is independent voices, so it can run partly on CPU0. An ideal split of Poly Octaves would take the worst block from about 74 % to roughly 40 % (the register's earlier 30-40 % figure is consistent). Real gain is lower: handover and a second sync per block cost something, and ENC (2.4 %) stays on CPU0. Needs a hardware A/B and a CPU1-fault-free soak. Largest effort and largest risk, so do it behind a flag.
2. **Shrink the fixed per-block cost (about 150 us, 5 % of the period on every preset, and more on presets with many small blocks).** The next step is one more E3 split inside `dsp_block` to say where the 150 us goes before touching it. Low risk, bounded gain: at most 5 points off every preset.
3. **Targeted DRIVE (Ziggy 35 %, Poly Fuzz 40 %) and PITCH (Poly Octaves 68 %) kernels.** These three blocks are 80-95 % of load on the presets that matter. Candidate techniques: `rep`/unroll, Q15 SIMD where precision allows. Caution from the register (O1): production kernel gains were far smaller than microbenchmarks. Do this per kernel, with E3 in place to measure each.
4. **Yield CPU0 during the wait.** Would give the main loop and UI time back; no change to audio headroom. Worth doing only if UI/Bluetooth responsiveness matters on heavy presets.
5. **Clock headroom (372/384).** A separate decision; not recommended as an optimisation until a qualification rule exists (K7).

Not recommended: FFT/spectral pitch from this data alone. The unit is fast, but format conversion dominates, and nothing here shows the block budget is the limit on any current preset.

## 4. What the instrumentation costs and where it stops

- **E3** (per-service timing): +1,692 B image, +868 B RAM code, +432 B RAM. CPU0 about 0.7 us and CPU1 about 0.4 us per block (0.024 % and 0.014 %). A/B on the pedal against plain main: load identical within 1 %. 600 s soak clean. Qualified image: BlackBox_1007.
- **E7** (read-only diagnostics): +960 B image, +12 B RAM code, +352 B RAM. Register values match the WP1 regdump (PLL1 field 268 = 360 MHz). One collection costs 52 us when idle (272-1,375 us wall when preempted). It raises the worst CPU1 pickup latency from 0.13 us to 5.8-10.8 us at 50 ms polling; GAP, ENC and RUN unchanged. 600 s soak clean with E3+E7.
- **K6** (watchdog capture v2): **a hazard as built; do not ship.** The normal image soaks clean, and a CPU exception (vector 1) is captured exactly (PC 0200D390, matching the production crash screen). But the interrupt-mode watchdog never resets: with CPU0 stalled, interrupts off and on, the pedal froze until a manual power cycle and the capture was lost. A crash record also survives a re-flash, so the next boot is safe mode and needs a power cycle. Integration decision: interrupt-mode stall capture rejected for production; `OP_K6` now arms in the production reset mode (`OP_K6_IRQ` gates the old behaviour; stall tests are a compile error); vector-1 capture retained; the reset-mode progress-record experiment stays deferred.

## 5. Limits of this evidence

- One BlackBox unit, stock 360 MHz, no heat or battery-level variation.
- Four presets measured in detail (52 exist); the heavy ones were picked, others may differ.
- Per-block shares come from 1,024-block windows spread over 7 PING pages, so words from different instants can differ by a window roll.
- Optimisation estimates in section 3 are projections, not measurements.
- Pedal restored after testing: BlackBox_1006 (known-good 26f17405), slot 26, USB audio on, reamp off; all 52 presets verified identical to the backup.
