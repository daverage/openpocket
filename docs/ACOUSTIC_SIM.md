# **Electric-to-acoustic guitar simulation: DSP research**

The most promising approach is **a combination of pickup compensation, acoustic body convolution and frequency-dependent dynamic processing**, rather than conventional EQ or impulse responses alone.

For OpenPocket and the Blackbox, I would aim for something more convincing than a Boss AC-3 style simulator, using the existing DSP infrastructure wherever possible. It should work polyphonically with standard magnetic pickups, without requiring a hexaphonic pickup, dedicated pitch tracker or synthesised replacement notes.

There are four fundamental differences to address between an electric guitar signal and a microphone-recorded acoustic guitar:

- **Pickup response:** Magnetic pickups impose electrical resonances and position-dependent harmonic cancellations.
- **Body resonance:** An acoustic guitar radiates sound through its bridge, soundboard, air cavity and body.
- **String decay:** Acoustic guitars transfer string energy into the body more rapidly and in a frequency-dependent manner.
- **Attack characteristics:** Acoustic strings produce different transient energy, harmonic content and perceived brightness.

Most basic acoustic simulators concentrate on the first two. The research suggests that addressing the third and fourth is where we could make a meaningful improvement.

## **1. The most relevant academic research**

**A Digital Filtering Approach to Obtain a More Acoustic Timbre for an Electric Guitar**

Henri Penttinen, Vesa Välimäki and Matti Karjalainen, Helsinki University of Technology, 2000.

Directly applicable

