# Rangemaster physical-pedal calibration

The host candidate matches the measured small-signal EQ and control tapers, and its 440 Hz compression knee lands within 0.5 dB of the estimate from the physical measurements. It fails the solver, CPU and aliasing checks at high drive. Keep the candidate for review and use the stock effect for release.

![Nominal EQ, volume-dependent EQ, and control tapers](rangemaster-eq.png)

## Calibration

1. Benchmarked the shipping C model at its stock VOLUME 50, PICKUP 0 (SINGLE) and BODY 0 (TREBLE). The shipping effect has no independent GAIN. Its single-coil response peaks near 1.4 kHz, the bass drops too slowly, and the upper roll-off is too shallow.
2. Fit the small-signal shape first. The series pickup inductance and coupling capacitor give a band-pass with one rising slope and one falling slope. Retuning those components alone cannot supply the observed slopes at both ends. A relaxed linear check that also let the existing DC block move reached 1.29 dB RMS and missed 2 kHz by 2.8 dB. The candidate leaves the 16 Hz DC block in place, adds a 248 Hz input RC equivalent and models output loading with a passive low shelf and one low-pass pole. Putting the extra bass attenuation upstream of the transistor better preserved the low distortion measured at 100 Hz.
3. Applied the independent GAIN as input scaling. Scaling alone preserves the shape of the EQ but drove the original bias and 47 µF emitter bypass into a different distortion progression. With the EQ shape constrained, a lower collector operating point and a smaller emitter bypass capacitor gave a flatter ceiling and faster cleanup. The final fit uses the original Ebers–Moll model, predictor, Newton loop, exponential table and core sample routine. A split emitter resistor and lower-supply operating points were also explored in fitting. Those trials traded away nonlinear agreement or still failed the high-drive stability checks.
4. Fit the output loading against the low-amplitude RM curves only. VOLUME 50 has the darkest loading. VOLUME 25 and 75 are brighter and 100 is brightest. The host control uses smooth interpolation of the load and a shape-preserving level taper with gain correction at 1 kHz. GAIN uses a shape-preserving taper through the measured multipliers. The 0 and 25 drive multipliers of 0.10 and 0.35 are provisional extrapolations. VOLUME 0 mutes. Volume and gain glide over 10 ms. Pickup and body component edits move over about 50 ms.

| Parameter | Stock | Host candidate |
|---|---:|---:|
| Virtual source resistance, SINGLE through HUMBUCKER | 6–9 kΩ | 7.7–10.7 kΩ |
| Virtual source inductance, SINGLE through HUMBUCKER | 2.5–5.5 H | 6.88–9.88 H |
| Input coupling cap over BODY travel | 5–100 nF | 6.42–100 nF |
| Input high-pass at BODY 0 through 100 | — | 248–35 Hz |
| Collector load | 10 kΩ | 33 kΩ |
| Idle collector voltage | ~7.1 V | 4.31 V |
| Base bias network equivalent, supply side / ground side | 470 / 68 kΩ | 571 / 66.3 kΩ |
| Emitter resistor and bypass capacitor | 3.9 kΩ, 47 µF | 3.9 kΩ, 54 nF |
| Supply, saturation current, forward beta, reverse beta | 9 V, 1.8 nA, 100, 8 | 9 V, 1.8 nA, 100, 8 |
| Virtual source volts per engine unit at GAIN 50 | 2.0 | 32.5 |
| Output loading at VOLUME 50 | — | 480 Hz shelf pole, −25.2 dB asymptotic shelf, 11 kHz low-pass |
| Collector volts to engine units | 0.163 before wiper, 0.04094 at noon and BODY 0 | 0.0116 at noon and BODY 0 |

The virtual pickup and loading values are effective model parameters. The measurements do not identify the physical circuit components. The host prototype retains SINGLE, P90 and HUMBUCKER and uses the original BODY loudness compensation. Its control order is VOLUME, PICKUP, BODY, GAIN. The fit uses the 48 kHz measurements at PICKUP 0 and BODY 0. The runner also checks the candidate at the firmware's 44.1 kHz rate.

