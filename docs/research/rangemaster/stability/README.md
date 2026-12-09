# Rangemaster stability and efficiency

This host study compares the stock Rangemaster with three alternatives. The [first calibration](../README.md), its source, and its figures and measurements are preserved. Its unsteady renders serve as examples of solver failure. The new study uses a separately converged circuit to evaluate nonlinear behavior.

| Model | Circuit and controls |
|---|---|
| A · Stock | Shipping Rangemaster, stock pickup and coupling, fixed input sensitivity and stock volume taper |
| B · EQ only | Shipping solver, transistor, bias, collector load, 47 µF emitter bypass and 2 V/unit nominal input sensitivity. Retuned virtual pickup and coupling, one input high-pass and one output loading pole, calibrated VOLUME and independent GAIN |
| C · Constrained | Germanium stage with bounded operating parameters and a safeguarded scalar solve of the same Ebers–Moll equations. Calibrated VOLUME, output loading, and GAIN |
| D · Reduced | Same circuit parameters and controls as C. A reduced-order tangent approximation replaces the scalar iterations and retains the circuit's inductor, coupling and emitter states |

## Voicing and input calibration

B uses a 2.04 H, 7.5 kΩ nominal virtual pickup and 24.17 nF nominal coupling. Its added poles are a 209 Hz input high-pass and a 4.53 kHz output low-pass at VOLUME 50. With stock pickup and coupling, those two poles left 2.67 dB RMS of error in the linear fit. Adding a shelf to that stock input network still left 1.24 dB RMS. Retuning the input network made the two-pole EQ-only model sufficient. Raising BODY still opens the coupling capacitor toward 100 nF and moves the input high-pass toward 35 Hz. The PICKUP control varies series resistance and inductance around the nominal SINGLE setting.

C uses 1.15 H, 9.74 kΩ, and 66.22 nF at the nominal pickup and BODY setting. It uses one input high-pass at 209 Hz. The nominal output load has a 462 Hz shelf pole and a 7.88 kHz low-pass. The fit favors a broader clean response before the transistor and shapes the measured band-pass with passive-equivalent loading after it. In both variants the load is darkest at VOLUME 50. Its movement is independent of the monotonic level taper. At 1 kHz the level is corrected for the changing load and hits the supplied volume increments.

| Circuit constraint | A and B | C and D | First fit |
|---|---:|---:|---:|
| Supply voltage | 9 V | 9 V | 9 V |
| Virtual source sensitivity at GAIN 50 | 2 V/unit | 6.64 V/unit | 32.5 V/unit |
| Collector load | 10 kΩ | 14.71 kΩ | 33 kΩ |
| Collector operating voltage | ~7.1 V | 4.37 V | 4.31 V |
| Emitter resistor | 3.9 kΩ, fully bypassed at audio frequencies | 3.9 kΩ total with 12.25 Ω outside the bypass | 3.9 kΩ |
| Emitter bypass | 47 µF | 1.01 µF | 54 nF |

The transistor remains at 1.8 nA saturation current with forward and reverse betas of 100 and 8. The parts describe an effective model. The capture cannot identify the physical component values. The B/C/D GAIN multipliers are 1, 1.652 and 1.968 at 50, 75 and 100. Settings below 50 use the provisional taper from the first study. VOLUME and GAIN use smooth shape-preserving interpolation between the measured settings. The study exercises each pickup and body at fixed settings.

The nonlinear fit uses the supplied 440 Hz fundamental and THD curves, the high-level frequency-dependent THD, and a penalty on 1 dB onset error. It first adjusts linear voicing with transistor parameters fixed, then refines the bounded joint fit. It fixes the 9 V supply and transistor constants, searches collector load between 9 and 24.5 kΩ, collector bias between 3.9 and 7.35 V, and caps nominal sensitivity at 8 V/unit. The score penalizes high sensitivity, excessive off-harmonic energy, mean and peak solver updates, electrical residual and cap hits. Host cycles were measured after fitting, with the bounded update count used as the cost proxy during fitting.

## What failed in the first fit

