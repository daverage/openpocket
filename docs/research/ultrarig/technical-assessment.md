# UltraRig Alpha 14 technical assessment

> **Status note 2026-12-05:** the authoritative status, ranking and task register is [MASTER-REGISTER.md](MASTER-REGISTER.md). Where this document disagrees (stale CPU1 statements, rankings, 'nothing validated', SOLA location), the master register governs. Detail below is retained as the historical record.


Private. Prepared 2026-12-04 from the existing research record. **This is an investigation deliverable. It makes no implementation decisions.** Nothing was flashed, no OpenPocket production code changed, and no UltraRig code is reproduced. Detailed evidence sits in the linked reports; this document consolidates, grades and compares it.

Subject: UltraRig Alpha 14 Black Box application (decoded SHA-256 `599d9537…6bd5`), M-VAVE BlackBox, AC79/WL82 (PI32v2, two cores). OpenPocket comparison: reviewed main `b5706c5`, v106 clock branch `06e87d8`, hardware measurements from `openpocket-iolat` and `research/wl82-math` (`55f7e8a`).

## 0. Evidence classes

The mission's four classes, mapped to the labels used in the older reports:

| Class | Meaning | Older labels |
| --- | --- | --- |
| **FW** | Directly verified firmware behaviour (read in decoded code or data) | A, OBSERVED, CONFIRMED |
| **HW** | Independently verified hardware behaviour (timed or read on our pedal) | MEASURED-HW |
| **INF** | Inferred algorithmic or architectural behaviour | B, INFERRED, ESTIMATE |
| **HYP** | Unverified hypothesis | U, HYPOTHESIS, OPEN |

The developer's own release claims (27% lower latency, one-third more free CPU on Tank, less interruption while saving) are **claims (C)**, not evidence. None has been reproduced.

## 1. Summary

1. **UltraRig's quality and efficiency come mostly from architecture and platform configuration, not from exotic arithmetic.** Its DSP path is scalar float and fixed-point C-level code from the same vendor compiler. It uses no `madd.f`, only 2 `fmin/fmax` and 44 SIMD-multiply forms in 233,049 reachable instructions (FW). The hardware FFT serves two effects only. The vector MAC serves only its neural-capture subsystem, which OpenPocket deleted.
2. **Its High pitch mode buys quality with more work and more latency, not less.** It is a half-rate (24 kHz) real-1024 peak-region spectral shifter with 512-sample hop, about 42.7 ms of frame span, hardware FFT jobs and CPU peak/phase/placement work (FW). That is a different engineering point from OpenPocket's low-latency delay-line shifter, not a cheaper version of it.
3. **Its Normal pitch mode is the same family as OpenPocket's current shifter.** It is a full-rate two-tap fractional variable delay with crossfade (FW). It is shared with Whammy and Doubler. Little transferable DSP advantage is expected there.
4. **The largest verified structural differences are execution architecture and clock/power management.** These are 64-frame I/O services with 128-frame processing in an RTOS task, per-core idle, a per-unit tested clock ladder, a DC-DC supply at raised levels, and two cores that run stably at 396 MHz.
5. **The headline 27% latency claim is not explained by anything found.** The matched I2S configuration, priming and skip reserve are identical between 13.1 and 14. Only conditional late-refill and counter realignment differ, and their incidence is unknown.
6. **UltraRig is not superior everywhere.** It runs the chip well above its 320 MHz datasheet rating on supplies above two datasheet maxima. Its High pitch mode adds ~43 ms of delay. Its CPU1 is not a general effects offload. Its memory scheme relies on a relocating allocator that OpenPocket has no need for.

## 2. DSP algorithms

### 2.1 Pitch Shifter Pro (effect type 29) — full detail in [pitch-shifter-pro.md](pitch-shifter-pro.md)

