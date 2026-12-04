# OpenPocket 372 MHz DSP accelerator investigation

Scope is the qualified BlackBox C1BASE configuration with both cores running, LDO, VDC14 code 3, SYSVDD code 11, and the same audio engine and presets. The first experiment is an isolated vector-unit diagnostic, with files under `build/dsp-accel/`. It retains the normal audio job and runs on CPU0 only after CPU1 is online.

## Evidence and candidate selection

- UltraRig Alpha 14 uses the shared FFT/vector block for real FFTs in cabinet IR and Pitch Shifter Pro High. The A2-Lite path uses vector MAC and splits model layers across cores in 64-sample slices. See the decoded-call offsets and evidence links in [UltraRig Alpha 14](ultrarig-396-followup.md). CPU0 uses the FFT along its effect path. CPU1 capture layering is a different workload from OpenPocket's current whole DSP audio job on CPU1.
- The SDK's real FFT takes N signed 32-bit input words and returns N+2 words as interleaved complex bins. The inverse reverses the layout. The descriptor and buffers must be in internal RAM. Disjoint buffers and a four-word descriptor for 256 and 1024 points require 2,072 and 8,216 bytes respectively, excluding alignment or scratch. The SDK driver shares one lock across FFT and vector jobs. A common completion bit and acknowledgement do not prove DMA stopped after a timeout. [Pinned JieLi FFT and vector source](https://github.com/msr002/fw-AC79_AIoT_SDK/blob/e30b1ee375d1f2993fc23bf92c8b99006a6e5f9d/apps/common/jl_math/jl_fft.c#L676)
- Historical OpenPocket measured the vector unit at about 4.8 CPU cycles per MAC for its old NAM workload. CPU-only Q15 SIMD and float repeat measurements from the recent diagnostics are different from this MMIO engine. That historical result does not establish a crossover at the current clock, memory layout or kernel. [Hardware handbook](../docs/HARDWARE-HANDBOOK.md#6-the-fft-block--vector-unit-at-0x1ee0400-measured)

| Candidate | Current software cost evidence | Acceleration decision |
| --- | --- | --- |
| HQ Poly Octave | Qualified Poly Octaves median 2,021.26 µs/job and 69% median DSP load. The separate FIR fixture measured 145 CPU cycles/output for the retained REP implementation including fixture overhead. | The ERB complex filter recurrence, phase tracking and eight-pair FIR are distinct. FFT substitution changes the algorithm. Benchmark a FIR fallback only if packing and conversion can be amortized without buffering additional audio. |
| Existing pitch shifting | `ps_align` evaluates 65 coarse offsets with 16 terms and 8–15 fine offsets with 32 terms, each with ordered correlation and energy sums. The source cites a historical 41,000-cycle search. An isolated current full search cost remains unmeasured. | First candidate is vector batches for each pass. Exact winner order, float conversion, energy calculation, wrapped windows and normalization all belong in a production comparison. |
| Filter banks | ERB/Banksyn are recursive and operate on per-band state. Poly Octaves block timing includes the bank but does not isolate it. | Benchmark a specific independent or batchable substep before considering conversion of the state or coefficients. |
| Resonator analysis | Active hum Goertzel bank and acoustic modal resonators use recurrences. Current kernel time is unmeasured. | Archived pitch-tracker and its older load are separate. Commit `8848684` removed the retired tracker headers while preserving live effects. |
| Convolution | No live cabinet/user-IR callback in this image. Commit `548ab03` removed NAM/cabinet/IR during the Synth v70 change and released significant RAM and pool space. The acoustic simulator uses a delay-based approximation and modal filters. | A hardware FFT test would characterize the unit, but bringing convolution back is feature restoration and outside this experiment. |

Source for current cost is the [qualified 372 MHz comparison](../docs/research/io-latency/DSP-COST-372.md). Pitch and resonator entry points are in [the engine](../engine/px_dsp.c), [the ERB bank](../engine/px_erb.h), and [the acoustic simulator](../engine/px_acsim.h).

## Isolated first diagnostic

The signed 32-bit dot-product command `0xAA1` uses dedicated internal SRAM and 32-byte alignment. The test uses Q=0 and small operands with exact integer sums. Known inputs include an impulse, an all-ones window and deterministic signed pseudorandom windows. It sweeps batches of 1–64 rows for both 16 and 32 taps. It records CPU reference time, descriptor setup, launch, result acknowledgement and read, serial elapsed/min/max, and elapsed/remaining wait when the CPU runs an independent reference pass after submission. CPU1 continues its original audio job throughout the measurement. A timeout latches the test and preserves the dedicated buffers.

This fixture establishes a kernel crossover for already-packed integer data if it passes. A real SOLA crossover also includes building both sums, gathering, quantization and exact offset selection. The fixture runs with audio bus traffic from CPU1. It does not make CPU1 contend for the accelerator itself. Ownership arbitration, complete callback timing, audible parity and audio latency require a candidate that has passed the full workflow comparison.


## Measurements and decision

The probe returned bit-exact results for all 4,064 signed integer outputs. Each shape has 16 trials, eight serial and eight with CPU0 reference work between submission and wait. Results are in µs at 372 MHz. CPU is the probe’s scalar integer reference.

| Taps | Rows | CPU mean | Hardware serial mean | Serial max | Hardware with CPU work mean |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 16 | 1 | 0.854 | 0.615 | 0.625 | 1.224 |
| 16 | 2 | 1.547 | 0.870 | 0.875 | 1.953 |
| 16 | 4 | 2.911 | 1.365 | 1.375 | 3.354 |
| 16 | 8 | 5.964 | 2.307 | 2.333 | 6.229 |
| 16 | 16 | 11.010 | 4.151 | 4.167 | 11.865 |
| 16 | 32 | 22.208 | 7.917 | 7.917 | 24.057 |
| 16 | 64 | 44.318 | 15.401 | 15.708 | 46.510 |
| 32 | 1 | 1.500 | 0.802 | 0.833 | 1.922 |
| 32 | 2 | 2.862 | 1.240 | 1.250 | 3.250 |
| 32 | 4 | 5.523 | 2.000 | 2.000 | 5.948 |
| 32 | 8 | 10.779 | 3.641 | 3.667 | 13.542 |
| 32 | 16 | 21.414 | 6.911 | 6.917 | 22.547 |
| 32 | 32 | 42.789 | 24.286 | 100.458 | 44.052 |
| 32 | 64 | 90.716 | 26.380 | 26.417 | 88.036 |


- Crossover is already at one row for this **prepacked integer reference and sweep**. Observed setup was 0.167–0.177 µs and start 0.044–0.055 µs. Retrieval includes acknowledgement, synchronization, reading and summing results, and cost 0.112–1.831 µs. Residual wait after the overlapped CPU pass was 0.016–0.042 µs. That demonstrates overlap with a synthetic CPU workload. It does not time overlap with real SOLA work.
- The serial 32-tap, 32-row case ranged from 13.375 to 100.458 µs. Only eight serial observations per shape were recorded, so that outlier is not a deadline bound. CPU1 was running the unchanged audio job. Readback after the probe showed zero faults, rejections and late blocks. No test submitted jobs from both cores or forced a timeout. Accelerator mutual exclusion, DMA lifetime after timeout and callback worst case remain unvalidated.
- A fresh matched guitar reamp of WHAMMY +12 on the restored software image gave 215.97 µs mean and 216.00 µs median per CPU1 job over 13 active intervals, 7% median load, 11% reported peak, 4% median pitch-block budget share and zero late blocks. These figures apply to the entire job or block as labelled. They do not isolate `ps_align` or report individual callback maxima.
- The host sketch used the engine’s coarse/fine search and ordered float reference. Fixed Q12 changed 49/512 recorded-guitar alignment offsets and 470/512 low-level guitar offsets. History-peak scaling reduced those counts to 9/512 and 10/512. An experimental conservative shortlist followed by float reranking matched the reference in all 2,560 fixture searches with each scaling scheme. Peak-scaled guitar cases still needed roughly 20 float candidate scores per search on average. This is fixture evidence, not a full numerical error proof or an audible test.
- The isolated batch path and float fallback are the only candidate prototyped. The real crossover with gathering, scaling, both correlation and energy batches, shortlist construction, float reranking, and target scheduling is unmeasured. With the measured WHAMMY job already low-load and the candidate’s numerical and timing gaps, this evidence does not support integrating it into the DSP callback. No end-to-end gain, parity, contention or latency result is claimed for an accelerated preset. Accelerated audio callback trials remain unrun.
- The diagnostic package SHA-256 was `18a2cd9e545bb9de6d5a457f6a5ac8f9f89d5d6772c7231efe58005fc708808e`. After capture the approved qualified image, SHA-256 `26f1740572a82a78c690cf5d60fffba9ae40efb992ed0ea13d207bfcf5ab3b3c`, was restored. Live readbacks matched 372 MHz, CPU1 online, LDO and rail codes 3/11 during the probe and after restoration. USB Audio is enabled and reamp is off.

## Separate FFT diagnostic

The diagnostic exercised the SDK real FFT and inverse configurations on CPU0 while the unchanged audio DSP ran on CPU1. Each input shape was repeated 16 times. The time columns add descriptor setup, launch, completion poll and acknowledgement. They exclude conversion, spectral processing and reading the full output.

| Points | Input | Forward µs | Inverse µs | Active bin | First round-trip sample | Strict shape mismatches |
| ---: | --- | ---: | ---: | ---: | ---: | ---: |
| 256 | impulse | 8.488 | 8.505 | 16384 | 16384 | 0 |
| 256 | DC | 8.502 | 8.483 | 4194303 | 16384 | 16 |
| 256 | Nyquist | 8.486 | 8.554 | 4194303 | 16384 | 16 |
| 1024 | impulse | 38.943 | 38.940 | 16384 | 16384 | 0 |
| 1024 | DC | 42.987 | 38.959 | 16777209 | 16384 | 64 |
| 1024 | Nyquist | 38.934 | 38.937 | 16777209 | 16384 | 64 |


The impulse checks passed at both sizes. DC and Nyquist did not pass the strict shape comparison. Their active bins were one and seven integer counts below ideal at 256 and 1024 points respectively, and their first inverse sample was 16,384. The fixture aggregates off-bin and round-trip shape mismatches without saving their locations, so these counts do not specify a maximum error for the entire transform. This confirms the engines execute the expected class of transform and exposes a numerical limit of the current probe. It does not establish bit parity or FFT crossover for any existing OpenPocket effect. The FFT probe used dedicated 32-byte-aligned internal SRAM and kept separate input, bins and recovered output. Package SHA-256 `70eaf5c44d907fccc4352083ea0a097288ed5d96f4c53de1d0c1445052feb20b`.

## Representative software workload baselines

After restoring the qualified image, matched USB reamp captures were run with saved presets and no DSP code changes. The table reports median whole CPU1 job duration across 15 active one-second windows, the reported median and peak DSP load, and late-block delta. These measurements establish real workload context; they do not isolate the named effect's kernel. `Audio parity` is not assessed for accelerator output because none was integrated. `Numerical equivalence` is N/A for these software-only captures. No candidate firmware was created, so code-size/RAM deltas are N/A.

| Workload / saved preset | Median job µs | Observed interval min–max µs | Median / peak DSP load | Late blocks | Audio parity | Direct numerical equivalence | Code size / RAM |
| --- | ---: | ---: | ---: | ---: | --- | --- | --- |
| Pitch shifter / WHAMMY +12 | 216.03 | 215.26–216.63 | 7% / 11% | 0 | software capture only | N/A, no candidate output | N/A, no candidate image |
| Filter bank / JAZZ ORGAN | 1,236.78 | 1,233.21–1,240.19 | 42% / 46% | 0 | software capture only | N/A, no candidate output | N/A, no candidate image |
| Hum suppressor / NOISY ROOM | 233.40 | 232.70–234.69 | 8% / 9% | 0 | software capture only | N/A, no candidate output | N/A, no candidate image |

Final state after the last restoration: CPU1 online with 43,700 completed jobs, zero faults/rejections/late blocks; USB Audio enabled, not recording or reamping; boot and current rail codes remained 3/11; measured clock remained 372 MHz; reset source was power-on and cold-loss counter was 5. See `build/dsp-accel/final-cpu1.json`, `final-usb.json` and `final-registers.txt`. The three additional captures are contextual full-job baselines only and cannot be interpreted as per-effect execution costs.

## Next admissible end-to-end candidate

Use compact packed history rather than duplicating each search row. In the coarse pass, 65 offsets advance by eight input samples and each row reads every fourth sample. Packing the shared phase once gives 144 signed words, with rows two words apart. In the fine pass, split candidate offsets into two parity groups so each can address a compact every-other-sample stream. Run correlation with a fixed reference window and energy with identical inputs and advancing strides. The existing software search remains the reference and fallback. Include the packing, scaling, both submits and waits, actual float shortlist reranking, and offset selection in the timed path.

Budget the operation inside the existing callback rather than deferring to the next block. A single owner plus software fallback on contention prevents shared descriptor writes. A timeout must leave outstanding DMA's buffers reserved until the unit is independently known to be idle or reset. Before considering integration, measure active and idle cases on both cores, then capture callback/job distributions and late-block deltas with USB/editor traffic. Compare the chosen offsets and direct output before aligned wet/dry audio and latency checks. None of these application-level checks is implied by the standalone FFT or vector results.
