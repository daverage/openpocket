# Effect level review (v107, 2026-12-09)

Tool: `tools/research/level_review.c` (BS.1770 loudness on the five bundled loops at the pedal's level, x0.15). For each live type it measures:

- the type at the settings it starts with (`px_type_defaults`), against the guitar alone;
- each setting swept 0, 25, 50, 75 and 100 with the others at the defaults: the loudness at each step against the defaults, and "tone", the largest change in the spectrum's shape (7 octave bands, loudness taken out).

`tools/research/level_review.py` writes `engine/px_level_law.h` (the level controls' laws, which the leveller counts as the player's own gain) from the same rows.

```
for b in DYN PIT SYN SFX EQ MOD DRV FLT BST; do build/level_review $b; done > review.csv
python3 tools/research/level_review.py review.csv
```

## Types at their defaults

Within ±1 dB of the guitar alone: every DYN type except SLOW SWELL, all EQ, MOD and FLT types, the pitch types, DRIVE, and the BST types except RANGE MASTER.

| Type | Before | Fix |
|---|---|---|
| The bank synths (BANK ORGAN, STRINGS, CHOIR PAD, BRASS, PIPE ORGAN, SQ BRASS/BASS/FLUTE, STRINGS/CHOIR OCTAVE, ARCADE, HAMMOND) | +3.1 to +7.5 dB | trims in `engine/px_trim.h` (they were 0); the factory synth presets' LEVEL went back to about 50 (they had been cut by 5 to 7 dB to make up for it) |
| ACOUSTIC SIM | +2.1 dB | trim −5.70 → −7.77 dB |
| LO-FI RADIO | −1.8 dB | trim 0 → +1.79 dB |
| POLY OCTAVE 2 | −1.5 dB | left alone: the pitch QA harness calibrates it, and its fixtures read +0.5 dB |
| RANGE MASTER | +5.3 dB | left alone: a treble booster at its default VOLUME is meant to be louder (and brighter, which BS.1770 weights up) |
| SLOW SWELL | −6.1 dB | left alone: it takes the attacks away by design |

## Settings that barely change the sound

Rate, speed, release and modulation depth do not show in an averaged loudness or spectrum, so they are expected here. Ones worth listening to:

| Type | Setting | Loudness range | Tone change |
|---|---|---|---|
| SIGNATURE | RICHNESS | 0.5 dB | 0.3 dB |
| SIGNATURE | PUNCH | 1.9 dB | 0.2 dB |
| ENHANCE | BETTER | 0.1 dB | 0.1 dB |
| ACOUSTIC DRIVE | TONE | 0.1 dB | 0.4 dB |
| ACOUSTIC DRIVE | DRIVE | 2.0 dB | 0.4 dB |
| OPTO LA-2 | COMPRESS | 0.2 dB | 0 dB |
| STUDIO | SUSTAIN / ATTACK | 0.6 dB | 0 dB |
| MAXIMIZER | LO CONTOUR | 0.4 dB | 1.0 dB |
| POLY OCT FUZZ | DOWN / TONE | 0.4 / 1.0 dB | 1.4 / 1.0 dB |
| RANGE MASTER | PICKUP | 0.1 dB | 0.7 dB |
| HAMMOND | DRIVE | 1.7 dB | 0.1 dB |
| SQ FLUTE | ENVELOPE | 0 dB | 0.3 dB |

SIGNATURE's BODY (±4 dB at 350 Hz) and FOCUS (one-sided) are audible but narrow. None of these ranges were changed: that changes the sound, so it needs listening first.

## Level controls

Linear in dB: SIGNATURE, ACOUSTIC PRE, ACOUSTIC DRIVE and ACOUSTIC SIM LEVEL (±12 dB), FIXED WAH LEVEL and ENHANCE LOUDER (0 to +12), EP BOOST GAIN (0 to +10), SQUASH LEVEL (±9).
Amplitude laws (silent at 0, +6 dB at 100): the synths' LEVEL, POLY OCT FUZZ LEVEL, FUZZ FACE VOLUME (+12 at 100), RANGE MASTER VOLUME (+6.8) and GAIN (+3.1).
STUDIO and OPTO LA-2 LEVEL: −4 to +6 dB.
