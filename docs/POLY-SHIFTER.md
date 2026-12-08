# POLY SHIFTER (retired in v106)

> Retired in v106: PITCH SHIFT replaces it, and saved POLY SHIFTER presets open as PITCH SHIFT with the same interval. This page describes the v104–v105 effect.

POLY SHIFTER moves the whole signal, chords included, by −12 to +12 semitones with fine tuning of ±50 cents. It is a virtual capo: the guitar's notes and their harmonics all move by the same interval, so a chord stays a chord.

Knobs: **SHIFT** (semitones), **FINE** (cents, ±50), **MIX** (dry to shifted), **WINDOW** (the length of the delay grain; see below).

## How POLY SHIFTER works

The same delay-line voice as WHAMMY's, at full band. The input is written into a ring buffer, and two read taps sweep through it at the pitch ratio (2^(semitones/12)). A crossfade between the taps hides the wrap-around, and a short search (SOLA) lines the taps up in phase before each crossfade. Nothing is framed, nothing is resampled and no note is tracked.

- **SHIFT** and **FINE** glide over about 10 ms when turned, so the pitch slides rather than jumps.
- **WINDOW** is the grain length the taps sweep across. It glides too, so turning it while playing does not click.
- **MIX** scales the shifted voice. At MIX 100 the output is the shifted signal alone; at MIX 0 it is the input, sample for sample.

### WINDOW

| WINDOW | Grain (samples) | Measured delay (ms) | Sound |
|---|---|---|---|
| 0 | 600 | about 10 | shorter delay, more warble on sustained notes |
| 50 | 1000 | about 16 | in between |
| 100 (default) | 1400 | about 19 | smoother, more delay |

The delays were measured by cross-correlating a noise input with the output at +1 semitone (44.1 kHz). The default is the sound first approved.

## What to expect from POLY SHIFTER

* **Latency** is the delay above: about 10 ms to 19 ms with WINDOW 0 to 100. The dry signal isn't delayed, so at MIX below 100 the shifted voice arrives later than the dry one.
* **Level.** The shifted voice is level-matched to the input across the range: within about ±1.5 dB from 60 Hz to 9 kHz at +1 semitone (measured on the host engine).
* **Chords.** A chord moves as a whole. On a low chord (E2 B2 E3 G#3, six harmonics each) at −5, +4 and +7, the energy sits on the shifted partials more than on the original ones (about 38 % against 16 %, 53 % against 24 %, 46 % against 29 %). The octaves (±12) cannot be separated from the chord's own partials by the measurement, so they are judged by ear. A single 220 Hz tone lands within 10 cents of the target at every semitone from −12 to +12.
* **Tuning the whole guitar down.** Use SHIFT −1 (E♭ standard), −2 (D standard) or −4 (C standard) at MIX 100. The presets are in `docs/presets/tunings.json`.
* **Load.** The estimate in `docs/pxcost.js` (37 %) was made for the earlier bank voice. The delay-line voice has not been re-measured on the pedal.

Older presets that use Drop Tune open with the pitch block bypassed.
