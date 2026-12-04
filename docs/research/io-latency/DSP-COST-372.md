# DSP processing cost at 372 MHz

BlackBox, v106 C1BASE, CPU1 online, PLL1 at 372 MHz, LDO, VDC14 code 3 and SYSVDD code 11. The reference image is the original C1BASE from `e7aac92`. The first validated change is the opt-in strided half-band `rep 32` loop in `6d958b4`.

| Image and workload | CPU1 job time, µs | Median DSP load | Peak DSP load | Late blocks | Audio parity | Direct numerical comparison | Linked code bytes | RAM-resident code bytes |
| --- | ---: | ---: | ---: | ---: | --- | --- | ---: | ---: |
| Original, Ziggy A/B | 1764.49 / 1768.32 | 60% / 61% | 65% / 64% | 0 / 0 | Repeat wet residual −59.0 dB | Host reference | 242,820 | 44,360 |
| Half-band, Ziggy A/B | 1713.18 / 1712.98 | 59% / 59% | 61% / 61% | 0 / 0 | Cross-image wet residual −58.8 to −59.1 dB | Host engine byte-identical. Target strided kernel bit-exact. | 242,988 | 44,528 |

Job times are medians of interval means in the original active-input analysis. Load medians and maxima of the reported peak field use samples timestamped from 33 through 47 seconds. Code is the sum of ELF `.text` and `.ram_text`. Rebuilt packages matched both measured package hashes. Static-data allocations match in both builds, including 57,044 bytes in main RAM, 3,072 bytes in low RAM and 40,424 bytes in the effect pool. The 168-byte code increase consumes high RAM. Runtime stack high-water marks remain unmeasured for this comparison.

The host check compares 435,200 raw float outputs over 100 deterministic streams with no USB involvement. It uses the firmware math implementation, five factory slots, valve and fuzz parameter variants, four signal classes, and block lengths from 1 to 64. The host build runs the C version of the half-band code.

On target, the existing hardware benchmark compared the exact strided recurrence on deterministic input buffers with both real coefficients, 31-, 32- and 61-sample calls, lane offsets, tails and carried state. Both the repeat implementation and two-way C unrolling matched scalar C on all 124 output samples and four saved state words. This comparison uses direct float bits on the BlackBox; USB MIDI only retrieves the result. The benchmark measured 32.66 cycles/sample for scalar C, 27.19 for C unrolling and 29.44 for repeat, including identical fixture work. The production C-unrolled trial saved another 0.53% on Ziggy and 0.77% on Poly Fuzz versus repeat in matched captures, with zero late blocks across the four saved presets. It reduces linked and RAM-resident code by 108 bytes relative to repeat. The cumulative comparison uses the simpler C alternative if its advantage holds when combined.

## Matched preset and parameter measurements

Two takes per case. Each group gives job time in µs, median and peak DSP load in percent, and late blocks. Positive percentages indicate lower job time. Settings and globals matched across the paired captures.

| Workload | Original job time | Original median | Original peak | Original late | Half-band job time | Half-band median | Half-band peak | Half-band late | Job-time reduction |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Poly Fuzz | 1321.64 / 1325.39 | 45 / 45 | 49 / 49 | 0 / 0 | 1282.1 / 1282.57 | 44 / 44 | 45 / 45 | 0 / 0 | +3.11% |
| Poly Fuzz, fuzz 10 | 1354.76 / 1351.92 | 46 / 46 | 49 / 49 | 0 / 0 | 1293.38 / 1290.47 | 44 / 44 | 45 / 44 | 0 / 0 | +4.54% |
| Poly Octaves | 2120.31 / 2116.5 | 72 / 72 | 76 / 76 | 0 / 0 | 2120.27 / 2121.41 | 72 / 72 | 74 / 74 | 0 / 0 | -0.12% |
| Studio Clean | 173.58 / 173.59 | 5 / 5 | 7 / 7 | 0 / 0 | 173.63 / 173.63 | 5 / 5 | 6 / 6 | 0 / 0 | -0.03% |
| Studio Clean, Valve 20 | 349.02 / 349.05 | 12 / 12 | 12 / 12 | 0 / 0 | 349.08 / 349.12 | 12 / 12 | 13 / 13 | 0 / 0 | -0.02% |
| Studio Clean, Valve 90 | 346.27 / 346.92 | 11.5 / 12 | 13 / 13 | 0 / 0 | 345.73 / 346.46 | 11 / 12 | 12 / 12 | 0 / 0 | +0.14% |