[Research paper (PDF)](https://fileserver-az.core.ac.uk/download/30465379.pdf?utm_source=chatgpt.com)

This is particularly relevant because the researchers specifically investigated transforming signals from conventional magnetic guitar pickups into acoustic guitar tones.

They investigated two methods:

- Convolution using measured acoustic guitar body impulse responses.
- Transfer-function estimation through deconvolution of spectrally rich signals.

They also separated the lowest acoustic body resonances into controllable IIR resonators. The resulting simulations reproduced important soundbox resonances between approximately 80 and 200 Hz, alongside the more complex reverberant characteristics of the acoustic guitar body.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://fileserver-az.core.ac.uk\&sz=32)

fileserver-az.core.ac.uk+1



This gives us an established basis for a hybrid FIR/IIR acoustic simulator that should be relatively economical to implement.

**Electric-to-acoustic pickup processing for string instruments**

Mark Rau, Jonathan S. Abel, Doug James and Julius O. Smith III, Stanford University, 2021.

[Research paper and project](https://graphics.stanford.edu/~djames/publication/electric-to-acoustic-pickup-processing-for-string-instruments-an-experimental-study-of-the-guitar-with-a-hexaphonic-pickup/?utm_source=chatgpt.com)

This takes the concept considerably further. Rather than simply matching frequency response, the researchers model the way an acoustic guitar body absorbs energy from vibrating strings.

Their algorithm uses measured bridge admittance, digital filtering, onset detection and time-varying frequency-dependent damping.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://graphics.stanford.edu\&sz=32)

Doug L. James



The limitation is that their experimental implementation uses a hexaphonic pickup. We cannot directly reproduce its per-string processing using a conventional mono guitar input, but we can investigate a multiband approximation without explicit note tracking.

This is probably the most interesting research direction for making our simulation sound less like an equalised electric guitar and more like an acoustic instrument.

## **2. Open-source implementations worth investigating**

There are several projects that provide useful components, although I have not found a complete, validated open-source electric-to-acoustic simulator that I would recommend porting wholesale.

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

**Tone Trixter**

[dylangmiles/pico-tone-trixter](https://github.com/dylangmiles/pico-tone-trixter?utm_source=chatgpt.com)

A working embedded acoustic guitar modelling pedal using partitioned FFT convolution on an RP2350.

- 2,048-tap impulse responses at 48 kHz.
- Reported 7.1 ms end-to-end latency.
- Includes IR capture methodology and acoustic guitar profiles.
- Split head and tail convolution processing.

Particularly useful as a reference for efficient embedded convolution. Its existing profiles are for piezo pickups, however, so they should not be directly reused for electric guitar without compensation.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

dylangmiles/pico-tone-trixter · GitHub



[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

**SoundShed Guitar**

[webprofusion/soundshed-guitar](https://github.com/webprofusion/soundshed-guitar/blob/main/docs/fx-library.md?utm_source=chatgpt.com)

Contains a particularly interesting pickup-matching implementation based on measured pickup frequency responses. It uses pole-zero biquad filtering to compensate for source pickup resonance.

This could provide the basis of our single-coil, P90 and humbucker input compensation.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub



[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

**GuitarSim**

[jlee1549/guitarsim](https://github.com/jlee1549/guitarsim?utm_source=chatgpt.com)

Physical modelling of guitar pickups and electronics, including P90s, PAF humbuckers, Telecaster and Stratocaster pickups.

Models inductance, capacitance, resistance, pickup loading, eddy-current losses and pickup position. Useful for understanding and designing inverse pickup response filters.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub



[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

**Vic's Acoustic IR Generator**

[vicwomg/vics-ir-generator](https://github.com/vicwomg/vics-ir-generator?utm_source=chatgpt.com)

An FFT-based acoustic transfer-function generator that prioritises musical results over exact spectral matching.

Useful as an offline tool for developing our own IRs, particularly its approach to smoothing and avoiding excessive resonance.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

vicwomg/vics-ir-generator · GitHub+1



[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

**Acoustic IR Studio**

[paulmcevoy75/acoustic-ir-studio](https://github.com/paulmcevoy75/acoustic-ir-studio?utm_source=chatgpt.com)

A more accessible implementation of paired pickup and microphone recording, with IR generation.

Potentially useful for capturing reference acoustic guitars and evaluating transfer-function algorithms.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

paulmcevoy75/acoustic-ir-studio · GitHub



## **3. Why pickup-specific compensation is essential**

This is potentially the biggest improvement we could make over existing acoustic simulation pedals.

SoundShed's published pickup modelling data gives the following representative resonant frequencies and Q factors.

### **Representative magnetic pickup resonances**

Based on SoundShed's measured-response model fits

Strat-style single coil, neck

3,551 Hz

Q: 1.33

Single coil, bridge

3,217 Hz

Q: 1.23

P90

1,577 Hz

Q: 1.09

Humbucker, neck

2,800 Hz

Q: 1.01

Humbucker, bridge

2,343 Hz

Q: 0.97

These are representative model values, not universal specifications for each pickup type.

Source: [SoundShed pickup modelling documentation](https://github.com/webprofusion/soundshed-guitar/blob/main/docs/fx-library.md?utm_source=chatgpt.com).&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub



Applying the same acoustic simulation to each of these pickups will produce substantially different results.

| Pickup          | Typical challenge                                      | Proposed compensation                                         |
| --------------- | ------------------------------------------------------ | ------------------------------------------------------------- |
| Single coil     | Pronounced upper-mid resonance, potentially thin body  | Resonance reduction and lower-mid restoration                 |
| P90             | Strong midrange and relatively broad resonance         | Midrange correction and controlled top-end recovery           |
| Humbucker       | High output, thicker low mids, reduced upper harmonics | Gain compensation, low-mid reduction and presence restoration |
| Split humbucker | Different resonance and output from a full humbucker   | Separate profile if necessary                                 |

I would implement a regularised inverse pickup filter using one or two biquads, rather than simply applying different treble and bass settings.

Crucially, the inverse filter must not attempt to recover deep spectral nulls caused by pickup positioning or humbucker coil spacing. Doing that would amplify noise without genuinely restoring the missing information.

The pickup correction and acoustic body model should be independent. This means three pickup profiles and three acoustic body models require six sets of model coefficients, rather than nine independently designed simulations.

## **4. What commercial pedals get right and wrong**

[BOSS AC-3 Acoustic Simulator Effects Pedal | Music & Arts](https://images.openai.com/static-rsc-4/kERcG3kaegHKBMLWiUe12BVfEGDORjVC3SJ-EmXoK5oNruvZkNiZJxgfaGRm3lw3nHHMXZkWLbS46-E9nb9qYEOGktbOK5OiNQ079YH8HrVTeVduzk1cuEzVQpcyQR2rOAD43H9OX4qC9gnovAlFaO-qCufmJ1PUMr9f2UXou0c?purpose=inline)

**Boss AC-3**

The established benchmark. Standard, Jumbo, Enhanced and Piezo modes with body and top controls.

User feedback repeatedly identifies high-frequency hiss, sensitivity to pickup selection and better results through full-range systems. A convincing live sound is possible, but it is not universally convincing in isolation.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://www.thomann.co.uk\&sz=32)

Thomann UK+1



[Hotone Omni AC Acoustic Simulator Pedal | Sweetwater](https://images.openai.com/static-rsc-4/XR5P_rImQ55llzc62nErovoB0iX6I_R1NFEVY7hjIYJSJrrM-G0kgeKp9bSghHgHmPgfZfi348mYq2f8heE9Mk4trGiNyc4bKSYFjQ5Q3xDZY5XPKBs0eZ7Xl8iXSjdOC5IJVYWnqUN6stzkMmjv3yAn4aQsHzD_8LXi1ozgB0s?purpose=inline)

**Hotone Omni AC**

A more extensive modelling and EQ approach.

Some users prefer its realism over the Boss, but report significant setup complexity and difficulty finding settings that work across different pickup types.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://www.reddit.com\&sz=32)

Reddit



[Nux Optima Air NAI 5 Pedal de Efeitos Pré-Amplificador Guitarra - Compra na Egitana em Portugal](https://images.openai.com/static-rsc-4/guMFMLMVDY2r8-cYwTMVsSN9MV-yYZNCtBQkXRTQHjABi7IwEcv13KguZ_vjY1YeezQXFLyqYJq-2XwFYnL9L_OCftmvstv8rX7FihhVqBSn09SZ3Si-6TKJ0eSE4EY4-KJJy00R-9yudjsOaaFqFiiRSy04pYu3hhVs92yfWd4?purpose=inline)

**NUX Optima Air**

Probably the most relevant commercial architecture to our project.

It uses acoustic IR profiles optimised for different guitars and pickup types, with EQ and custom profile capture. This supports the pickup-specific modelling approach rather than one universal acoustic filter.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://nuxaudio.com\&sz=32)

NUX Audio



[Mooer MAG1 Acoustikar Acoustic Guitar Simulator Pedal at Gear4music](https://images.openai.com/static-rsc-4/b2TspToZYRBl7P3_7YpZD6W8-wXcPQw7Y0Hj5lCncxI9FUeJlKZc6sCnImJcizHAjSkjqph-EFIJl_bNPVoNazB-FVdVJQA8hgE56ep0mCtJ4kfv7xnVVWH9yzSwJzEKvo00bBDhvGp6HxhLhYJfMh9OfpgcLOgdsLTiP4cGhAU?purpose=inline)

**Mooer Acoustikar**

A simpler alternative to the AC-3. Reviews describe convincing percussive textures but also noise and limitations in overall authenticity.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://guitarsforidiots.com\&sz=32)

Guitars For Idiots



### **Consistent findings from guitarists**

- There is no universally optimal pickup position.
- P90s can produce particularly convincing results with certain simulators.
- Humbuckers can sound excessively dark or thumpy.
- Excessive treble boost creates a glassy, artificial sound and exposes pickup noise.
- Full-range output is generally preferable to a conventional electric guitar cabinet.
- A useful live acoustic sound is a more realistic objective than an indistinguishable studio recording.

The strongest opportunity is to make the effect less dependent on external EQ and experimentation.

# **Build specification: OpenPocket Acoustic Simulator**

## **1. Objective**

Develop a high-quality, polyphonic acoustic guitar simulation effect for the OpenPocket Blackbox firmware, capable of transforming a standard electric guitar into a convincing microphone-recorded steel-string acoustic guitar.

The implementation should support single-coil, P90 and humbucker pickups, preserving natural playing dynamics, chord articulation, fingerpicking and strumming.

The target is to exceed conventional EQ-based acoustic simulators and compete sonically with dedicated pedals such as the Boss AC-3, Hotone Omni AC and NUX Optima Air.

Prioritise sound quality before DSP optimisation, then adapt the implementation to the Blackbox's available processing and memory resources.

## **2. Core requirements**

- Fully polyphonic processing from a standard mono guitar input.
- No pitch tracking, note detection or oscillator-based resynthesis required.
- Pickup-specific frequency compensation.
- Realistic acoustic soundboard and body resonances.
- Frequency-dependent string decay and damping.
- Natural acoustic transient characteristics.
- Low noise and minimal additional latency.
- Compatibility with fingerpicking, strumming, open chords, barre chords and single-note playing.
- Reuse existing OpenPocket DSP primitives where technically appropriate.

## **3. DSP signal architecture**

## **4. Algorithm specifications**

### **Stage 1: Pickup compensation**

Implement a regularised inverse pickup frequency response using a small cascade of IIR biquad filters.

Provide three initial pickup profiles:

| Profile   | Processing objective                                              |
| --------- | ----------------------------------------------------------------- |
| SINGLE    | Reduce electrical resonance, restore body and retain articulation |
| P90       | Correct midrange emphasis and recover acoustic clarity            |
| HUMBUCKER | Reduce excessive low-mid energy and recover upper harmonics       |

Use measured pickup response models from SoundShed and GuitarSim as starting points, not definitive calibration data.

The underlying inverse response should follow the principle:

\\[ H_c(f)=\frac{H_p^\*(f)}{|H_p(f)|^2+\lambda(f)} \\]

Where \\(H_p\\) is the estimated pickup response and \\(\lambda\\) controls regularisation and prevents excessive amplification.

Generate the filter coefficients offline and approximate the resulting correction using biquads.

Implementation constraints:

- Limit inverse gain initially to approximately +6 dB.
- Do not attempt to reconstruct deep pickup-position cancellation nulls.
- Avoid excessive high-frequency noise amplification.
- Compensate for typical pickup output differences.
- Preserve the original playing dynamics.

References:

[SoundShed pickup modelling](https://github.com/webprofusion/soundshed-guitar/blob/main/docs/fx-library.md?utm_source=chatgpt.com) · [GuitarSim](https://github.com/jlee1549/guitarsim?utm_source=chatgpt.com)

### **Stage 2: Input conditioning**

Condition the compensated signal before acoustic processing.

| Parameter         | Initial investigation range |
| ----------------- | --------------------------- |
| High-pass filter  | 45–65 Hz                    |
| Low-pass filter   | 10–14 kHz                   |
| Gain compensation | Pickup dependent            |
| Filter order      | 1st or 2nd order            |

Reuse the existing noise gate and hum suppression functionality rather than introducing a separate gate inside this effect.

Do not aggressively compress or normalise the input. Acoustic guitar dynamics are a significant component of perceived realism.

### **Stage 3: Acoustic transient reconstruction**

Implement a frequency-dependent transient shaper that increases the perceived acoustic string attack without introducing artificial clicking, fizz or broadband brightness.

Use causal envelope followers operating in complementary frequency bands.

Initial frequency bands:

| Band         | Purpose                         |
| ------------ | ------------------------------- |
| Below 250 Hz | Body and low-string energy      |
| 250–1,200 Hz | Fundamental and woody character |
| 1.2–3.5 kHz  | String articulation             |
| 3.5–8 kHz    | Pick attack and acoustic detail |

For each band, compare fast and slow envelope followers to derive a continuous transient estimate.

Initial parameters to investigate:

- Fast envelope: 0.5–3 ms.
- Slow envelope: 20–60 ms.
- Maximum transient enhancement: 3–6 dB.
- Enhancement recovery: 15–50 ms.

Apply enhancement primarily to the upper-mid and treble bands, whilst avoiding excessive amplification of fret noise and electrical interference.

Do not generate independent noise bursts or synthetic pick sounds. The effect should remain directly related to the input performance.

### **Stage 4: Dynamic acoustic string damping**

This is the most experimental component and potentially the primary differentiator from conventional acoustic simulation pedals.

Electric guitar strings generally retain energy differently from acoustic guitar strings because an acoustic soundboard acts as a frequency-dependent mechanical load.

Implement a multiband approximation of the bridge-admittance damping method described by Rau et al.

For a simplified exponential model, the required additional damping is:

\\[ g_b(t)=e^{-t\left(\frac{1}{\tau\_{a,b}}-\frac{1}{\tau\_{e,b}}\right)} \\]

Where:

- \\(\tau\_{a,b}\\) is the target acoustic decay constant for band \\(b\\).
- \\(\tau\_{e,b}\\) is the estimated electric guitar decay constant.
- \\(g_b(t)\\) is the additional band gain envelope.

Use measured acoustic recordings to establish appropriate target decay characteristics.

The algorithm must:

- Preserve strong initial attack energy.
- Reduce unnaturally persistent electric guitar sustain.
- Apply different damping characteristics across frequency bands.
- Respond continuously to new excitation.
- Avoid abruptly resetting the entire decay envelope during strumming.
- Avoid pumping, stuttering or suppressing quieter notes within a chord.

Because the input is polyphonic and mono, independent string damping cannot be reproduced precisely. Use conservative continuous multiband processing rather than attempting to infer individual notes.

Reuse the same filter bank and envelope followers as Stage 3 where practical.

Primary reference: [Electric-to-acoustic pickup processing for string instruments, Stanford University](https://graphics.stanford.edu/~djames/publication/electric-to-acoustic-pickup-processing-for-string-instruments-an-experimental-study-of-the-guitar-with-a-hexaphonic-pickup/?utm_source=chatgpt.com).

### **Stage 5: Acoustic body modelling**

Implement a hybrid acoustic body model combining low-frequency IIR resonators with FIR convolution.

Conceptual parallel modal and residual body model. Fit both components jointly to prevent duplicated resonances and phase cancellation.

**5a. IIR modal resonators**

Use approximately 3–6 damped resonators to model the principal low-frequency acoustic body modes.

| Resonance                   | Initial search range |
| --------------------------- | -------------------- |
| Main air cavity             | 85–115 Hz            |
| Main soundboard             | 150–210 Hz           |
| Coupled body/back modes     | 190–300 Hz           |
| Additional structural modes | 300–500 Hz           |

These are investigation ranges, not fixed resonant frequencies.

Fit frequencies, gains, damping coefficients and phase relationships to measured acoustic impulse responses.

For an individual modal resonator:

\\[ r=e^{-\pi f_0/(Qf_s)} \\]

\\[ a_1=-2r\cos(2\pi f_0/f_s) \\]

\\[ a_2=r^2 \\]

Use measured modal amplitudes and decay characteristics to determine the numerator and overall contribution.

**5b. FIR convolution**

Use a short acoustic body impulse response to reproduce complex higher-frequency resonances, acoustic radiation and microphone character.

Benchmark the following lengths:

128 taps

2.7 ms

256 taps

5.3 ms

512 taps

10.7 ms

1024 taps

21.3 ms

2048 taps

42.7 ms

Impulse response duration at 48 kHz, not processing latency.

Investigate direct convolution, existing cabinet convolution infrastructure and partitioned FFT convolution.

Use minimum-phase conversion where appropriate, but evaluate against the original measured response to ensure acoustic transient and resonance characteristics are not unnecessarily lost.

Do not simply cascade a full acoustic IR with separately modelled body resonances. Extract a residual response or fit the complete hybrid model jointly.

References:

[Penttinen et al. acoustic guitar filtering research](https://fileserver-az.core.ac.uk/download/30465379.pdf?utm_source=chatgpt.com) · [Tone Trixter embedded convolution](https://github.com/dylangmiles/pico-tone-trixter?utm_source=chatgpt.com)

## **5. Acoustic instrument models**

Develop three genuinely distinct steel-string acoustic models.

[Martin D-28 Standard Series Acoustic Guitar - Natural With Case](https://images.openai.com/static-rsc-4/VMN1raCH514SnpI5AwYdYuDlFpMI_T6GKi4s_BQEJxKygro_3uJP_dem2Vx9d_K2hOwmTLk93T9ReZvSLlhLLIjWF0Vcj2UTiiagCLdjeV5i6EcjgOsiJa3JNNT39jbOM75hcmDL2gQ2BkOkV6r0VSH45ZxUQCFk4ht251jxxuE?purpose=inline)

**DREADNOUGHT**

Full-bodied, balanced acoustic tone with strong bass response and natural strumming articulation. Default model and primary development target.

[Eastman E20OM Orchestra Acoustic Guitar in Natural with Case | Cream City Music](https://images.openai.com/static-rsc-4/a3bjiWo7SG4WuQxiM-4t4EY0TRapp3299OfOcLWH2mKJR1UjxixH7XJC3BccwH9wlRfavNM5gUQqmG0_G4KeRgP14ABVIdB-3HMi-E2r5ArQMVc_RKsEU5oJkLxJXOX079_RjWlc2eKH1IU8aQIz60JsZMyzCeY_0FqmeanEWwU?purpose=inline)

**ORCHESTRA**

More focused bass, balanced midrange and articulate fingerpicking response.

[Guild F-40 Standard Jumbo Acoustic Guitar - Natural  - 614252349758](https://images.openai.com/static-rsc-4/UXIutpjuqkXZ4TMgXtf0VnFYzLCxc2jUgt3A-3hjzH0Rwv0zxEvOfQz7aZEt7K8vaTb870B_UTggeB8OKH4bq9dJVyD5R2eSYkrLrgzBPHuAwZTOLc9S6FP4LdIrKLeWfNPGLrXNfRrao2syVM7AJV_UphwjC8CohgbxwP1iVMY?purpose=inline)

**JUMBO**

Larger, fuller perceived body with broader low-frequency resonance and sustained acoustic character.

Each model should have its own measured or independently fitted body response, modal coefficients and damping targets.

Do not create three variations of the same IR using simple EQ adjustments.

## **6. User controls**

Keep the main interface simple. The complexity should exist inside the algorithm, not in the user interface.

## **ACOUSTIC**

Proposed interface

Pickup

SingleP90Humbucker

Body model

DreadnoughtOrchestraJumbo

Interface concept only. The controls do not process audio here.

| Control | Function                                           |
| ------- | -------------------------------------------------- |
| PICKUP  | Select input compensation profile                  |
| MODEL   | Select acoustic instrument                         |
| BODY    | Adjust acoustic body resonance contribution        |
| TOP     | Adjust string articulation and acoustic brilliance |
| LEVEL   | Output gain                                        |

BODY should modify the relative contribution of the acoustic resonant structure, rather than acting as a bass control.

TOP should adjust both acoustic spectral balance and transient enhancement, rather than simply increasing treble.

The dynamic damping characteristics should be calibrated internally for each acoustic model.

If parameter slots are limited, implement DREADNOUGHT, ORCHESTRA and JUMBO as separate effect entries sharing the same DSP engine.

## **7. IR generation and reference data**

Do not rely on arbitrary commercial acoustic IRs or use a piezo-to-microphone IR as a magnetic-pickup-to-acoustic transfer function.

Investigate three source types:

| Source                                               | Suitability                                                    |
| ---------------------------------------------------- | -------------------------------------------------------------- |
| Measured acoustic bridge-to-microphone body response | Preferred physical reference                                   |
| Paired acoustic pickup and microphone recordings     | Useful after accounting for pickup characteristics             |
| Electric-to-acoustic spectral matching               | Useful for broad voicing, less reliable for physical modelling |

Use regularised spectral estimation when generating transfer functions:

\\[ H(f)=\frac{S\_{yx}(f)}{S\_{xx}(f)+\lambda(f)} \\]

Use multiple excitation signals or recordings to reduce sensitivity to particular notes and chords.

Apply appropriate smoothing, gain limiting and impulse response windowing. Retain low-frequency modal structure and avoid flattening the characteristics that make individual acoustic guitars recognisable.

Useful resources:

- [Vic's Acoustic IR Generator](https://github.com/vicwomg/vics-ir-generator?utm_source=chatgpt.com)
- [Acoustic IR Studio](https://github.com/paulmcevoy75/acoustic-ir-studio?utm_source=chatgpt.com)
- [Tone Trixter](https://github.com/dylangmiles/pico-tone-trixter?utm_source=chatgpt.com)

Verify the licence of all source code, recordings and impulse response assets before incorporating them into the firmware.

## **8. Development sequence**

Build incrementally so that every component can be assessed independently.

01

**Baseline simulation**

Pickup compensation and a full-length reference acoustic IR. Establish the best achievable static filtering result.

02

**Hybrid body model**

Replace the full-length IR with a fitted IIR modal model and short residual FIR. Compare against the baseline.

03

**Transient reconstruction**

Introduce multiband transient shaping. Optimise attack realism without increasing noise.

04

**Dynamic damping**

Introduce acoustic decay modelling using the shared filter bank. Test whether it materially improves perceived authenticity.

05

**Pickup calibration**

Refine single-coil, P90 and humbucker compensation using real guitar recordings.

06

**Additional body models**

Develop independently fitted Orchestra and Jumbo models.

07

**Embedded optimisation**

Reduce CPU and memory usage without sacrificing audible quality. Integrate with the firmware and preset system.

Each additional processing stage must demonstrate a perceptible improvement over the previous version. Remove stages that increase complexity without improving the acoustic character.

## **9. Validation and benchmarking**

Create a repeatable host-side test harness before deploying to the Blackbox.

### **Input test material**

Record clean DI performances across all three pickup types, including neck and bridge positions.

Include open chords, barre chords, fingerpicking, arpeggios, aggressive strumming, palm muting, sustained chords, single notes, bends and natural harmonics.

Capture reference acoustic guitar recordings using equivalent musical passages wherever possible.

### **Comparative processing**

Render identical electric guitar DI recordings through:

| Variant | Processing                                   |
| ------- | -------------------------------------------- |
| A       | Unprocessed DI                               |
| B       | Conventional acoustic EQ                     |
| C       | Acoustic IR only                             |
| D       | Pickup compensation + acoustic IR            |
| E       | Hybrid modal/FIR body model                  |
| F       | Hybrid model + transient processing          |
| G       | Complete algorithm including dynamic damping |

Loudness-match all variants for listening comparisons. Retain unmatched versions for objective gain and dynamic response measurements.

### **Measurements**

| Metric                      | Purpose                          |
| --------------------------- | -------------------------------- |
| Long-term average spectrum  | Overall acoustic tonal balance   |
| Spectral centroid over time | Natural evolution of brightness  |
| Multiband decay curves      | Acoustic sustain characteristics |
| Attack rise time            | Pick and finger articulation     |
| Crest factor                | Preservation of playing dynamics |
| Modal frequency and decay   | Body modelling accuracy          |
| Noise floor                 | Pickup compensation artefacts    |
| End-to-end latency          | Live playability                 |
| Peak callback load          | Embedded processing stability    |
| RAM and flash consumption   | Firmware integration             |

Perform blind listening comparisons against commercial acoustic simulation pedals if recordings or hardware are available.

Do not optimise solely for spectral similarity. An algorithm with a closer frequency response can still sound less natural due to poor transient behaviour or excessive resonant ringing.

## **10. Embedded performance targets**

These are provisional engineering targets, subject to profiling on the existing Blackbox firmware.

| Metric                                      | Target                               |
| ------------------------------------------- | ------------------------------------ |
| Additional algorithmic latency              | Below 2 ms                           |
| Pitch tracking overhead                     | None                                 |
| Dynamic memory allocation in audio callback | None                                 |
| Audio callback overruns                     | Zero                                 |
| FIR length                                  | Preferably 256–512 taps if validated |
| Additional IR storage                       | Shared across pickup profiles        |
| Processing precision                        | Match existing DSP architecture      |
| Parameter transitions                       | Smoothed and click-free              |

Reuse existing cabinet convolution code if its architecture, IR length and latency are suitable.

Reuse the same multiband decomposition for transient shaping and dynamic damping. Avoid duplicated filter banks and unnecessary FFT analysis.

Do not remove or degrade the existing high-quality polyphonic octave, octave fuzz or other effects to accommodate the acoustic simulator without profiling first.

## **11. Firmware integration**

Place the acoustic simulator after input noise suppression and before modulation, delay and reverb.

It should normally operate with electric guitar amplifier and cabinet modelling bypassed.

Recommended acoustic signal chain

Noise gate / hum suppression

**ACOUSTIC SIMULATOR**

Optional acoustic compression or EQ

Modulation / ambience

Full-range output

The effect must work within the existing block architecture and coexist with the separate always-on Valve processor, although it should be evaluated with Valve bypassed during initial acoustic modelling tests.

## **12. Acceptance criteria**

The finished effect must:

- Produce a recognisably acoustic guitar tone across single-coil, P90 and humbucker inputs.
- Preserve polyphonic chord clarity and natural playing dynamics.
- Demonstrate an audible improvement over conventional EQ and standalone acoustic IR processing.
- Avoid artificial high-frequency fizz, exaggerated bass resonance and metallic ringing.
- Avoid digital artefacts during sustained notes, note transitions and parameter changes.
- Provide useful acoustic tones with minimal user adjustment.
- Operate reliably within the Blackbox's DSP and memory constraints.

## **13. Design priorities and limitations**

| Priority | Technology                                  | Confidence   |
| -------- | ------------------------------------------- | ------------ |
| 1        | Measured acoustic body convolution          | High         |
| 2        | Pickup-specific inverse filtering           | High         |
| 3        | Hybrid IIR/FIR body modelling               | High         |
| 4        | Frequency-dependent transient shaping       | Medium       |
| 5        | Polyphonic multiband dynamic damping        | Experimental |
| 6        | Neural modelling or pitch-based resynthesis | Defer        |

The strongest foundation is the combination of the Penttinen acoustic filtering research, measured pickup compensation and efficient embedded convolution.

The Stanford bridge-admittance research offers a potentially significant improvement, but its per-string method cannot be directly reproduced from a standard mono pickup. The proposed multiband adaptation requires validation and should not compromise an otherwise successful acoustic simulator.

**Build the best static acoustic simulation first, then introduce dynamic processing only where it demonstrably makes the instrument sound more acoustic.**

The proposed parameter ranges, three body models and latency targets are engineering decisions for the initial implementation, not measured results. The current firmware source, available DSP headroom and individual repository licences have not been independently verified as part of this specification.

---

# **Implementation status (v101, SPECIAL FX → ACOUSTIC SIM)**

Code: `engine/px_acsim.h` (included by `engine/px_dsp.c`), SFX type id 21 (`PX_SFX_ACSIM`, appended; no ids renumbered). Test: `tests/engine/acsim_test.c` (in `make test`). Controls as §6, except that take 6 replaced PICKUP with BLEND (PIEZO … MIC): BLEND, MODEL (DREAD / ORCH / JUMBO), BODY, TOP, LEVEL (±12 dB).

| Stage | Built as | Differs from the spec |
| --- | --- | --- |
| 1 Pickup | Resonance cut at the SoundShed fit, a top shelf capped at +6 dB (the regularisation), a low-mid correction, an output trim. Take 6: fixed to the single coil (the owner's guitar); the P90 and humbucker profiles went with the selector. **Take 7:** MIC 100 sounded like a piezo to the owner: on DI-3 it was 8–10 dB short at 1.2–5 kHz against the Thomann mic recording of their model (the body is a piezo-to-mic fit, and a magnetic pickup is far darker than a piezo). The stage now lifts +12 dB at 2.2 kHz (Q 1.2) and shelves +9 dB at 5 kHz, with no resonance cut: MIC 100 is within about 1.5 dB of that recording at 2–8 kHz, and PIEZO near the Thomann piezo up to 3 kHz | Hand-voiced, not solved from H_c = H_p* / (abs(H_p)² + λ); single coil only |
| 1b Exciter (take 2) | The 2.2–6 kHz band, divided by its own level, shaped (½\|u\| + ½u\|u\|), high-passed at 3.5 kHz, multiplied by the level again; TOP sets the amount (0.6 at TOP 50, 1.2 at 100), a level floor keeps hiss out | Not in the spec: the owner's single-coil DI has almost nothing above 5 kHz (−31 dB at 6.3 kHz, −50 dB at 10 kHz against 1 kHz), which no capped inverse filter can restore. Take 1 came out darker than the DI. Take 2 ran it at 2.0, and its intermodulation on full chords was heard as clipping; it was the only stage adding measurable distortion. Take 5 still sounded a little distorted at 0.6, so **take 6 removed it**: the fitted air shelf now supplies the top |
| 2 Conditioning | The body's low cut and a 12 kHz low-pass, 2nd order; no gate or compressor inside | — |
| 3 Attack | 4 bands (top-down high-pass split at 3.5 k, 1.2 k, 250 Hz, sums back exactly); attack = the rise of each band's 8 ms level over its 6 ms-smoothed log, up to TOP × 6 dB, none below 250 Hz, gated below −62 dB | Fast/slow envelope ratio was tried first: the beats between a chord's partials in one band read as constant attacks |
| 4 Decay | g_b(t) = exp(−t(1/τa − 1/τe)), t kept per band; each band also keeps a peak level that falls at a third of the electric rate, and a new note that tops it by r (log2) scales t by 2^−r (a note out of silence starts afresh, one half as loud as the ringing halves the age, beating changes nothing). The damping is also capped at 2.5 × (τe/τa − 1) × the band's fall from that peak: a ringing note falls away from it and gets its whole decay, steady strumming hardly falls and keeps its level; capped at −18 dB | Deriving t from the band level was tried first: the soft split lets strong low partials set the upper bands' level. Take 1 wound t back only on a fast rise (over the level smoothed by 6 ms), which missed notes played over ringing strings: in continuous playing the sound sank 8–10 dB and dulled until a pause (owner's recording `acsim quiet.wav`). Take 2 added the rewind alone, which still sank 9 dB in steady strumming (`Orch-2.wav`, `Dread-2.wav` from `DI-3.wav`; the pedal matched the engine within −28 dB): each strum topped the last one's falling peak by only a dB. Take 3 adds the cap |
| 5 Body | 4 modal resonators (spec formula) and a short wooden tail, both in parallel with a 3-biquad radiation EQ (box scoop, presence, air), after a per-body 2nd-order low cut. **Take 5: DREAD is fitted to the owner's own Yamaha**: the mean of three piezo-to-microphone IRs they generated (Vic's IR generator, cuki M and Std; 1.8 dB rms apart; a fourth, cuki Std_Bld, is a blend with less body and was left out). Fitted over 70 Hz–12 kHz to 1.4 dB rms: low cut 104 Hz, modes 128.5 / 228 / 519 / 597 Hz (Q 8.6 / 4.2 / 13.7 / 8.8, gains 0.99 / 6.45 / 0.33 / 0.60), scoop −10.1 dB at 564 Hz (Q 4), presence −3.5 dB at 2.74 kHz (Q 4), air shelf +12.7 dB at 8.5 kHz. Take 4 had fitted DREAD to a Thomann demo of the same model (piezo and Schoeps pair recorded together): it agreed on the body (+12…+21 dB at 200–250 Hz) but cut steeply below 100 Hz and had no air, likely its room and mic. ORCH and JUMBO are that fit scaled ×1.12 and ×0.9 in frequency. Tail: 4 delay lines (83/131/179/241 samples × 0.88–1.15 by model) mixed by a Hadamard matrix, damped above 3.5 kHz, T60 70–110 ms, level 0.11–0.13 at BODY 50 | The measured response is piezo-to-mic, which §7 warns is not a magnetic-to-acoustic transfer: it is used for the body only (the pickup stage stays), and not below 90 Hz, where it mostly reflects the piezo's deep bass. Takes 1–3 had designed bodies adding about 2 dB at 125–400 Hz, where the real body adds 12–25 dB. Neither the Thomann recordings nor the owner's IRs are in the repository: only the fitted numbers |
| 6 Blend (take 6) | PIEZO … MIC: stages 1–4 without the body (what a saddle piezo hears) crossfaded against the miked body; the piezo side is raised by the measured mic-over-piezo level (take 7: 3.7 / 4.3 / 3.7 dB for DREAD / ORCH / JUMBO, A-weighted on DI-3 and the bundled loops; it varies ±5 dB with the material, as the body's lows do) so the two sit level | Not in the spec |

Cost: 5 envelope followers, a 4-line feedback network and the stages' biquads; gains every 4 samples. Host 1.06 ms/s, which scales to about 14.6 % of a pedal block (`docs/pxcost.js`, estimate). No added latency, about 5 KB of state (mostly the tail's lines), no allocation. Loudness at defaults matched to bypass on the bundled loops (`SFX_DB[21]`). Every existing type is bit-identical to v100.

**Take 5 measured (the engine, defaults, DI-3 strummed, 1/3-octave dB against 1 kHz):** DREAD +18 dB at 200–250 Hz, 8–10 kHz 10–13 dB over the DI, centroid 376 Hz (take 3: 840 Hz); ORCH 408 Hz, JUMBO 322 Hz. Level over 14 s holds within about ±2 dB of the DI; peaks −7…−8 dBFS (DI −7.1).

**Open:** DREAD's body is fitted to one guitar (the owner's) and its IRs' mic setup; ORCH and JUMBO are scaled from it; the per-band τa/τe and the single-coil curve are still designed from the published ranges. Take 5 was heard on the pedal ("a little distorted"); take 6 was heard with MIC sounding like a piezo (too dark, see stage 1); take 7 is unheard, and there is no pedal load reading. The §9 A–G comparison harness is not built.