| Aspect | UltraRig Normal | UltraRig High | OpenPocket now | Class |
| --- | --- | --- | --- | --- |
| Family | Time-domain variable delay, two fractional read taps, linear interpolation, smooth crossfade | Frequency-domain peak-region translation with inter-frame phase | Time-domain variable delay (v104+), shared with WHAMMY | FW |
| Rate | Full rate | **Half rate**: FIR decimate by 2, 24 kHz internal, FIR interpolate back | Full rate (44.1 kHz) | FW |
| Frame / hop / overlap | 2048-word ring, window 10–27 ms | 1024 real FFT, hop 512, 2× overlap, raised-cosine window (Q30) | n/a (old vocoder: 1024/256, 4×) | FW |
| Bin spacing | n/a | 23.4375 Hz (42.7 ms span, 21.3 ms hop cadence) | old vocoder 43.1 Hz | FW |
| Transform | none | Hardware real-1024 forward and inverse, staged over callbacks | none (diagnostic only) | FW |
| Peak picking | n/a | Beat two neighbours each side, floor from max and headroom, **bins ≥ 2, ≤ 40 peaks**, lower and upper ranges in separate stages | v75: same neighbour rule, no cap known | FW |
| Magnitude | n/a | `max(|re|,|im|) + min(...)/2` approximation | float | FW |
| Frequency estimate | n/a | CORDIC-like fixed-point angle (32-bit full-turn), phase difference minus hop advance, bounded fractional correction → Q16.16 source-bin position | wrapped phase difference | FW |
| Translation | n/a | Position × Q16.16 ratio; region built around the peak with **nine-tap fractional placement kernel**, additive complex writes, explicit near-DC handling, destination phase continued from stamped history | integer bin shift, v75 overwrote overlapping regions | FW |
| Phase coherence | n/a | Per-peak stamped phase and frame tags distinguish current from stale history | shared rotation per peak region | FW |
| Transients | Search/envelope state steers taps; conditional resets | **No per-peak transient reset found in the FFT loop.** An auxiliary time-domain path with peak/envelope/correlation state and an optional post-process exists; its detector-to-output policy is unresolved | v75 global energy-jump reset | FW (policy: HYP) |
| Headroom / scaling | Input shifted down 2 bits in ring | Input >>2, clamp ±(2²⁵−1), OR-mask of current and previous hop picks a **block-floating common shift** for the transform; exponent adjusts floor and inverse gain | float | FW |
| Output | Same loop mixes dry/wet | Inverse → scale → add into 2048-word OLA ring, consumer clears slots, wet/dry gains ramped across output samples | float OLA | FW |
| Mode change | n/a | Dry block saved in shared scratch, sample ramp over a multi-block transition; resource admission check before initialising | fade/rebuild | FW |

Algorithmic latency of High: about 42.7 ms of analysis span at 24 kHz, plus converter and I/O. This is derived from the verified frame size and hop (FW → INF for the audible figure).

**Not established:** the full control-to-coefficient formulas for cents and window; the auxiliary time-domain path's role; how Normal and High are blended after the mix (a conditional pass through Normal follows High's mix); audible low-E behaviour. These need black-box audio measurement of the pedal (§8), not more static analysis alone.

### 2.2 Other DSP

- **Cabinet IR (type 7):** real-256 forward and inverse per 128-sample block through the hardware FFT, conditional on resource availability (FW). OpenPocket has no cabinet block (deleted).
- **Capture (A2-Lite):** a neural-capture layer network split between the cores, using the vector MAC (FW). OpenPocket deleted its NAM path; this is not currently relevant.
- **Fixed-point conventions:** I2S input is converted to a signed Q30-normalised 32-bit word (`s×128`); output repacks to 24-bit; the capture stage uses signed 32-bit samples with saturating 64-bit carry paths; Pitch Pro High uses 26-bit clamped fixed point with block-floating shift (FW). The global float/fixed split and multirate map are unresolved.
- **Reverb, Rotary, Doubler, Whammy, Shimmer, Spring, Plate:** reachable and share scratch regions (FW); their algorithms were not recovered.

### 2.3 Comparison against OpenPocket

OpenPocket's shipping pitch effects are time-domain (variable delay v104+, ERB filter bank for POLY OCT / POG, v96 complex-IIR bank for DROP TUNE in earlier builds). OpenPocket has no frequency-domain effect in production. UltraRig's Normal mode is the same family as OpenPocket's current shifter. UltraRig's **High mode is a different capability** (chord-capable spectral translation), and it carries different costs. Techniques visible in High that OpenPocket's old vocoder lacked are listed in §7 (candidates T1–T5), without any recommendation to build.

Supporting research (not a finding about UltraRig): a host numerical model of a peak-region vocoder at several framings is in [pitch-feasibility.md](pitch-feasibility.md). It shows only that bin resolution and latency trade directly. It cannot reproduce UltraRig's behaviour and **no further development of it is planned.**