The smaller emitter bypass leaves much more emitter degeneration at 440 Hz. The 33 kΩ collector load and lower bias move the stage closer to clipping in both directions, while the loss in input-to-collector sensitivity from the changed bypass required much greater virtual input voltage to recover the measured knee. At the assumed capture input of 0.10057 engine units, the nominal source can reach about 2.9 V peak after the input RC in the first fit. On a full-scale 1.5 kHz tone at maximum GAIN it reaches about 32 V peak. The virtual source lies before the pickup and coupling network. This still produces a much wider range of open-circuit forcing voltages than the stock circuit faces.

The stock predictor extrapolates the preceding two junction samples and limits the extrapolation. It misses the largest base-collector swings on saturation recovery. Each Newton update then clips the **pair** of voltage steps to a maximum 0.1 V, including moves in reverse bias where junction current is negligible. If the initial base-collector error exceeds about 3 V, a 30-update solve cannot even traverse that distance. The cap can return an unconverged state to the inductor and capacitor histories, so the following solve starts from a contaminated circuit state. This is a large-signal convergence failure. Raising the cap leaves that mechanism in place.

## Converged reference and bounded solver

The offline reference uses double-precision trapezoidal circuit states and exact Ebers–Moll exponentials. Absorbing the saturation-current offsets yields two equations in junction voltages and nonnegative exponential currents. Each diode-plus-resistor term inverts to the monotonic function whose solution satisfies `x + log(x) = z`. Eliminating both diode terms leaves one scalar, increasing, convex residual. The offline solver brackets that root and safeguards Newton with a bisection step. It checks the residual against the original electrical equations. An independent nested-Brent check over 1,088 junction pairs across both rates and all four circuit parameter sets agreed within 1.5×10⁻¹¹ V.

C keeps this reduction. It replaces the expensive diode inverses with interpolated tables totaling about 1.8 KiB and bounds the outer solve at eight updates, using bisection if the Newton step leaves its bracket. It starts from the present circuit forcing voltage each sample rather than predicting a junction from its previous samples. Reverse-biased junctions can move freely. The reverse-off case bypasses the second inversion where the neglected drop is bounded by 3.2 µV. Compared with the first calibration this approach changes how the equations are solved, while keeping the device law, capacitor histories, and collector bounds. D evaluates a single tangent approximation to the same coupled root. C and D add neither sample buffering nor oversampling.

The residual is the largest absolute error in either original junction equation, in volts. For C and D the diagnostic build reconstructs the high-conduction junction voltages from the solved currents so subtraction of large float companion voltages does not dominate the diagnostic. For A, B, and the first fit it uses their returned junction voltages and re-evaluates the exact exponentials. The diagnostic and uninstrumented builds are compared sample for sample. Solver update counts refer to 2×2 steps for A/B/the first fit, scalar updates for C, and diode evaluations for D. C updates may evaluate two diode inverses, so counts describe convergence and measured cycles describe cost.

### Isolation tests

At 48 kHz over 24,000 settled samples of the strongest reference 440 Hz tone, the first fit reached the cap 400 times. All 400 cap hits started with more than 3 V of base-collector error. Within the same first-fit voicing, restoring the 2 V/unit input sensitivity cut the count to zero. Substituting only the 10 kΩ collector load yielded 80 hits, restoring only the higher bias yielded 480, and restoring only the 47 µF capacitor yielded 736. The latter increases effective AC gain while retaining the excessive source drive. At full-scale 1,507 Hz and maximum gain, the first fit hit the cap on 14,345 of 24,000 samples. Reducing sensitivity alone left 2,769 hits. These one-factor controls support excessive virtual drive as the major trigger. Collector bias and bypass change where and how often the limiting is reached, and the stock algorithm can still cap on full-scale input.

## EQ, gain, compression and harmonics

![EQ, compression and distortion at both rates](voicing-and-distortion.png)

