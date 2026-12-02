# WL82 / AC791N mathematics capability matrix (Phase 1, first pass)

Branch `research/wl82-math`, written 2026-12-02 from what this repository already holds. **Nothing here is new hardware work yet.**
The official AC79 SDK is not in this checkout, so every row that depends on it is *inferred* or *open* until the SDK is read.
Tiers: **measured** (seen on a BlackBox, with the number), **confirmed** (read in the shipped stock firmware or SDK code we hold, not timed),
**inferred** (reasoned from the above), **open** (unknown), **unsupported** (tried or read, does not exist).

## Baseline checked against the checkout (2026-12-02)

| Assumption in the brief | Result |
| --- | --- |
| BlackBox at 396 MHz | **True, and now the default** (v106, commit `06e87d8`). TIMER4-timed: a 9.0-cycle loop, 1M iterations, 600,001 ticks at 360 MHz, 545,455 at 396 MHz (396.0 MHz). |
| 9-10 % lower DSP load | **Measured**: slots Gig 22->20, Ziggy 64->58, Acoustic 32->28, Acoustic 52->48 (`dsp`, ratio 0.88-0.92, expected 0.909). |
| POLY OCTAVE 2 replaced POLY OCTAVE HQ | True (v105, PITCH type 4). `WHATS-NEW-v105.md`: about 63 % on a BlackBox at 360 MHz, all knobs 50 %. Re-measure at 396 MHz in Phase 3. |
| 44.1 kHz, 128-frame blocks | True: `px_audio.h` "block of 128 frames = 2.9 ms", processed in the I2S interrupt. |
| NAM used the vector unit with CPU and unit in parallel | True, removed in `548ab03` ("Synth v70 stage 2"). Last copy: `git show 548ab03^:engine/px_nam.c` (5,792 lines; the unit's code at line 4169). |
| v75 phase vocoder | It arrived in v76 (`WHATS-NEW-v76.md`) and POLY SHIFTER left it in v96 for the filter bank: 1024-point peak-locked vocoder (Laroche and Dolson 1999), 17 ms latency, 26 % of a block on a BlackBox, 29 KB pool RAM. `docs/EFFECTS-REVIEW.md`, `docs/POLY-SHIFTER.md`, `tests/engine/pv_test.c` (check in git history). |

## The vector / FFT block at `0x1EE0400`

| Capability | Tier | Evidence |
| --- | --- | --- |
| Registers CON `0x1EE0400`, CADR `0x1EE0404`, CONST `0x1EE0408`; start `CON = 0x149` (stock FFT jobs `0x101`); done = CON bit 7, cleared by writing bit 6 | measured | handbook section 6; `px_nam.c` lines 4193-4216 |
| Runs beside the CPU (asynchronous) | measured | NAM layers split in two halves: unit does one, CPU the other |
| Dot-product command `0xAA1`: 8 words, 32-byte aligned; x, y, z 32-bit; `z = sum(x*y) >> q`; `nloop` dot products of `nlen` pairs; byte strides for x, y, z | measured | handbook section 6, from SDK `apps/common/jl_math` (Apache-2.0) |
| Throughput about 4.8 cycles per multiply-add, about a good CPU loop; the gain was overlap, not speed | measured | NAM.md |
| Inputs placed in cache-way RAM (`0x1F28000`) avoid SRAM contention with the CPUs | measured | handbook section 6 |
| Start-up self test against C, 400,000-poll timeout, 1 LSB tolerance, C fallback | measured (practice) | `px_nam.c` |
| FFT mode: 3-word job `[config|1, in, out]`, fixed point with block floating point (shift clamped -24..+18) | confirmed (stock firmware read) | handbook section 6; **sizes supported: open** |
| FFT used in hardware only when the caller runs on CPU1 in the stock firmware | confirmed | handbook section 6 (reason open: contention or a resource rule) |
| Real/complex vector add, subtract, multiply, complex MAC, magnitude squared, FIR, reciprocal, rsqrt commands | **open** | the SDK's `jl_math` opcode list must be read; only `0xAA1` was ever used |
| Operand widths, accumulator width, Q formats, rounding, saturation (other than "32-bit x, y, z, shift q") | **open** | SDK |
| Command setup cost, completion by interrupt instead of polling | **open** (polling measured; interrupt unknown) | |
| Whether the unit can be used by both cores at once, and conflicts between FFT and vector commands (one CON register suggests one owner) | **open**, inferred single owner | |
| Clock domain of the unit relative to the system clock | **open** | must be timed at 360 and 396 MHz (Phase 2) |
| CORDIC (`copex`, SDK `tanh_float`) | measured: no faster than a rational tanh | handbook section 6 |

## CPU (pi32v2, two cores)

| Capability | Tier | Evidence |
| --- | --- | --- |
| Hardware single-precision float, only with `-mcpu=r3 -mfprev1` | measured | handbook section 1 |
| Float add / multiply 2 cycles, float divide 4, 32x32 multiply and 64-bit multiply-add 2, load 2, store 1.5, ALU 1, taken branch 6.4, call+return about 90 (a timer tick is 15 cycles) | measured at 360 MHz (v40.4/40.5) | handbook section 1; cycles are unchanged at 396 MHz, the time per cycle shrinks |
| Hardware loops `rep N {...}`, bodies up to 32 bytes fetch nothing after the first turn | measured | handbook section 1 |
| Two instructions issue together (32-bit multiply-add with a 16-bit load); load-use stall 1 cycle | measured | handbook section 1 |
| Integer and float divide slow; 64-bit divide missing from the runtime | measured | handbook section 1 |
| Hardware sqrt, reciprocal, rsqrt instructions | **unsupported** as far as the code shows: "no hardware sqrt", libm is `firmware/px_math.c` | task brief: confirm in the ISA / disassembly |
| Cache: data cache serves flash only, no cache in front of SRAM; instruction cache shared by both cores; RAM code fetched at about 1.5 cycles/word against 1 from the cache | measured | handbook section 1 |
| Cache-way RAM available as data RAM (28,672 B in the test build, `px_cacheram.h`) | measured | build report "cache RAM 0 of 28672 B free" |
| Cores do not slow each other's memory accesses | measured | handbook section 1 |
| Second core: pipeline stages PRE/NAM/POST, one block later than single core | measured | `tests/engine/pipe_test.c` |

## What is still needed (Phase 1 is not finished)

1. Read the AC79 SDK `apps/common/jl_math` and the FFT driver (opcode table, sizes, Q formats, rounding) and the AC791N documentation, to turn every **open** row into confirmed or unsupported.
2. A pedal run of each command found (Phase 2 harness), at 360 and 396 MHz, with TIMER4 and the core performance counters (`fm1_perf.h` in the BSP).
3. Recover from `548ab03^` the rest of the NAM accelerator method (`fm1_vec.S`, `tools/gen_rdq.py`, `tests/engine/hand_test.c`, the emulator `PXN_EMUVEC`) and reuse its self-test and emulation pattern.
4. Re-profile at 396 MHz: POLY OCTAVE 2 (63 % at 360 MHz), POG OCTAVE HQ.

No NAM effect is reintroduced; only its hardware method is studied.