## 3. Computational efficiency

**Question: less work, the same work done more efficiently, or more work for better quality?**

| Area | Answer | Class |
| --- | --- | --- |
| Normal pitch | Equivalent work to OpenPocket's delay-line shifter; no evident efficiency edge | FW/INF |
| High pitch | **More work for better quality**: FFT jobs, CPU peak/phase/placement. Efficiency tricks: half rate halves transform and bin work; block-floating scaling keeps 32-bit fixed point; a 40-peak cap bounds worst-case peak work; stages spread over callbacks | FW |
| Fixed-point | Used where it pays (FFT headroom, I2S conversion, capture MAC), not as a general policy | FW |
| Lookup tables | Half-window table generated at initialisation and mirrored; table-interpolated trig for rotations | FW |
| SIMD / `madd` | Essentially unused in DSP; 44 SIMD-multiply forms, no `madd.f` | FW |
| Hardware FFT | Real-1024 (pitch) and real-256 (cabinet) through the jl_math unit; bounded polls (200,001), explicit pending/ack state | FW |
| Hardware vector MAC | Only in capture; CPU0 and CPU1 each submit | FW |
| Shared stages | Normal processor shared by Pitch, Whammy and Doubler; scratch buffers shared across five+ effects | FW |
| `rep` hardware loops | 1,193 sites, most likely the vendor compiler's memcpy/memset expansion | INF |

**Conclusion (INF):** UltraRig does not reveal an arithmetic trick OpenPocket lacks. Its efficiency is **architectural** (clock, two cores, block-oriented scheduling, hardware FFT where an FFT exists). Its quality in High comes from using more work.

**Independent hardware findings relevant to this question (HW, our pedal, 372 MHz):** the PI32v2 taken branch costs ~7.5 cycles. Loop overhead dominates short loops. `rep` and 4× unrolling gave 1.4–2.1× on scale, mix and allpass loops. `madd.f` alone gave 0.77–1.0×. fmin/fmax clamps gave 1.28×. Q15 SIMD FIR was 7× faster in the integer domain only. UltraRig does **not** demonstrate these techniques; they are OpenPocket-side measurements (see [optimisation-register.md](optimisation-register.md), §5.1).

## 4. Memory efficiency

| Topic | UltraRig | OpenPocket | Class |
| --- | --- | --- | --- |
| Audio rings | Three 4×512-byte rings (6 KiB), two I2S DMA lane buffers (2 KiB) | Own DMA halves (256 words) | FW |
| High pitch workspace | **36,512-byte context** (+8,192 delay ring = 44,704 requested), partitioned into 8 regions with stated lifetimes. Alpha 13.1 requested 56,480: **19,968 B saved** | Old vocoder ≈ 29 KB pool RAM; delay-line shifter 8 KB ring | FW |
| Transform buffers | Two alternating 8,208-B buffers + 4,104-B staging, internal-RAM address checks | none in production | FW |
| Scratch reuse | `0x01C23CE8` dry copy, `0x01C24F50` half-rate buffer, `0x01C24D30` crossfade input shared by Pitch, Rotary, five reverbs | scratch and shared pitch history already used | FW |
| Allocator | Registered effect allocator with four 36-byte arena descriptors, heap fallback, 16-byte end guard, **relocating compaction** under pressure | Linker-defined pool | FW |
| Capture loan | Idle capture region lent to effects as the fourth arena; capture resize refused while loaned | OpenPocket has no capture region left to lend | FW |
| Alignment | 32-byte alignment for capture workspaces; `csync` before shared counter updates | n/a | FW |
| Static footprint | Startup copies 81,480 B to RAM, zeroes 114,388 B. Versus Alpha 13.1: **27,400 B smaller startup span** (cause unattributed). Heap window grows 299,872 → 327,296 B | Hot RAM code 44,220 B; RAM 56,900 of 98,304 B used | FW/HW |
| Code placement | Hot ISR code and driver in RAM (`0x1C0xxxx`) | Hot DSP code in RAM | FW |
| Image size | App 686,376 B including Bluetooth, USB, capture, UI | ~243 KB image. **Not comparable** (different feature sets) | FW/HW |

