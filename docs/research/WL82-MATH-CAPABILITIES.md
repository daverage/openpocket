# WL82 / AC791N mathematics capability matrix (Phase 1, first pass)

Branch `research/wl82-math`, written 2026-12-02 from what this repository already holds. **Nothing here is new hardware work yet.**
The official AC79 SDK is not in this checkout and could not be found online (see "Web sources"), so every row that depends on it is *inferred* or *open*.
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

## Web sources read on 2026-12-02 (read-only; nothing copied into the code)

Searches did not find the AC79 SDK or its `apps/common/jl_math` (named in handbook section 6) anywhere public. Found instead:

**JieLi's own SDK for the AC792N** (Apache-2.0, a Gitee mirror, `embview/fw-AC792_SDK`, branch `release/AC792N_SDK_V3`; CPU platform dir `wl83`). A *sibling* chip of the AC791N/WL82, not the same one:
- `sdk/include_lib/media/hw_fft.h` (v1): `struct pi32v2_hw_fft_ctx { unsigned fft_config; const int *in; int *out; }`, `hw_fft_config(N, log2N, is_same_addr, is_ifft, is_real)`, `hw_fft_run(config, in, out)`. This is the same 3-word job `[config, in, out]` that the stock firmware uses here (handbook section 6), so on the WL82 the **FFT job layout is confirmed from the SDK, not only read from the firmware**.
- `hw_fft_ext_v2.h` (the AC792N's newer block): adds `is_int_mode` (32-bit **fixed** or 32-bit **float** data) and a float `scale_factor`; input 4-byte aligned. Sizes in its comment: **real** 16, 64, 128, 256, 512, 1024, 2048 and composites 20, 30, 40, 60, 80, 90, 120, 160, 180, 240, 320, 360, 480, 720, 960; **complex** 8, 32, 64, 128, 256, 512, 1024, 2048 and composites 10, 15, 20, 30, 40, 45, 60, 80, 90, 120, 160, 180, 240, 320, 360, 480, 720, 960. FFT and IFFT only: no complex multiply, MAC, magnitude or FIR in these headers.
- README: the AC792N has "hardware FFT, IFFT and matrix operations" (no names, opcodes or formats).
- `driver/cpu/wl83/asm/math.h`, `math_fast_function.h`: *software* fixed-point cos, sin, atan2, exp, log, sqrt, complex abs, div, tanh, sigmoid, with explicit Q widths. Not accelerator interfaces.
- **Not found**: the register addresses, the dot-product opcode `0xAA1`, the 8-word command, any matrix command, completion bits. `sdk/src` is 404; the driver sources are in prebuilt `.a` libraries. Not yet read: `sdk/include_lib/driver/cpu/wl83/asm` (gpu, power, `cache.h`, `clock.h`), the doc site's module-example pages.

**pi32v2 instruction set** (kagaimiq/jielie, `cpu/pi32v2.md`; partial, and names no chip, so that it is the WL82's core is inferred):
- 16 GPRs; any even/odd pair is a 64-bit register and replaces the accumulator; saturating arithmetic; `ins1 # ins2` parallel issue; `rep` hardware loops (register-count and 16-bit immediate forms).
- MAC forms: 16x16 into 32 bits (`r0 += r0.l * r0.l`), dual 16x16 (`*|*`) with `(ssat)`/`(usat)`, 32x32 into a 64-bit pair (`r1_r0 += r0 * r0`), memory-fed MAC (`r1_r0 += [r0 ++= r0.h]*[r1 ++= r1.l]`). Suffixes `(ssat)`, `(usat)`, `(rnd,savg)`, `(v)` (vector), `sat16`, `clz`, `abs`, `umax/umin`, integer divide.
- **No float, reciprocal, square-root or FFT instructions are listed**, but the page's mnemonic tables contain unidentified rows (`???`) and it does not cover float at all, whereas our own measurements show a working single-precision FPU with `-mfprev1` (handbook section 1). Treat the page as incomplete, not as proof of absence.
- Other leads, not read: Quarkslab (Cauquil, SSTIC 2026) on pi32v2 for the AC6958 with a Ghidra SLEIGH spec; Faraday Security's AI-recovered ISA spec.

### Rows this changes
| Row | Was | Now |
| --- | --- | --- |
| FFT job layout (3 words, `[config\|1, in, out]`) | confirmed (stock firmware read) | **confirmed twice** (stock firmware, and SDK `hw_fft.h`) |
| FFT sizes | open | **confirmed for the AC792N**: real 16..2048 powers of two plus composites; complex 8..2048 plus composites. **Open for the WL82**: must be tried on the pedal. |
| Float-mode FFT (`is_int_mode`, `scale_factor`) | open | present on the AC792N (v2); **open** on the WL82, whose stock firmware uses the fixed-point (v1) form with block floating point |
| 64-bit accumulate, saturating, parallel-issue MAC on the CPU | inferred | **confirmed** (ISA notes; consistent with our measured 2-cycle 64-bit multiply-add) |
| CPU hardware reciprocal / sqrt / rsqrt | unsupported | still unsupported; the ISA notes list none |
| Vector opcodes beyond `0xAA1` (complex MAC, magnitude squared, add, sub, FIR, matrix) | open | **open**: only the AC792N README says "matrix operations"; no public opcode list |

## Next steps for Phase 1
1. Read the remaining AC792N paths and the doc site's module-example pages for the math/FFT driver; try the JieLi AC79 SDK's own repositories by name.
2. On the pedal: scan the FFT block with `hw_fft_config` words for sizes 8..2048 (in a test build, with the boot self-test pattern) to see which sizes the WL82 accepts, the cycle cost of each, and the numerical error against the float reference.
3. On the pedal: try other command words in the dot-product command format (guided by `0xAA1`) only with a bounded timeout and a watchdog, as a test image, never in the product firmware.

---

## Primary source: the AC79 SDK `apps/common/jl_math` (read 2026-12-02)

**Pin.** GitHub mirror `msr002/fw-AC79_AIoT_SDK`, branch `release/AC79NN_SDK_V1.2.0`, commit **`e30b1ee375d1f2993fc23bf92c8b99006a6e5f9d`** (committed 2026-06-09). File hashes (SHA-256, first 12 hex) of the copies read:
`fftvec_math_drv.h` 660fc6a976d2 (206 lines), `jl_fft.c` 8e25860903d4 (1729), `jl_math.c` 311e6aff4654 (1175), `nn_function_vec.c` 2513f3e81545 (561), `nn_function_vec.h` 480712e0a667 (109), `flfft_core_pi32v2.c` 13613b02a0c3 (169).
Not checked: that the official Gitee repo (`Jieli-Tech/fw-AC79_AIoT_SDK`) and the TuyaOpen mirror hold identical bytes. Only the GitHub mirror was fetched; line numbers below are for the pinned copies.

**Licence.** The repository root `LICENSE` is the standard Apache License 2.0 text. **None of the six files carries its own copyright or licence header** (searched for "copyright" and "license"). So they are under the repository licence as a matter of the repo's terms, and the SDK README's own notice has not been read; the mirror is a third party's redistribution. OpenPocket's rule: use the facts (bit fields, sizes, scaling) and write original code; copy no SDK source. (The handbook already credits the Apache-2.0 `jl_math` layout for the dot-product command.)

### What the files establish (all **confirmed from primary source**, not yet measured on this pedal)

| # | Fact | Where |
| --- | --- | --- |
| 1 | FFT job = 4-word context `hwfft_ctx_t { con, iadr, oadr, null }`. Vector job = 8-word `hwvec_ctx_t { con, xadr, yadr, zadr, config0, config1, config2, null }`. | `fftvec_math_drv.h` 4-9, 93-102 |
| 2 | **The historical `0xAA1` is `VECZ_S32 \| VECY_S32 \| VECX_S32 \| VEC_ACC \| VEC_REAL_MUL_MODE`** = `0x800 + 0x200 + 0x80 + 0x20 + 0x01`. Verified arithmetically. Positive control for Phase 2. | `fftvec_math_drv.h` 105-116, 129, 133 |
| 3 | Vector `config0 = q<<24 \| nloop<<12 \| nlen`, `config1 = z_inc<<20 \| y_inc<<10 \| x_inc`, `CONST` register for constant operands, `CADR` = context address. | `jl_fft.c` 929-947 |
| 4 | Submission: `CADR = &ctx; CON = (nbatch<<8) \| (1<<6) \| (vector<<3) \| (IE<<2) \| 1`. **Bit 3 selects vector (1) or FFT (0)**; **bit 2 is an interrupt-enable** (the SDK keeps `FFT_ISR_IE 0` and polls); bit 7 = done, cleared by writing bit 6; **bits 15:8 = number of contexts in the batch**. Our `0x149` and `0x101` are exactly vector and FFT with nbatch 1. | `jl_fft.c` 13, 679-700, 941-955 |
| 5 | **FFT and vector share one block and one `fft_lock` spin lock** (one `CADR`/`CON`). The SDK serialises both with it. | `jl_fft.c` 9, 681, 836 |
| 6 | **`nbatch > 1`**: `hwfft_exec_batch` runs an array of contexts with one submission. Untested here; could amortise the setup. | `jl_fft.c` 679-688 |
| 7 | Real and complex FFT/IFFT configuration words for the WL82, with the SDK's own cycle comments. Sizes: complex 10, 15, 20, 30, 32, 40, 60, 64, 80, 120, 128, 160, 240, 256, 320, 480, 512, 960, 1024, 2048; real 20, 30, 40, 60, 64, 80, 120, 128, 160, 240, 256, 320, 480, 512, 960, 1024, 2048. Tables `complex_tab`, `real_tab` (list FFT and IFFT in pairs; the CPU_WL82 path picks them). | `fftvec_math_drv.h` 11-50, 54-87; `jl_fft.c` 55-139, 302-331 |
| 8 | Config word layout: `(last_div<<28) \| (N<<16) \| (log2-ish<<8) \| (fft5<<13) \| (fft3<<12) \| (fft4_div4<<4) \| (ifft<<2) \| (real<<1) \| same_addr`. Bit 0 = in-place. | `fftvec_math_drv.h` 53, 89 |
| 9 | Indicative cycle counts in comments (the SDK does not say whose cycles): complex 128 1660, 256 3456, 512 7780, 1024 16262; real 128 912, 256 2061, 512 4239, 1024 9333, 2048 19351; non-power sizes 120 1778 / 934, 240 3336 / 2155, 480 8023 / 4073, 960 15469 / 9480. A real transform costs about 55-60 % of the complex one. | `fftvec_math_drv.h` 29-47, 66-86 |
| 10 | **IFFT gain is not always 1.** Comments: `x 1` for 32, 64, 128, 256, 512, 1024, 2048; `x 1.125` for 10, 20; `x 1.25` for 40, 80, 160, 320; `x 1.875` for 15, 30, 60, 120, 240, 480, 960. The SDK compensates after the transform (`hwfft_ifft_scale`): `nfft % 15 == 0` times 1118481 >> 21 (= 1/1.875); `nfft % 10 == 0` times 1677722 >> 21 (= 1/1.25); the old value `1864135` (= 1/1.125) is commented out. **The compensation for 10 and 20 points does not match the stated 1.125**: to be measured, not trusted. Power-of-two sizes need none. | `fftvec_math_drv.h` 12-50; `jl_fft.c` 761-777 |
| 11 | Real FFT output has N/2+1 complex bins (N+2 ints); an inverse real FFT takes N+2 ints. In-place needs the buffers sized N+2. | `jl_fft.c` 32, 40, 576-600 |
| 12 | `hwfft_fft_f32` / `hwfft_ifft_f32`: **the transform is integer**; floats are converted in (`ftoi`, round to even, times `scale`) and out (`itof`, times 1/scale) by two small assembly hardware loops (`fast_f2i`, `fast_i2f`). So **there is no float hardware FFT on the AC79/WL82 in this source**; the AC792N float mode (`is_int_mode=0`) is not assumed. | `jl_fft.c` 624-674, 795-816 |
| 13 | The conversion loops are `rep N { load; itof; mul (f); store }` and `{ load; mul (f); ftoi(even); store }`: the CPU has `itof`, `ftoi(even)` and a float multiply with an `(f)` suffix. Per-element cost to be measured. | `jl_fft.c` 628-673 |
| 14 | Data and context addresses **must be in internal RAM** (`hwfft_ctx_t` and the buffers). On WL82 the SDK uses the caller's buffer directly if it is below `__NONCPU_ADDR__`, else copies into its `.fft_data` section. | `jl_fft.c` 676, 850-893 |
| 15 | Vector operations the SDK wraps: real/complex add, sub, multiply (q shift), MAC, MSC, dot product, sum, sum of squares (`qdt`, `qdtsum`), multiply by constant, MAC/MSC with constant, max, min; complex multiply with `X_CONJ` / `Y_CONJ`; 64-bit output (`VECZ_S64`) for complex square. Operand widths 8/16/32 bits (x, y), z 8/16/32 (64 for complex square); `VEC_MAC32` is 32-bit only; `VEC_RES_NEG_ZERO` (ReLU). Documented result: `z = saturated(y*x / 2^q)` with `-32 < q < 31`. Rounding mode is not stated. | `fftvec_math_drv.h` 105-142, 167-204; `jl_fft.c` 970-1130 |
| 16 | Matrix-style routines for neural-network layers: `vector_real_zs32_matrix_ys8_xs8`, `..._ys32_xs16`, `..._ys32_xs8` (the layer/loop/stride form we used for NAM). | `nn_function_vec.h` 11-17; `nn_function_vec.c` 17-80 |
| 17 | Software-visible flags borrowed from unused hardware bits: `VEC_CPY_REAL_OR_VEC` (bit 31), `VEC_ZPTR_CPY` (30), `VEC_ZPTR_CPY_DOT` (29), `VEC_YPTR_NOCPY` (28), marked "just for mark". These are **buffer-management flags and must never reach `CON`/the command word**; the hardware command bits are those in lines 105-135. | `fftvec_math_drv.h` 138-142; `jl_fft.c` 847-927 |
| 18 | Higher-level examples built on the vector block: complex multiply, conjugate multiply, complex MAC, complex magnitude-squared sum, vector scaling, gain-weighted add, windowed add, dot products (`AISP_TSL_cmac_vec_32x32`, `..._cmul_vec_32x32`, `..._addWithGain_vec_32x32`, `..._cmul_real_32x32/32x16`, `JL_addwin`, `jl_vector_multadd`). | `jl_math.c` 22-830 |
| 19 | The SDK's waits are unbounded `while ((JL_FFT->CON & (1<<7)) == 0);`. OpenPocket must not copy that: a bounded poll with a quiescence check. | `jl_fft.c` 685, 697, 954 |
| 20 | `flfft_core_pi32v2.c`: a float-FFT wrapper that finds the block exponent (`find_max_exp`), scales to a fixed `dest_exp = 15` and calls `jl_fft_N` / `jl_ifft_N` on the integer hardware: block floating point around an integer FFT, as the stock firmware does. | `flfft_core_pi32v2.c` 1-169 |

### Revised matrix rows (replacing the "open" rows above)

| Row | Tier now |
| --- | --- |
| FFT/IFFT sizes on the **WL82** | **confirmed in the WL82 code path** (`CONFIG_CPU_WL82` tables): the lists in fact 7. **Measured:** none yet. |
| Vector command words other than `0xAA1` | **confirmed documented** (facts 1-4, 15, 18); never run by OpenPocket. We run only documented configurations. |
| FFT float mode | **unsupported in the WL82 path** (fact 12); AC792N `is_int_mode` not assumed |
| Command batching (`nbatch`) | **documented**, untested |
| Completion | polling confirmed; interrupt-enable bit documented (CON bit 2), handler path unknown |
| FFT and vector concurrency | **one shared block, one lock** (fact 5): no concurrent FFT and vector jobs; the CPUs may work meanwhile |
| Rounding and saturation | saturation documented for vector ops; FFT rounding, per-stage scaling and overflow behaviour **open** until measured |
| Accelerator clock domain vs CPU clock | **open** (cycle comments do not say; measure at 360 and 396 MHz, the 24 MHz TIMER4 giving absolute time) |

## Phase 2, revised (hardware tests use only documented configurations)

1. **Positive control**: the `0xAA1` dot product against the C result (several lengths and `q`); a failure here stops everything else.
2. **FFT/IFFT 512 and 1024**, complex and real, power-of-two first: the SDK's words, in-place and out-of-place. Measure per size: isolated hardware time (TIMER4), cycles at the running clock, forward gain, IFFT gain and round-trip error, error against a float reference FFT (dB below the peak), behaviour at input amplitudes that probe headroom (small, nominal, near-full), and the output buffer layout (N+2 ints for real).
3. Then the other documented sizes, one at a time, the non-power sizes last, **checking each IFFT gain** against fact 10.
4. **Conversion cost**: `fast_f2i`, `fast_i2f` (written independently, same operation) timed separately from the transform, and the float-in/float-out path end to end against the CPU float FFT.
5. **Asynchrony**: submit, do independent CPU work, then poll; measure the CPU work done per transform, command submission cost and completion latency. `nbatch` 2 and 4 against separate submissions.
6. **Memory**: ordinary SRAM first; cache-way RAM only after the ownership audit (who else maps `0x1F28000`: `px_cacheram.h`, the retired NAM buffers).
7. **Safety**: every wait is bounded (counted polls and a TIMER4 limit); on a timeout the diagnostic writes `CON = 0`, checks bit 7 and the busy state, and refuses to reuse the buffers or the block until it reads idle; the product firmware never does this.
8. Compare 360 and 396 MHz by running the same image with `OP_CPU_MULT=270`.
No NAM or retired pitch code is restored; nothing here is an effect.

## Measured on the pedal: hwmath-diag build 1007 (BlackBox, 396 MHz, 2026-12-03)

Source: `firmware/hwmath_diag.h` (test channel only, documented job layouts only), raw output `docs/research/hwmath-diag-1007-results.txt`, read over USB with `tools/research/hwd_read.mjs`. One run, one unit.

| Item | Measured |
|---|---|
| Dot product 0xAA1 | exact vs C; 256 pairs 2.7 us (about 4 cycles per multiply-add) |
| Complex FFT 512 / 1024 | 29.9 / 58.3 us out of place; 1024 in place 71.8 us (slower) |
| Real FFT 512 / 1024 | 15.0 / 36.4 us |
| Gain and precision | forward and inverse gain exactly 1 (no scaling); error -123..-128 dB vs a float DFT; round trip -126..-128 dB |
| Headroom (complex 512 forward) | fine to an input peak of 2^22; wraps at 2^26 and above (random full-band input) |
| Complex multiply (z = y*x >> q, not conjugated) | exact (max error 1 LSB); 36: 0.83 us, 144: 3.0, 288: 5.95, 1152: 23.4 (about 20 ns, 8 cycles, per value) |
| Complex squared magnitude | exact up to 288 values; 36: 0.50 us, 144: 1.58, 288: 3.04 (about 10 ns per value) |
| Job length limit | 1152 complex values (2304 ints) gave a wrong magnitude result: only 128 values done, which fits a length field that wraps at 2048. Split jobs below 2048 ints |
| Batch of two 512 FFTs | 59.75 us, the same as two single starts: no gain from batching |
| CON = 0 during a job | does not stop it: at 2, 10, 20 and 40 us all 2048 output words were still written, equal to a full run. CON reads 0x10000 straight after the write and 0x10080 later (bit 16 looks like a busy flag, a guess). A timed-out job's buffers must not be reused until it has finished |
| Done flag | CON = 0 does not clear it; write 0x40 first, or the next job appears to finish in 0.04 us without running |
| CPU speed while the block works | register loop 100%, RAM-reading loops 97% (the block ran 67 FFTs in 4 ms): little contention |
| End to end, real 1024 frame (window, float to int, forward, inverse, int to float) | 185.6 us, 6% of a 2.9 ms block; of that 64.7 us input conversion, 36.4 forward, 36.4 inverse, 44.0 output conversion |
| Same frame, plain C float FFT + IFFT on the CPU (flash code, not tuned) | 2411 us (83% of a block) |
| Low level signal | amplitude 0.001 (-60 dBFS) at the fixed 2^21 scale: -64 dB error against the signal; 0.5: -118 dB |
| Safety | no guard-word damage; stack use under 512 B beyond the start frame; longest job 71.8 us |

Reading: the block is fast and clean for FFTs, and cheap beside the CPU, but conversions between float and integer cost more than the transforms in a spectral frame, and the CPU baseline is untuned, so the 13x figure overstates the practical gain. Not measured: an optimised CPU FFT, the vector multiply on small batches inside a real effect, any pitch or effect code.