| Model | EQ RMS dB at 44.1 / 48 kHz | Maximum volume error at either rate | Maximum gain error across the table | Maximum 1 dB onset error at either rate |
|---|---:|---:|---:|---:|
| A · Stock | 6.05 / 6.09 | 9.55 dB | 5.96 dB, fixed gain | No 1 dB compression within the tested range |
| B · EQ only | 0.07 / 0.16 | <0.01 dB | 0.10 dB | 1.24 dB |
| C · Constrained | 0.45 / 0.41 | <0.01 dB | 0.10 dB | 0.89 dB |
| D · Reduced | 0.45 / 0.41 | <0.01 dB | 0.10 dB | 0.70 dB |
| First fit | 0.11 / 0.10 | <0.01 dB | 0.08 dB | 0.48 dB, with cap hits on the strong tones |

EQ RMS uses the 11 measured 80 Hz–8 kHz points referenced to 600 Hz. The 1 dB knee uses unit-slope lines fit to the three lowest 440 Hz input levels and piecewise interpolation between the same six-dB-spaced points as the physical data. C estimates −12.35 / −16.99 / −17.99 dB at GAIN 50 / 75 / 100. The physical estimates are −11.47 / −16.60 / −17.31 dB. Fundamentals in the comparison plots use a fixed offset per model and rate at the quietest nominal measurement. The compression and THD plots use the separate converged run for the first fit. The engine threshold, converter scaling, and output makeup are kept separate from the capture output level.

B closely reproduces the focused midrange and control feel without changing transistor parameters. Its distortion has a different character. At the loudest 440 Hz reference input, B reaches 57.9% THD at GAIN 50 and 66.7% at GAIN 100. C measures 19.6% and 24.3%, versus the physical 18.7% and 18.9%. At GAIN 100 the 48 kHz C response is 9.0 / 24.3 / 17.8% THD at 100 / 440 / 1,000 Hz, versus 12.1 / 18.9 / 11.2% measured. C cleans up toward 0.33% at the quietest nominal 440 Hz input. Its distortion also starts earlier and increases more gradually than measured, with 4.8% at −18 dB and GAIN 75 versus 0.16% in the capture. The fit kept the practical source sensitivity cap instead of forcing the measured sharp knee in THD.

| Model, 48 kHz | H2 | H3 | H4 | H5 |
|---|---:|---:|---:|---:|
| A · Stock | −14.0 | −24.3 | −36.4 | −53.9 |
| B · EQ only | −5.2 | −15.3 | −31.0 | −31.3 |
| C · Constrained | −17.7 | −17.9 | −23.7 | −30.3 |
| D · Reduced | −16.4 | −18.9 | −23.5 | −32.5 |
| First fit, separately converged | −17.1 | −17.7 | −22.7 | −31.3 |

Levels are dBc at 440 Hz, GAIN 50, and the strongest reference input. The JSON includes each harmonic at all levels and both rates, including the first fit's separate offline sweep. The physical measurements supplied total THD only. They cannot establish the relative levels of these individual harmonics.

## Tests at full scale and guitar levels

![Host cycle cost and equation residual](cost-and-residual.png)

Over 11.24 million full-scale stress samples across 44.1 and 48 kHz, C had **zero cap hits and zero residuals above 1 mV**, and needed at most four updates. The worst residual was about **17 µV** and its highest pre-output-stage peak was −10.9 dBFS. These stress cases use chirps, deterministic wideband input, square waves and impulses. They exercise PICKUP and BODY over 0–100, with GAIN and VOLUME set high. D is faster and finite, but on the same matrix it exceeds 1 mV on almost four million samples. D's one-tangent approximation leaves substantial error in saturation and is rejected as a substitute for C.

On the five bundled dry guitar loops the nominal median gain for A/B/C/D was about −0.6 dB relative to dry at both rates. At 48 kHz C's RMS changes range from −3.37 to +0.97 dB, and its peaks from −21.13 to −19.37 dBFS. The C guitar renders agree with their same-rate converged references to −95.6 dB RMS or better. D differs by as much as −29 dB RMS. C recorded zero cap hits on the loops. The first fit recorded several thousand.

Timing is isolated Apple Silicon CPU cycles per sample using five repeated renders. The raw data include the highest observed trial average and median for each stimulus. These are workload measurements. The eight-step cap bounds the C update count independently of input. It does not establish a specific cycle bound on pedal hardware.