## Frequency response and controls

| Metric | Stock | Candidate | Target |
|---|---:|---:|---:|
| Nominal EQ RMS, 80 Hz–8 kHz | 6.09 dB | 0.10 dB | <1 dB |
| Maximum VOLUME error, measured positions | 9.55 dB | <0.01 dB | ≤0.5 dB |
| Maximum GAIN error, measured frequencies | 5.96 dB with a fixed gain | 0.08 dB | ≤0.5 dB |
| RM-dependent EQ RMS at VOLUME 25 / 50 / 75 / 100 | 4.78 / 5.98 / 5.02 / 4.22 dB | 0.15 / 0.12 / 0.16 / 0.14 dB | — |

The nominal EQ uses the 11 supplied frequency points from 80 Hz through 8 kHz, each weighted equally and referenced to 600 Hz. Lines in the nominal plot use a synthesized logarithmic sweep. Control-dependent EQ is referenced independently to 1 kHz at each volume. The 50 Hz and 12 kHz nominal residuals are about +0.24 and −0.21 dB.

## Compression and cleanup

![Compression, THD across input and frequency, and pickup and body range](rangemaster-nonlinear.png)

The level comparison assumes the recorded bypass peak of −13.93 dBFS represents 0.10057 engine units, using the engine full-scale convention of 0.5. Independent fixed vertical offsets align the stock and candidate curves to the physical Gain 5 result at −36 dB relative input. The offsets apply to the plots only. The candidate uses its own output scaling, set to approximately restore the stock median unweighted RMS level on the five bundled dry loops. Match quality and THD refer to the physical capture configuration at RM 5. The louder clipped RM 7.5 and 10 captures were excluded.

| 440 Hz input for 1 dB compression | Gain 50 | Gain 75 | Gain 100 |
|---|---:|---:|---:|
| Physical estimate | −11.47 dB | −16.60 dB | −17.31 dB |
| Stock | Below 1 dB over tested range | — | — |
| Candidate | −11.85 dB | −16.87 dB | −17.78 dB |

These are interpolated from the same 6 dB-spaced levels. The line is fit over the three lowest input levels with unit slope. The candidate stays nearly linear at those levels and compresses earlier as GAIN rises. At the strongest nominal input, the physical fundamental stays within 0.17 dB across GAIN settings. The candidate spans about 0.25 dB and its comparison-curve error tops out at about 0.4 dB. Its internal plateau at VOLUME 50 is about −21 dBFS fundamental with the chosen output scale.

| THD at strongest input, H2–H5 | 100 Hz, GAIN 50 / 75 / 100 | 440 Hz, GAIN 50 / 75 / 100 | 1 kHz, GAIN 50 / 75 / 100 |
|---|---:|---:|---:|
| Physical | 0.21 / 1.15 / 12.06% | 18.66 / 18.92 / 18.94% | 11.09 / 11.22 / 11.20% |
| Stock, fixed gain | 1.45% | 21.00% | 53.59% |
| Candidate | 0.46 / 0.98 / 5.23% | 20.22 / 21.35 / 21.90% | 13.47 / 13.71 / 13.78% |

The candidate cleans up substantially as playing level falls. At GAIN 50, 440 Hz THD falls from 20.2% at the strongest level to about 0.07% at −36 dB relative input. It enters distortion early at GAIN 75, with 3.17% THD at −18 dB relative input against 0.16% measured. The strongest GAIN 100 bass tone remains too clean and the midrange distorts more than the capture. The low measured THD values are approximate floor values. Phase, bias recovery and the individual harmonic balance lack physical references.

## CPU, numerical stability and headroom