With Ziggy included, the four saved presets average **1.50%** lower job time. Their combined job time is **1.71%** lower. The parameter variants are listed separately.

Studio Clean and its Valve variants agreed within repeat-capture variation. Cross-image median wet residuals ranged from −71 to −64 dB after rejecting windows with dry residual above −40 dB. Poly Fuzz and Poly Octaves had much larger and variable wet residuals even on repeats of the same image, from about −27 to −10 dB median. The USB captures are inconclusive for equivalence on those workloads. Raw captures and per-window summaries are in `build/dsp372/`.

## Workloads and remaining processing cost

- **Poly Oct Fuzz** reaches the optimized one-section filter through the second stage of its 4× oversampler. Measure multiple presets and fuzz settings with identical guitar input.
- **Valve** uses the three-section 2× stage and serves as a separate effect control. **Poly Octaves** uses the pitch block and is a high-load control. Include an ordinary clean or modulation preset in the matched comparison.
- Compute each case's change against its original-image median CPU1 job time. Use the four saved presets (Ziggy, Poly Fuzz, Poly Octaves and Studio Clean) as the representative set, each with equal weight. Also report reduction in their combined job time. Fuzz and Valve parameter sweeps show sensitivity at fixed settings. The target is 6.06%.
- Use the existing block timings to select a kernel. The FIR32 hardware benchmark establishes a gain for an ordered 32-tap dot product. A corresponding hot production kernel remains to be established. The pitch-window correlation is a candidate to assess, with its existing C unroll and wrapped indexing preserved. The ERB octave processor also has a production symmetric half-band FIR, with eight coefficient pairs and masked ring-buffer addressing. Its cost per job remains unmeasured. For mixing and scaling, first establish how often a candidate full-buffer loop runs. A gain on a preset change or a particular block should be measured in that context.
- Compare the scalar reference, C unrolling and hardware repeat without changing the per-sample operation order. The earlier FIR benchmark's four-accumulator variant changed output bits.

The existing 372 MHz microbenchmark measured scaling at 13.19 cycles/sample for scalar C, 7.07 for four-way C unrolling and 6.20 for repeat. For a single 128-frame EQ pass, the microbenchmark difference between unrolling and repeat is about 0.30 µs per job before integration overhead. The constant crossfade benchmark measured 20.24 cycles/sample in C and 12.28 with repeat. The matching `TM_MUFF` path is separate from the active Poly Oct Fuzz configuration. The block-transition crossfade has a per-sample ramp and runs during fades. The production drive output blend and Valve output mix have different expressions from the microbenchmark.

On the installed candidate, an idle-input survey reported 40% of the block budget in Poly Oct Fuzz on Poly Fuzz, 36% in Poly Oct Fuzz on Ziggy, and 68% in Poly Octave 2 on Poly Octaves. These are block timings. They do not attribute the pitch block’s cost to its FIR or the drive block’s cost to a particular loop.

The local FIR trial in the ERB octave processor compares the existing C loop, explicitly unrolled C, and an eight-iteration hardware repeat. The C-unrolled image is byte-identical to the existing half-band image and its direct host outputs match. The repeat trial builds with 243,708 bytes of linked code and 44,848 bytes of RAM-resident code, increases of 720 and 320 bytes respectively from the retained image. Linked RAM data usage matches. The 32-tap benchmark used contiguous taps, whereas this loop walks two masked indices per coefficient. The trial uses a read-only index table to fit the repeat body within its 32-byte limit. The cleaned-up opt-in source produced the same package hash as the measured trial. On target, all 128 FIR outputs matched scalar C bit for bit for unrolling and repeat, spanning every write index and four deterministic input and coefficient sets. The running benchmark logged zero signature changes in 59,167 iterations with interrupts enabled.