**Key finding (FW):** UltraRig's memory efficiency in High pitch is lifetime partitioning inside one context, not compression. The 19,968-byte saving is real but only reduces what Alpha 13.1 wasted, so it is not a benchmark against OpenPocket. OpenPocket's own memory is not binding today: the RAM-code window keeps 38–46 KiB free in every compiler variant (HW).

## 5. Execution architecture

| Topic | UltraRig | OpenPocket | Class |
| --- | --- | --- | --- |
| I2S | 48 kHz, 24-bit, MCLK, DMA half **64 frames** (1.333 ms), input accumulated to **128 frames** (2.667 ms) | 44.1 kHz, DMA half 128 frames (2.902 ms) | FW |
| Where DSP runs | **In an RTOS task (priority 28) on CPU0**, outside the interrupt. The ALNK service (IRQ 11, priority 6) does no DSP: counts, realigns, dispatches pointer + length to callbacks, and times itself | Whole chain **inside the I2S interrupt** (or dispatched from it to CPU1) | FW |
| CPU1 | One task (priority 26) plus IDLE1. Runs A2-Lite layer split via 4-entry job ring and a diagnostic. **Not a general effects offload** | Whole-chain dispatch with collect and fallback, working but CPU0 spins waiting | FW / HW |
| CPU1 idle | `idle` instruction between jobs; wake via soft IRQ (cross-core wake path not found) | Tight poll of mailbox (E4 sleep variant faulted at first sleep) | FW / HW |
| Synchronisation | Single-writer ring words + `csync` + counters + bounded waits. Hardware `lockset/lockclr` guards **RTOS kernel structures only**, with per-core nesting counters, never the audio mailbox | Single-writer words + `csync`; no hardware lock | FW |
| Interrupt priorities | ALNK 6 (cpu0), TIMER4 5 (cpu1), SBC 3 (cpu1), USB/BLE low | ALNK 3; USB timer (TIMER5, 10 kHz) priority 4 **above** audio | FW |
| Deadline handling | Predicted-boundary tracking, re-anchor, whole-period catch-up; **conditional late refill** via mailbox if CPU0 publishes before the new deadline (> 40K ticks remaining, ~3% of interval); **service realignment** after 64 stable observations, bounded at 1,024 frames | Repeat-chunk fallback; block-budget monitor; staged load shedding | FW |
| Startup priming | Wait until fourth output callback and non-empty queue | Not compared | FW |
| Instrumentation | Permanent per-service max time and 1,024-call window; `CLKTEST`/`CLKSTATE`/`VMON`/`CRASH` commands | Diagnostic builds only | FW |
| WCET | Not statically bounded anywhere | Peak interrupt 1.74–1.89 ms on heavy presets (HW) | – |

**OpenPocket measurements that change how to read this table (HW, irqstat, 12 conditions):**
- The USB timer costs ≤ ~1% of CPU0, and at most 27 µs inside one audio interrupt. Changing priorities would gain almost nothing, so UltraRig's priority arrangement is **not** a demonstrated advantage for OpenPocket.
- With CPU1 doing the DSP, CPU0 spends about 60% of its time spinning in `fm1_cpu1_wait` on a heavy preset. The whole-chain offload is used as a single-job offload, not extra capacity.
- A 64-frame single-core candidate (smaller I/O service) **gave no latency gain and failed on the heaviest preset** (silence). The gain only exists when another core does the work.
- The 54.84 ms round-trip figure is dominated by the host interface: about 44 ms is not the pedal. It is **not** a pedal latency baseline.

## 6. Clock and hardware management (kept separate from DSP)