| Model | Clean cycles/sample at 48 kHz | Strong reference 440 Hz | Full-scale 440 Hz | Full-scale 5 kHz | Worst median across probes, 44.1 / 48 kHz |
|---|---:|---:|---:|---:|---:|
| A · Stock | 130 | 206 | 243 | 1,719 | 2,130 / 2,077 |
| B · EQ only | 133 | 187 | 317 | 1,922 | 2,057 / 1,922 |
| C · Constrained | 123 | 295 | 265 | 323 | 331 / 336 |
| D · Reduced | 125 | 189 | 175 | 197 | 205 / 198 |
| First fit | 137 | 331 | 703 | 2,706 | 2,769 / 2,707 |

C costs about 5% less than stock on the clean probe and about 43% more at the strongest 440 Hz reference peak. It removes about 84% of the worst 48 kHz workload cost observed in A. The stock-solver B variant remains vulnerable to sudden voltage changes. It incurs 463,473 cap hits in the 48 kHz stress matrix, though its bundled guitar-loop renders never hit the cap.

## Remaining aliasing regression

![Frequency-dependent distortion and off-harmonic energy](frequency-distortion-and-aliasing.png)

At the strongest reference input, C's 48 kHz off-harmonic energy is **−35.5 dB at 1,507 Hz and −20.5 dB at 5,039 Hz**. Stock is −60.6 and −61.1 dB on those same probes. C matches the same-rate converged waveform to roughly −110 and −99 dB RMS, so the extra energy persists after numerical error has been removed. The 8× converged renders bring those two residuals down to −55.6 and −38.5 dB. The reported residual omits the fundamental, harmonics below Nyquist, and DC. It can include aliases, numerical artifacts and nonperiodic content. Comparing with the two converged rates distinguishes these effects better than inspecting the runtime FFT alone. The first fit's apparently low full-scale 5 kHz residual comes from a collapsed fundamental and output, as shown by its approximately 0 dB waveform difference from its offline reference.

A 400 Hz input-loading trial brought the 5,039 Hz reference residual down to about −95 dB at 48 kHz while retaining a close nominal EQ curve. It pushed the nominal 440 Hz compression onset to −6.18 dB, over 5 dB late, and still left the 1,507 Hz residual at −41.8 dB. The 650 and 1,000 Hz placements provided smaller reductions and also missed at least one compression target. Refitting the branch with an alias penalty retained too much energy at 1,507 Hz or lost compression fidelity. These trials are recorded separately from C.

The converged 5,039 Hz oversampling sweep at 48 kHz yielded about −21, −29, −37, −39 and −38 dB at 1×, 2×, 4×, 8× and 16× respectively. At the 44.1 kHz host rate the corresponding probe yielded −18, −36, −45, −48 and −49 dB. Using 2× would add circuit work and still fall well short of stock on this stimulus. This study uses oversampling for offline analysis only.

**Disposition:** C resolves the tested convergence and worst-case cost problems and meets the requested EQ, control and onset tolerances. Its aliasing regression and imperfect cleanup still prevent a release recommendation. B isolates the tonal contribution of the passive-equivalent voicing. D demonstrates the cost of one approximation and provides a measured reason to reject it. The comparison used isolated host code at fixed control settings, so pedal CPU, audibility, and live-control integration have not been validated.

## Reproduce

From the repository root, with a C compiler and Python with NumPy, SciPy and Matplotlib installed:

```sh
python3 tools/research/pedals/rangemaster/stability/measure.py build/rangemaster-stability
python3 tools/research/pedals/rangemaster/stability/fit.py --iterations 24
```

The [full results](results.json) contain per-rate metrics, matched reference residuals, per-case iteration distributions, cycle measurements, the first-fit isolation tests and the individual H2–H5 levels. The refit command searches around the retained operating domain and prints a proposed parts vector. Use `--input-lowpass-hz` to explore a fixed added input pole. B, C and D mute at VOLUME 0 and were monotonic across all 101 VOLUME and GAIN positions at 1 kHz at both rates. The stock pedal tests passed at 1× and 2×. The earlier calibration, benchmark data and plots were verified byte for byte.