## ERB FIR hardware-repeat trial

| Saved workload | Median job time, µs | Median DSP load % | Peak DSP load % | Late blocks | Reduction vs half-band | Reduction vs original |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Ziggy | 1671.59 | 57 / 57 | 60 / 60 | 0 / 0 | +2.42% | +5.37% |
| Poly Fuzz | 1237.31 | 42 / 42 | 45 / 45 | 0 / 0 | +3.51% | +6.51% |
| Poly Octaves | 2043.08 | 70 / 70 | 74 / 74 | 0 / 0 | +3.67% | +3.56% |
| Studio Clean | 168.49 | 5 / 5 | 7 / 7 | 0 / 0 | +2.96% | +2.93% |

The target fixture measured 136.48 cycles per output for C and unrolling, and 145.00 for repeat. In the production image the compiler inlined the repeat variant and the original C generated an out-of-line helper. The measured whole-job improvement therefore cannot be assigned to repeat itself. The C-only forced-inline trial saved 2.90% on average versus half-band, compared with repeat’s 3.14%. Its cumulative combined reduction was 4.40%, versus 4.86% for repeat. The C-only image was faster on Ziggy and Poly Fuzz, while Poly Octaves ran about 43 μs/job slower. Repeat also used 1,820 fewer bytes of linked text and 1,024 fewer bytes of RAM-resident code, so the integrated repeat variant was retained.

| Target fixture | Scalar C, cycles/sample | C unrolled | Hardware repeat | Differing output words |
| --- | ---: | ---: | ---: | ---: |
| ERB FIR | 136.48 | 136.48 | 145.00 | 0 / 0 |
| Constant crossfade | 19.24 | 13.45 | 12.28 | 0 / 0 |
| Scaling | 14.18 | 6.83 | 6.20 | 0 / 0 |

With active guitar input, the median block budget share for Poly Fuzz's drive went from 41% in the original image to 40% with the strided half-band change and 38% with the FIR trial. Poly Octaves' pitch block went from 69% to 69% to 66%. Studio Clean's EQ reported 1% for all three.

The trial adds **3.14%** average job-time reduction beyond the half-band image and reaches **4.59%** average and **4.86%** combined reduction versus the original. Studio Clean serves as a control because it does not call this FIR. Its observed timing shift should not be attributed to executing the FIR itself.

## ERB RAM placement

Moving the ERB octave routine and FIR from flash to the existing DSP RAM section was **0.16% slower** on average than the half-band image. Combined job time was 0.21% higher. The change uses 8,640 more bytes of RAM-resident code, with the same total linked code and static data. All eight takes had zero late blocks. The placement change was dropped.

## Steady-output scaling

The firmware applies mute and fade transformations only when needed, then runs the existing volume glide and conversion. A direct host comparison matched wet floats, integer PCM, glide state, and flags over 6,000 deterministic 128-frame blocks, including mute, gain, fade, clipping and invalid input.

| Saved workload | Median job time, µs | Median DSP load % | Peak DSP load % | Late blocks | Reduction vs FIR image | Reduction vs original |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Ziggy | 1652.23 | 56.5 / 57 | 60 / 60 | 0 / 0 | +1.16% | +6.46% |
| Poly Fuzz | 1213.95 | 41 / 41.5 | 45 / 45 | 0 / 0 | +1.89% | +8.28% |
| Poly Octaves | 2020.88 | 69 / 69 | 74 / 74 | 0 / 0 | +1.09% | +4.60% |
| Studio Clean | 147.06 | 5 / 5 | 7 / 7 | 0 / 0 | +12.72% | +15.28% |

The steady-output image uses hardware repeat for both filters. It reduces combined job time by **6.46%** and the equal-weight average by **8.66%** versus original. Compared with the FIR image alone, the reduction is 1.69% combined and 4.21% averaged across presets. It uses 243,740 linked text bytes and 44,880 RAM-resident code bytes. The extra 32 bytes are RAM-resident code. Static data RAM matches.