| Topic | UltraRig | OpenPocket | Class |
| --- | --- | --- | --- |
| Clock | Ladder 360 / 372 / 384 / 396 MHz (PLL1 ×270/279/288/297). Set-clock accepts 300–400 MHz | Fixed 372 (control) or v106 fixed 396 at boot | FW |
| Live PLL change | CPU1 parked via mailbox, IRQs masked, flash controller paused (`0x40200`), multiplier written, restored, **verified against a timer, up to two tries** | Set once at boot before CPU1 | FW |
| Selection | **Per-unit** step array in persistent storage, 12-bit-magic RAM word surviving warm reset, strike counter, hold flag, capped default 396; only records frequency if readback matches | None | FW |
| Qualification | `CLKTEST` runs a golden-checksum kernel on **both cores** at each step; per-core pass counts; result saved. USB drops during the test | None | FW (pass rule: HYP) |
| Supplies | VDC14 level 7 (1.60 V nominal) then SYSVDD 15 (1.38 V) at **all four steps**; LDO→DC-DC switch with 1 ms waits; `ANA_CON7=0xA5`, `ANA_CON8=0x96`. No frequency-dependent level found (the variable-level routines are the SDK sleep path) | Boot-loader levels VDC14 3 (1.40 V), SYSVDD 11 (1.26 V), **LDO** | FW / HW |
| Boot order | Supplies → kernel → **CPU1 started at the boot-loader clock** → later clock raise with CPU1 parked | Clock first, then CPU1 | FW |
| Monitoring | `VMON` reads SYSVDD, VDC14, VDDIO, battery, 5 V LDO, temperature, LVD bits | Not in production | FW |
| Crash records | Faulting core, other core's PC, previous-boot record, `ETM` words | Watchdog/exception diagnostics (v2 has a known retrieval bug) | FW |
| Watchdog / recovery | Strike counter + retry/hold + safe fallback step | CPU1 retire/bar logic, boot guard, safe mode | FW |
| Datasheet | Rated up to 320 MHz; max VDC14 1.55 V, DVDD 1.32 V; **UltraRig exceeds all three** | Also above 320 MHz; within voltage limits | HW/FW |

**Unknowns that matter (HYP):** whether the DC-DC mode, the supply levels, or the boot order is what keeps UltraRig's two cores stable; whether the CPU1 failures OpenPocket saw are power-related at all. That hypothesis is **untested** and **stability on this unit is intermittent** (c1base crashed 3 of 3 early and passed 25+ minutes later, HW). No electrical conclusion should be drawn.

## 7. Transferable-technique register

Ranked by plausible combined benefit **and** strength of evidence. "Independent" means implementable from the principle without UltraRig code. **No item is a recommendation to build; the decision follows the full investigation.**

| ID | Technique (what UltraRig does) | Evidence | OpenPocket status | Expected benefit | Cost / risk | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| **E1** | DSP in a task, interrupt only moves buffers and times itself | FW | Whole chain in ISR | Shorter ISR, worst-case jitter; **USB cost was measured ≤ 1%, so the gain is mainly structural** | Medium (ownership bugs; a 64-frame single-core attempt already failed) | Only valuable with a working second core |
| **E2** | 64-frame I/O service decoupled from 128-frame compute | FW | 128-frame I/O | Possible lower I/O wait; unmeasured | Medium | The earlier candidate failed single-core; HYP elsewhere |
| **E3** | Permanent per-service timing record (max, 1,024-call window) | FW | Diagnostic only | Turns scheduling questions into reads | Low | Cheapest, lowest-risk observation |
| **E4** | CPU1 sleeps in `idle`, event wake, no busy-poll | FW | Busy-poll (idle variant faulted) | Removes shared-memory pressure and CPU0 spin; stability **HYP** | Medium | CPU1 wake path not found in UltraRig |
| **E5** | Per-unit tested clock step with strike/hold and persistence | FW | Fixed clock | Reliability at the unit's real limit | Low–medium | Qualification kernel must be written independently |
| **E6** | Late-block refill (mailbox) and service realignment | FW | None | Only if late blocks occur; **none seen at 372** (HW) | Medium | Value HYP |
| **E7** | `CLKTEST/CLKSTATE/VMON/CRASH`-style on-device diagnostics | FW | Partial | Faster field diagnosis | Low | |
| **M1** | Lifetime-partitioned effect context; shared block scratch | FW | Already partly used | RAM, not binding today | Low | OpenPocket has 38–46 KiB spare |
| **M2** | Relocating allocator, capture loan | FW | None | None for current effects | High | Not recommended on present evidence |
| **T1** | Half-rate wet path for spectral pitch | FW | n/a | Halves transform/bin work for same bin spacing | Part of a new effect | Quality cost: bandwidth |
| **T2** | Block-floating headroom (OR-mask of two hops → shared shift) | FW | n/a | Accurate 32-bit fixed point on quiet input | Low (only with FFT) | Quiet-input accuracy measured on OpenPocket HW |
| **T3** | Nine-tap fractional bin placement, additive writes, near-DC handling, stamped phase tags | FW | n/a | Chord and low-note quality (HYP) | Part of a new effect | Not tested in isolation |
| **T4** | Stage the FFT work across callbacks | FW | n/a | Avoids a frame-callback burst (old vocoder: 61% peak) | Part of a new effect | |
| **T5** | Bounded peak count | FW | n/a | Bounds worst-case time | Part of a new effect | Trades density for determinism |
| **H1** | Hardware FFT with bounded wait and pending/ack | FW + HW | None | 36.4 µs real-1024 vs 2.4 ms in C | Low | Needs a user: no shipped effect uses an FFT |

