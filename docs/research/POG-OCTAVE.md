# POG OCTAVE HQ: a POG-inspired character for the HQ polyphonic octave

Status (2026-11-29): implemented as the PITCH type **POG OCTAVE HQ** (engine v98, build 997), measured on the host and
benchmarked on a BlackBox. **No listening verdict yet**: every conclusion below is measured, not heard. Listening files are
listed at the end.

The aim: the musical personality of the Electro-Harmonix POG / Micro POG, kept apart from their weaknesses (latency, smearing),
on top of the existing POLY OCTAVE HQ engine. POLY OCTAVE HQ itself is unchanged, bit for bit.

## 1. Sources

| source | what we took from it |
|---|---|
| E. Thuillier, *Real-Time Polyphonic Octave Doubling for the Guitar*, MSc thesis, Aalto University, 2016 ([pdf](https://aaltodoc.aalto.fi/bitstreams/ff9e52cf-fd79-45eb-b695-93038244ec0e/download)) | the measurements of the POG and Micro POG (sections 7.1 to 7.2); the ERB-PS2 method that our bank already follows |
| thesis companion page ([recordings](https://research.spa.aalto.fi/publications/theses/thuillier_mst/)) | four test pieces, each dry and through the Micro POG, the original POG and ERB-PS2 (octave-up, 100 % wet, 44.1 kHz) |
| S. Schulteis, [terrarium-poly-octave](https://github.com/schult/terrarium-poly-octave) (MIT) | an ERB-PS2 implementation: the same complex band-pass (Noga) and phase scaling as ours, 80 bands at 48 kHz, a +5 dB low shelf at 160 Hz on the output |

What the thesis reports about the POGs (its figures 22 to 27):

- **Out-of-band distortion:** on a sine sweep both POGs add harmonics of the *input* frequency, from the 3rd harmonic up (and a
  faint 1st), each ray at most ~25 dB under the shifted sine. ERB-PS2 shows the same pattern at ~40 dB. The Slammi has none.
- **Transients:** both POGs have a downward chirp (a multi-resolution bank: more ringing and group delay at low frequencies). The
  original POG adds a first, focused broadband impulse at ~14 ms before the chirp: possibly an onset detector with its own
  transient path. The Micro POG has the chirp only, 20 ms high-frequency latency.
- **Roughness:** the POGs keep a relatively high roughness throughout a two-tone test, which the author puts down to their
  out-of-band distortion.
- The original POG was measured with a tone slider not bypassed: its darkness in the recordings is partly that filter.

These were treated as hypotheses. Everything below was decided on measurements of the recordings and of our renders.

## 2. The existing engine (POLY OCTAVE HQ), reviewed

`engine/px_erb.h`: the input is decimated to 11.025 kHz (two half-band stages), runs through 26 complex band-pass filters
(Noga's transform of the cookbook low-pass, centres from 60 Hz, 2 % apart, 0.7 of the spacing wide, the top one near 2 kHz),
and per band: +1 = Re(z²)/|z| (v98: the level from a smoothed band level, `PX_UP_STAB`), −1 = |z| cos(arg z / 2) with the
half-plane crossings counted, −2 the same twice. The bands' outputs are summed and interpolated back to 44.1 kHz. The organ
(BANK ORGAN) already computes Re(z³)/|z|² (2 2/3') and Re(z⁴)/|z|³ (2') per band. Measured latency about 3 ms (−1) and 5.7 ms
(+1, to −40 dB of the peak). PITCH block load 29 % on the BlackBox.

## 3. Measured differences: POGs against POLY OCTAVE HQ

Method (`tools/research/pog/ana.py`): each recording aligned to its dry input, levels matched; per STFT frame the dry input's
partials P are found; the input-related ratio **IR** is the output's energy at P and not at 2P, over its energy at 2P;
**junk** is the energy at neither, of the total; **roughness** is the envelope modulation 20..150 Hz in seven 1/3-octave bands
(a proxy, not the thesis' model); octave bands 63 Hz..8 kHz as a share of the total; **atkHF** the share over 4 kHz in the
first 10 ms after each onset. Our render: POLY OCTAVE HQ, +1 at 100, nothing else.

Averages of the four pieces (transients, Where Is My Mind, Suffer Little Children, Thank You):

| | IR dB | junk dB | rough | 63 Hz | 4 kHz | 8 kHz | atkHF dB |
|---|---|---|---|---|---|---|---|
| Micro POG | −14.7 | −9.8 | −6.5 | −53 | −10.8 | −19.4 | −13.8 |
| original POG | −13.9 | −11.9 | −6.7 | −51 | −22.2 | −40.6 | −26.7 |
| ERB-PS2 | −13.4 | −9.0 | −7.2 | −55 | −9.8 | −18.6 | −13.2 |
| POLY OCTAVE HQ | −7.2 | −6.4 | −6.1 | −15 | −12.3 | −52.8 | −26.6 |
| **POG OCTAVE HQ (100)** | −10.4 | −6.9 | −6.1 | −36 | −10.4 | −31.9 | −20.4 |

The measurable differences, in order of size:

1. **Below 90 Hz** our +1 carries 35 dB more than any other processor (scratches and handling noise in the lowest band, doubled;
   the octave of a guitar's lowest note is 165 Hz). This is also most of our higher IR on real guitar.
2. **Above 4 kHz** we are 30 dB under the Micro POG at 8 kHz: our bank stops near 2 kHz; the POGs process the whole band.
3. **Input harmonics** (sine probe, `sine.py`): for a 220 Hz sine our +1 is 440 Hz with its own harmonics (880 −28.7 dB, 1320
   −39 dB) and nothing at 660 or 1100 Hz (under −120 dB). The POGs put the input's 3rd, 4th, 5th... there at ~−25 dB.
4. **Attack**: the Micro POG's onsets are 13 dB brighter than ours.
5. **Roughness**: ours is the same or slightly higher already. Nothing to add.

## 4. The experiments, one at a time

Each was rendered alone (CHARACTER 100, the other parts off) and measured as above. Kept parts are in bold.

| | experiment | result | decision |
|---|---|---|---|
| **A** | **per-band enrichment**: add Re(z³)/|z|² (3f), Re(z⁴)/|z|³ (4f) and the band itself (1f) to the +1, each band on its own (the organ's code, no new bank) | sines 110..880 Hz: 3f −20..−28 dB, 4f −21..−30 dB, 1f −32..−43 dB of the octave (target ~−25, faint); two-tone intermodulation unchanged (fifth −17.0 → −17.0 dB, major third −1.0 → −1.1); input series +15..+43 dB (semitone −48 → −33, minor third −78 → −35) | kept, h1 0.008, h3 0.055, h4 0.08 |
| A' | the same at h1 0.02, h3 0.11, h4 0.14 | 3f −14..−22 dB: louder than the POGs | rejected |
| A'' | 5th and higher multiples | not available without a new per-band term (z⁵), and 3f + 4f already reach the measured level | not done |
| B | filter bank width 0.5 and 1.0 (ours 0.7) | roughness ±1 dB, IR ±0.6 dB, no move towards the POGs; and a second bank (the octave bank is shared) | rejected |
| B' | (v98, before this work) weighting the +1 to the dominant bands | more off-harmonic energy on chords | rejected |
| **C** | **onset path**: at a pick (fast follower over 2.5 × slow), the input over 2.5 kHz joins the +1 for ~9 ms, no delay | 8 kHz −52.8 → −43.4 dB; atkHF −26.6 → −24.8 dB; onset of the +1 at 0.02 ms (was 5.7: the bank's own delay is not changed) | kept, level 0.35 |
| **D** | **+1 voicing**: low cut 150 Hz, 4th order; presence +3 dB at 2.6 kHz | 63 Hz −15 → −36 dB (POGs −51); IR −7.2 → −10.4 dB (towards the POGs); centroid 880 → 1282 Hz (Micro POG 1270, POG 747) | kept |
| D' | the same low cut 2nd order at 110 Hz | 63 Hz only −15 → −22 dB | replaced by D |
| **E** | **top-band octave**: the input over 2.5 kHz (band-limited at 5.5 kHz), full-wave rectified, high-passed twice and limited at 12 kHz: an octave for what lies above the bank | 8 kHz −52.8 → −28 dB at level 1.2 before the band limits (−32 in the final mode at 1.0; Micro POG −19, POG −41); junk, IR and roughness unchanged; aliases on a sine above 3 kHz −40..−48 dB re the input | kept, level 1.0 |
| **F** | **−1 voicing**: low cut 40 Hz, +2.5 dB at 220 Hz; per band the sub shaped u(1+a) − a u³ (u = cos(arg z / 2): the band's own 3rd harmonic of f/2, a synth sub's edge, without the chord intermodulation of a broadband clipper) | 500 Hz..2 kHz share −44 → −25 dB at a = 0.5 (−22 at 0.6, −19 at 1.0); under 60 Hz −3 dB; crest factor unchanged | kept, a 0.5, −1.2 dB trim |
| G | broadband saturation after the shift | not tried: the brief and the theory both say it gives the wrong structure and chord intermodulation | — |

There are no octave-down references (the thesis and its recordings are octave-up only), so F is voiced to the brief (thick,
focused, punchy, audible through an amplifier), measured, and waits for listening.

## 4b. Round 2 (owner's listening, 2026-11-29): "far too similar to POLY", "+1 warbles"

The first version was heard as too close to POLY OCTAVE HQ, with the old +1 warble. Changes:

- **OCT +2** (two octaves up, as the original POG): Re z⁴ / |z|³ per band under 1250 Hz, gain 4.5 so that 100 is about as loud
  as OCT +1 at 100. The controls are now DRY, OCT −1, OCT +1, OCT +2, CHARACTER.
- **CHARACTER rescaled**: 50 is the tuning above (the POGs as measured); 100 is 2.5 times its levels (voicing dB 1.75 times).
  The +1's third-octave spectrum then moves 7 dB on average from POLY OCTAVE HQ (5.6 at 50); its 3rd and 4th multiples reach
  −12..−22 dB of the octave.
- **The warble is pitch, not level.** The level flutter of POG's +1 was already the steadied POLY's or lower, and smoothing the
  enrichment terms as well (now done) changed it little. The cause is the bank: 26 bands at least 60 Hz apart, so on a chord
  several partials share a band and the doubled phase wobbles at their beat. Two-tone off-octave energy, +1:

  | layout | bands | min 3rd | maj 3rd | 4th | 5th | E2 + A2 | half level, E2 / A2 / G3 | CPU (host) |
  |---|---|---|---|---|---|---|---|---|
  | 60 Hz + 2 % (POLY) | 26 | −2.7 | −1.4 | −7.0 | −15.6 | −6.8 | 13 / 14 / 13 ms | 1.0 |
  | 35 Hz + 2.5 % | 37 | | −10.2 | | | | 20 / 19 / 19 ms | 1.3 |
  | **20 Hz + 3 %** | **46** | −17.8 | −17.7 | −15.1 | −18.7 | −19.4 | 32 / 30 / 28 ms | 1.6 |
  | 9 Hz + 4 % (width 0.8) | 54 | −14.1 | −14.6 | −18.2 | −21.2 | −18.2 | 59 / 50 / 39 ms | 1.8 |

  The owner chose 46 bands for POG (POLY keeps its 26, bit for bit). The finer low bands ring longer: a note's octave reaches
  half its level later (about 30 ms on a low E, against 13); the onset path still gives the pick at once. In the final mode, the
  +1's off-octave energy: minor third −14.6, major third −15.4, fifth −17.0, E2 + A2 −16.7 dB (−2.8, −1.1, −13.7, −6.8 before).
- **The "clipping" on the +1** (owner, POLY and POG) is not reproduced on the host: with the guitar peaking at −6 dBFS the +1 at
  100 peaks 0.2..5 dB lower, never at the output's soft knee, and a crackle measure (kurtosis, spikes of the upper band) does not
  separate the plain and the steadied +1. Suspect: the steadied +1 (`PX_UP_STAB`) holding a dying band's level. **A/B build
  (997, 2026-11-29): POLY OCTAVE HQ and POLY SHIFTER have the plain +1 (`PX_UP_STAB_POLY 0`); POG OCTAVE HQ at CHARACTER 0
  and OCT +2 0 is POLY OCTAVE HQ with the steadied +1.** Sweeping CHARACTER through 0 changes bank (26 to 46): a step there.

On the pedal (`core2_probe`, no input): POLY OCTAVE HQ 26 % (peak 32), POG at CHARACTER 0 29 % (32), POG at CHARACTER 100 with
or without OCT +2 **64 % (peak 68)**, no late blocks, the second core on. RAM code 76.6 KB (9.4 KB free), data 56.9 KB.

Round 3 (v98): the +2, the 2 2/3' and the 8' now come from cos a and cos 2a already computed for the +1 (cos 4a = 2 cos²2a − 1, cos 3a = cos a (2 cos 2a − 1)), and the smoothed level is capped at 1.5× the band's real level (a dying band no longer plays at its old level: a crackle candidate). Pitch block on the BlackBox: **53 %** with +1, +2 and CHARACTER at 100, **32 %** with OCT +1 only. A NUX loop test (clean loops out, pedal back in, block alone) found no more clicks than the dry pedal at any setting.

## 5. The mode

`PX_PIT_POG_HQ` (type 8, after the retired Drop Tune ID), controls DRY, OCT −1, OCT +1, CHARACTER. It is POLY OCTAVE HQ with
RANGE at 100 and no OCT −2, then, with CHARACTER c = 0..1 (`engine/px_dsp.c` `pog_setup`):

- enrichment h1, h3, h4 × c; the onset path and the top-band octave × c;
- the voicing filters' dB × c and their low cuts from 20 Hz towards their corner × c;
- the −1 shaping × c; the levels by dB × c.

**At CHARACTER 0 the output is POLY OCTAVE HQ's, bit for bit** (checked at four settings). The bank is not duplicated: the +1 and
−1 come out of the same loop apart (`SPLIT`), each through its own filters at the bank's rate (5 biquads at 11.025 kHz). All
tuning is one table, `px_pog_tune` (`engine/px_dsp.h`), a variable so the host benches can change any part; the pedal never
changes it. No pitch detection was added; no chorus, detune or reverb.

Final values: h1 0.008, h3 0.055, h4 0.08; onset 0.35 over 2.5 kHz; +1 low cut 150 Hz (4th order), presence +3 dB at 2.6 kHz;
−1 low cut 40 Hz, +2.5 dB at 220 Hz (Q 0.9), shaping 0.5, −1.2 dB; top band 1.0; wet −0.5 dB.

## 6. Validation (host, measured)

| measure | POLY OCTAVE HQ | POG OCTAVE HQ (100) |
|---|---|---|
| pitch, sines 82..988 Hz | exact | exact (within 0.08 cent), the same |
| two-tone intermodulation (semitone .. octave) | −2.4, −2.9, −1.0, −17.0, −59.1 dB | −2.4, −2.9, −1.1, −17.0, −58.5 dB |
| onset, −1 (82 / 196 / 659 Hz) | 3.0 / 3.0 / 2.9 ms | 3.0 / 3.0 / 3.7 ms |
| onset, +1 | 5.7..6.0 ms | 0.02 ms (the onset path) |
| a note decaying 60 dB, then silence | −150 dB after it | −231 dB after it |
| level, CHARACTER 100 vs 0 (three pieces, each voice and all) | | −0.4..+1.0 dB |
| level on the five bundled loops, clean and driven | | within ±1 dB, except the riff's −1 (+1.6..+1.7 dB) |
| peak, every voice up | 0.74..0.82 | 0.61..0.91 before the −0.5 dB trim |

Against the references, the final mode (the four pieces, the table in section 3): 63 Hz −14.8 → −36.1 dB (POGs −51..−53),
8 kHz −52.8 → −31.9 dB (between the Micro POG's −19.4 and the POG's −40.6), centroid 880 → 1296 Hz (Micro POG 1270, POG 747),
IR −7.2 → −10.4 dB (POGs −13.9..−14.7), attack HF −26.6 → −20.4 dB (Micro POG −13.8, POG −26.7); junk and roughness unchanged.

## 7. On the pedal (BlackBox, build 997, `tools/core2_probe.mjs`)

| | PITCH block | peak | late blocks |
|---|---|---|---|
| POLY OCTAVE HQ (0/100/100/100/0) | 29 % | 32 % | 0 |
| POG OCTAVE HQ, CHARACTER 0 | 29 % | 32 % | 0 |
| POG OCTAVE HQ, CHARACTER 50 / 100 / with DRY 50 | 37 % | 40 % | 0 |

The second core stayed on; no bypass. RAM code 76.4 KB of 86 KB (9.6 KB free; 2.2 KB more than the build before the mode), data RAM
54.9 KB of 98 KB.

## 8. Limits and open points

- **Not listened to.** The voicing of the −1 in particular has no reference.
- The 5th and higher multiples of the input are not generated.
- The +1's level smoothing (`PX_UP_STAB`) is shared with POLY OCTAVE HQ; POG has no separate setting for it.
- The `PX_RUNS = 0` build (the Bluetooth test image) has no onset path or top-band octave (its per-sample pitch code).
- Roughness is a proxy, not the psychoacoustic model of the thesis.
- 8 points of PITCH load: the enrichment terms, the five filters and the 44.1 kHz top-band path.

## 9. Listening files

`build/pog-listen/` (not committed; `tools/research/pog` makes them). Every file is matched at −20 dBFS RMS.

- `whereIsMyMind/`, `sufferLittleChildren/`, `transients/`: `0_dry`, `1_clean_HQ`, `2_harmonic_enrichment`,
  `3_filter_bank_char_REJECTED` (width 1.0), `4_transient_shaping`, `5_spectral_voicing`, `5b_top_band_octave`,
  `6_combined_POG`, `6b_combined_POG_CHAR50`, `7_ref_MicroPOG`, `7_ref_POG`, `7_ref_ERB-PS2`: +1 only, 100 % wet.
- `loop_chords`, `loop_arpeggio`, `loop_chug`, `loop_lead`, `loop_riff`: clean HQ and combined POG, each `up1_wet`,
  `down1_wet` and `mix_dry50_both100`, clean and driven. `levels.txt` lists their peak and RMS.

## 4c. Round 3 refinement (v98, after release)

Benches: `pog3.py` (two-tone intermodulation per voice, build-up, decay junk, chord level), `bal.py` (a quiet chord note's octaves), `notes.py` (level per note E2..A5), `lvl.py` (every voice and combination, CHARACTER 0/50/100), plus `bat.py`; host renders at 44.1 kHz through the PITCH block alone; hardware load with `tools/core2_probe.mjs`, the block alone. All other types (POLY OCTAVE HQ, LOWEST OCTAVE HQ, POLY SHIFTER, POLY OCT FUZZ, BANK ORGAN, every other run in `tests/equiv.sh`) are bit-identical to the v98 release.

**Kept**

| change | why | measured (CHARACTER 50 unless noted) |
|---|---|---|
| 46 bands at every setting (no switch to the 26 at CHARACTER 0 and OCT +2 0) | CHARACTER colours, it no longer changes tracking | +1 at CHARACTER 0: m3 / M3 intermodulation -2.8 / -1.2 dB -> -17.2 / -17.8 dB; no jump turning CHARACTER through 0 |
| the level follower always runs in POG | OCT +2 alone was not steadied; a voice turned on found a stale level | (with it +2 alone is steadied; the remaining +2 error is phase, below) |
| neighbour peak rule: a band under 0.3x its louder neighbour's smoothed level fades its +1 and +2 to nothing at 0.1x | such a band holds mostly the neighbour's partial; its phase is a mix, and doubling / quadrupling it is the intermodulation | +1 M3 -17.8 -> -20.4, fifth -19.6 -> -23.5, E2+B2 -16.0 -> -18.6 dB; +2 m3 -8.7 -> -9.1, M3 -15.1 -> -16.9 dB. A chord note 12 dB under its neighbour keeps its octaves (within 0.5 dB of before) |
| per-band lift of the top bands (+1 up to +4 dB from 600 Hz to 2.1 kHz, +2 up to +8 dB from 400 Hz to 1250 Hz) | the bank stops at 2.1 kHz and the +2 at 1250 Hz: high notes lost level | spread over E2..A5: +1 3.7 -> 2.1 dB, +2 8.5 -> 4.0 dB; decay junk -38 -> -36 dB |
| fixed mix trim from the knobs, (sum of squares)^-0.4 above 1 | DRY 50 with all octaves at 100 peaked 1.18 on a chord (output clipping: a likely source of the crackle) | peaks <= 0.93 at every CHARACTER; combined level -1..+0.7 dB re the input. No level follower: dynamics kept |
| level flat across CHARACTER (+1.5 dB base on the upper voices, -0.35 dB per step; -1 per step -2 -> -1 dB; OCT +2 gain 4.5 -> 3.8) | +1 rose 1.8 dB from CHARACTER 0 to 100, -1 fell 2.7 dB, +2 was 1.5 dB over +1 | each voice within ~1.5 dB from CHARACTER 0 to 100 |
| peak rule computed six bands per sample in turn into a table, none under 1e-6 | computing it every band every sample cost ~6 points on the pedal | the same figures as computing it each sample |

**Tried and dropped**

- Stronger peak rule (squared ratio; ramp 0.2..0.5): +1 M3 -25 dB, but a quiet chord note lost 9 to 20 dB of its octave.
- Band width 0.6 / 0.85 / 1.0 (0.7 kept): build-up within 3 ms of 0.7 at every width (the low bands' own settling, ~21 ms at E2, sets it); wider worsened intermodulation, narrower gained little.
- Faster level attack (0.05, 0.1 against 0.02): 1 ms quicker, 0.5..1 dB more intermodulation.
- A stricter crackle cap (1.0x): no measurable change.
- One Newton step in POG's inverse roots: the same sound within 0.1 dB, no measurable load saving on the pedal (reverted).
- Onset path: kept as it is. Its burst sits 10..18 dB under the note's sustained level (no double attack); a 9 kHz sine's junk is -30 dB.

**Load** (BlackBox, the block alone, no late blocks): OCT +1 only 53 % (CHARACTER 0 now runs the 46 bands: it was 32 % on the 26), +1 and +2 at CHARACTER 50..100 57 %, everything up with DRY 50 and OCT -1 66 % (peak 70). POLY OCTAVE HQ 28 %. The load follows the band count (~1 % per band); arithmetic trims inside the band loop do not show. With an amp and cab alongside, the full POG setting leaves little headroom.

**Not done**: the shared-engine changes for POLY OCTAVE HQ. The peak rule needs the steadied level, which POLY does not run (PX_UP_STAB_POLY 0), and the owner asked for POLY OCTAVE HQ to stay as it is; it is the first candidate if that changes. The -1 voicing still has no POG reference.

#### 4d. Round 3 on POLY OCTAVE HQ (tried, not kept)

POLY OCTAVE HQ (26 bands), OCT +1 100, RANGE FULL, against v98:

| | m3 / M3 / 5th IMD dB | quiet chord note's +1 (E2+G#2 / A2+C#3 / A3+B3, −12 dB) | build-up E2 ms |
|---|---|---|---|
| v98 | −2.7 / −1.4 / −15.9 | 50.8 / 44.9 / 49.8 | 8.5 |
| steadied (capped) | −2.8 / −1.2 / −17.1 | 42.5 / 36.7 / 41.1 | 9.6 |
| steadied + peak rule | −2.3 / −1.3 / −17.7 | 42.6 / 34.2 / 41.5 | 9.6 |

POLY's bands are wide enough that a third falls in one band, so neither change touches the thirds. Both cost the quieter chord note 8–11 dB of +1, add junk at its 3rd harmonic and arrive 1 ms later. POLY OCTAVE HQ stays as v98.

#### 4e. Round 4: 46 -> 36 bands for DSP load

The owner needs POG under 60 % with every voice up, so NOISE SUPPRESSOR, SIGNATURE and VALVE fit beside it. Load follows the band count, about 1 % per band. The bands now sit 20 Hz + 5 % apart instead of 20 Hz + 3 %. The bottom bands barely move (60, 83, 107, 133 Hz), and the upper bands are wider.

Intermodulation, averaged over eight roots from E2 up in minor-third steps, CHARACTER 50, in dB:

| bands | m3 +1/+2 | M3 +1/+2 | 4th +1/+2 | 5th +1/+2 |
|---|---|---|---|---|
| 46 | −9.8/−6.4 | −15.7/−10.3 | −21.3/−15.8 | −21.9/−20.8 |
| 38 | −8.6/−5.1 | −12.4/−8.7 | −19.1/−13.0 | −20.0/−16.1 |
| 36 (kept) | −9.1/−5.0 | −11.6/−8.2 | −18.0/−12.7 | −19.5/−16.1 |
| 32 | −11.0/−5.9 | −10.8/−6.2 | −16.5/−12.9 | −19.4/−16.0 |

For comparison, POLY OCTAVE HQ's +1 measures −2.7 on a minor third and −1.4 on a major third (the single A-root pairs in 4d). Peaks with every voice up stay at or below 0.90. Pedal load is not measured yet; the estimate is about 10 points under round 3.