## Cumulative image

The cumulative BlackBox image combines the C-unrolled strided half-band option, the ERB FIR repeat option and the steady-output path. It contains 243,632 linked text bytes and 44,772 RAM-resident code bytes. That is 812 and 412 bytes above original, respectively. The main, low and effect-pool data allocations match the original. The RAM code window has 41,236 bytes free.

The v106 C1BASE image uses `OP_CPU_MULT=279u`, `OP_C1DIAG=1`, `OP_REGDUMP=1`, `OP_C1STAT=1`, `OP_C1SYNC=0`, `PX_HB_BR1_UNROLL=1` and `PX_ERB_HB_REP=1` in `OP_DSP_EXTRA`. The BlackBox package SHA-256 is `26f1740572a82a78c690cf5d60fffba9ae40efb992ed0ea13d207bfcf5ab3b3c`.

| Saved workload | Median job time, µs | Median DSP load % | Peak DSP load % | Late blocks | Reduction vs steady-output image | Reduction vs original |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Ziggy | 1638.48 | 56 / 56 | 59 / 59 | 0 / 0 | +0.83% | +7.24% |
| Poly Fuzz | 1200.35 | 41 / 41 | 45 / 45 | 0 / 0 | +1.12% | +9.31% |
| Poly Octaves | 2021.26 | 69 / 69 | 74 / 74 | 0 / 0 | -0.02% | +4.59% |
| Studio Clean | 147.21 | 5 / 5 | 7 / 7 | 0 / 0 | -0.10% | +15.19% |

The cumulative image cleared the 6.06% target with **6.96% lower combined job time** and **9.08% average reduction across the four saved workloads**. The simpler C half-band path saved a further 0.53% of combined job time versus the preceding image. Poly Octaves improved by 4.59% on its own.

The final host DSP memory-buffer output matched original across all 435,200 floats. The direct target kernel comparisons and the host output-stage comparison are documented above. Ziggy and Studio Clean cross-image wet residuals were within local USB repeatability. Poly Fuzz and Poly Octaves exhibited variable wet residuals on repeat captures. Their USB results are inconclusive for equivalence.

All final host tests passed, with the optional external factory fixture and Playwright checks skipped. A clean build from the three code commits reproduced the flashed BlackBox package byte for byte.

## CPU1 qualification

The original C1BASE Poly Octaves soak completed 187,162 jobs in 542.9 seconds with no observed faults, rejections or late blocks. This records one uninterrupted interval. The intermittent CPU1 failure remains open. Qualification of the retained build requires three power-loss boots and a 60-minute representative workload.

The cumulative image completed the 60-minute active workload on 2026-12-04. Recorded guitar input looped continuously while the four saved presets rotated in five-minute windows. CPU1 completed **1,240,337 jobs** by the last sampled counters, with zero faults, rejected jobs, late blocks or polling errors. Median reported load was 55%, peak load was 72%, and the existing monitor reported PASS. The warm soak and the three physical cold starts qualify separate conditions.

| Soak preset | Median CPU1 job time, µs | Median DSP load % | Peak DSP load % |
| --- | ---: | ---: | ---: |
| Poly Fuzz | 1,199.10 | 41 | 45 |
| Poly Octaves | 2,022.00 | 69 | 72 |
| Ziggy | 1,639.00 | 56 | 60 |
| Studio Clean | 147.20 | 5 | 7 |

Three physical cold starts passed after the soak. Each cycle showed USB disappearance and re-enumeration, a retained boot counter of 1, a power-on reset source, and CPU1 completing jobs at 372 MHz. The readback confirmed LDO and rail codes 3/11, with zero faults, rejections or late blocks on each startup.

| Cold start | USB unavailable | Completed CPU1 jobs at readback |
| --- | ---: | ---: |
| 1 | 73 s | 11,863 |
| 2 | 13 s | 2,986 |
| 3 | 12 s | 4,099 |

The cumulative image remains installed with USB Audio enabled and reamp off. The earlier intermittent CPU1 failure remains open.