**Not transferable, or not demonstrated:** vector MAC (capture only); A2-Lite layer split; `madd.f`/SIMD "tricks" (UltraRig does not use them; OpenPocket's own tests show `madd.f` alone is useless); raised supplies (electrical risk, hypothesis only).

## 8. Remaining reverse-engineering and verification work (investigation only)

Prioritised by how much each would change the assessment above.

1. **Black-box measurement of UltraRig's pitch output** (needs hardware approval: UltraRig would have to run on a pedal): steady chord, single note, pick onset, and latency at several settings for Normal and High, scored with the same grid. This resolves audible low-E behaviour, attack handling and effective latency without further guessing. *Controlled audio measurement is justified here because the binary cannot answer it.*
2. **Attribute the 27% latency claim:** an end-to-end loopback with the interface's own delay subtracted, on 13.1 versus 14, at matched settings. Without this the claim stays unassigned.
3. **High pitch auxiliary time-domain path** (`0x3990E`, `0x4072E`, `0x4092E`, post-process `0x41034`): decode the detector-to-output policy. This is the main unknown for transient behaviour.
4. **CLKTEST pass rule and step-state meanings**; the storage backend; the caller at `0x18A20`; the path taken when the start-up word is invalid.
5. **CPU1 cross-core wake mechanism** (not found as a literal) and why OpenPocket's E4 faulted.
6. **27,400-byte startup attribution** to named objects.
7. **Converter identification and group delay.**
8. **Resolve the jump-table and indirect-transfer issues in `alpha14-index.json`** and the remaining unread effects (reverbs, rotary).
9. **Vendor decoder cross-check** (pending: DNS and Docker access).

Already complete and not to be repeated: Type 29 dispatch and initialisation, the High signal-flow table, memory regions, I2S/timing model, CPU1 mailbox and capture split, lock architecture, supply sequence and voltage map, clock ladder and set-clock, FFT driver validation, release provenance.

## 9. Decision framework (for after the investigation)

When the investigation is complete, choose implementation candidates by:
1. Evidence class FW or HW over HYP.
2. Measured benefit on OpenPocket's own presets (heaviest: Ziggy 61%, Acoustic 51%).
3. Risk to protected effects: **POLY OCTAVE 2, POG voicing, RANGE and existing presets stay baselines**.
4. Independence from unresolved electrical questions.

On current evidence the lowest-risk, best-evidenced items are E3, E5 and E7 (observability and reliability) and H1 (only if a future effect wants an FFT). The largest potential gains (E1/E2/E4, and a dual-core split) depend on CPU1 stability that the research has not yet established.

## 10. Limits of this assessment

- Alpha 13.1 is a provisional local payload; its release provenance is unresolved.
- Static analysis shows what code exists, not how often it runs. Nothing here measures UltraRig's runtime behaviour.
- The open PI32v2 decoder is cross-checked against recorded oracle examples only; the vendor objdump comparison is pending.
- The unit studied exhibits intermittent CPU1 behaviour; hardware results are for one BlackBox.
- OpenPocket-side measurements are from our pedal at 372 MHz and describe OpenPocket, not UltraRig.
- Licence: UltraRig is PolyForm Strict. The research is observation and study for independent work. See [release-sources.md](release-sources.md).

## 11. D4 outcome and consolidated decisions (2026-12-05)

D4 closed as sufficient: the mix is a Q16 two-gain linear ramp with a 64-bit accumulate and saturation (A); mode changes cross-fade through the dry copy (A); semitone/cents/window/attack mappings stay U. None of the open items changes an OpenPocket decision. Prioritised decisions: (1) keep E3/E5/E7 observability and reliability first; (2) treat tracker, shared history, distributed search and dry-mediated mode switch as recorded techniques only, not tasks; (3) hardware-gated items (D6, L2, K5/X3) wait for flash approval; (4) next optional static item is the L1 startup phase (3S/4S/5S), M4 stays low priority. No new development tasks.