Host measurements used Apple Silicon and Clang 21 with `-O2 -fno-builtin -ffp-contract=off`. CPU cycles are actual macOS process-accounted cycles from `proc_pid_rusage` / `RUSAGE_INFO_V4`, over seven trials, with the median divided by samples rendered. The timings cover the isolated Rangemaster, including a small amortized render setup cost. An independent build counted Newton iterations over the settled half-second and produced bit-identical samples on all six performance probes. [Apple XNU resource accounting](https://github.com/apple-oss-distributions/xnu/blob/main/doc/observability/recount.md)

| Probe | Cycles/sample stock → candidate | Mean iterations stock → candidate | Max iterations stock → candidate | Solver cap hits stock → candidate |
|---|---:|---:|---:|---:|
| 48 kHz, 440 Hz clean | 131 → 139 | 1.00 → 1.00 | 1 → 1 | 0 → 0 |
| 48 kHz, 440 Hz strongest reference, GAIN 50 | 205 → 328 | 1.96 → 3.11 | 2 → 30 | 0 → 400 |
| 48 kHz, 440 Hz full scale, maximum controls | 241 → 690 | 2.28 → 6.90 | 19 → 30 | 0 → 1,520 |
| 44.1 kHz, 440 Hz full scale, maximum controls | 255 → 737 | 2.44 → 7.40 | 19 → 30 | 0 → 1,660 |
| 48 kHz, 1.5 kHz full scale, maximum controls | 669 → 1,967 | 6.95 → 20.38 | 30 → 30 | 1,546 → 15,000 |
| 48 kHz, 5 kHz full scale, maximum controls | 1,679 → 2,551 | 17.42 → 26.48 | 30 → 30 | 8,000 → 18,000 |

Maximum controls here means GAIN 100 and VOLUME 100, with nominal PICKUP and BODY. Stock has fixed input sensitivity. The normalized EQ RMS at 44.1 kHz was 6.05 dB stock and 0.11 dB candidate. The prototype runs once per sample at both rates and adds no buffering or oversampling. These are host CPU measurements. Pedal CPU load and audible aliasing remain unverified.

At 48 kHz with the strongest reference input, the 1,507 Hz tone's off-harmonic residual rose from −60.6 to −25.1 dB relative to its fundamental. At 5,039 Hz it rose from −61.1 to −9.4 dB. With full-scale 5,039 Hz and maximum GAIN, the candidate's residual dominates its fundamental. The residual includes folded harmonics, numerical artifacts, and any nonperiodic energy. The simultaneous solver cap hits make these results unsuitable as estimates of aliasing from a converged transistor solve.

The full-scale chirps from 40 Hz to 19 kHz covered both rates and every combination of PICKUP and BODY at 0, 50 and 100. All renders stayed finite. The stock solver hit the cap in 5.7% of chirp steps and the candidate in 38.8%. The worst candidate output peak was −11.2 dBFS before the engine output stage. The worst stock peak was +7.8 dBFS before that stage. On the five guitar loops the candidate peaks were −21.1 to −20.0 dBFS. The candidate and stock median loop RMS gains were both about −0.6 dB relative to dry. Loop-by-loop differences reached 4.6 dB. The dry clips have different spectra, so the new voicing changes their relative levels.

A focused solver trace observed several-volt collector-base corrections during saturation recovery. The existing iteration limiter advances the junctions by at most 0.1 V per iteration. That combination hit the 30-step cap even on the strongest nominal 440 Hz tone. A closer EQ match therefore cannot establish release readiness. The next decision is whether the measured saturation is worth a separate convergence investigation.

## Reproduce

Run from the repository root with a C compiler and Python with NumPy, SciPy and Matplotlib installed.

```sh
python3 tools/research/pedals/rangemaster/compare.py build/rangemaster
```

The runner compiles the stock engine header and host-only candidate, then writes both figures and the [full measurements](rangemaster-results.json). All input signals used for fitting and checking are synthesized from the supplied numeric targets. The bundled dry guitar loops serve as output-level checks. No firmware, preset or installer file is part of the candidate.

The host suite passed in sections, including the stock pedal tests and the simulator and audio tests on localhost. The optional official firmware input and Playwright were unavailable. A separate sweep through all 101 VOLUME and GAIN positions confirmed monotonic small-signal gain at 1 kHz, including a mute at VOLUME 0.
