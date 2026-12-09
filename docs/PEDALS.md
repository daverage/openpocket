# Analogue pedal emulations (BST: PRE / BOOST, and ENHANCE in SFX)

The boost-style pedals live in their own block, **BST (PRE / BOOST)**, so they can run together with an SFX type (a boost into a wah) and be placed anywhere in the chain (by default right after the gate). RANGEMASTER, EP BOOST and MAXIMIZER were SFX types 10..12 in test builds 929..931; those ids are tombstones now and a stored preset that holds one is moved to BST when it is read (store format 7, the editor, a preset file). ENHANCE (Better Box) moved there too (SFX type 9). The rest of this page says "SFX" where the pedal is a BST type now. The whole effect set is reviewed in [EFFECTS-REVIEW.md](https://github.com/daverage/openpocket/blob/archive/pre-gold/docs/EFFECTS-REVIEW.md).

Four types model analogue pedals as **circuits and structures**, not as fitted waveforms. They sit after ENHANCE in the SFX list (ids unchanged, each excludes the other SFX types):

| Type | Controls | What it is | Confidence |
|---|---|---|---|
| **ENHANCE** (Better Box) | BETTER, LOUDER | a compander gain cell: the gain follows a fast rectified copy of the signal (no threshold, works at every level); harmonics without clipping | the mechanism is a hypothesis from the maker's words; every constant is a guess. No real unit was measured |
| **RANGE MASTER** | VOLUME, PICKUP, BODY, GAIN | germanium Ebers–Moll treble booster fitted to a measured pedal, with independently controlled drive and output level | nominal EQ within 0.5 dB RMS at 44.1 and 48 kHz; heavily driven treble can alias |
| **EP BOOST** | GAIN, VOICE | an EP-3-style JFET stage (2N5484 numbers measured by Aion FX, 18 V, drain 22k, source 3.3k bypassed by 22 nF..470 nF) | based on the EP-3 circuit family. New selections start at GAIN 0 and EARLY. EARLY gives the smallest change in level on the bundled guitar loops. LATE and FAT can change loudness audibly at the same GAIN. The [Xotic V2 trace](https://aionfx.com/news/tracing-journal-xotic-ep-booster-v2/) documents a different circuit |
| **FIXED WAH** | POSITION, PEAK, LEVEL | the Vox V847 wah with the pedal parked: one peaking filter swept 450 Hz (POSITION 0, heel) to 1.6 kHz (100, toe), about 750 Hz at mid travel, up to 18 dB, with the low end cut below it. PEAK is the height (8..18 dB) and sharpness of the peak (the V847's R7); the sharpness follows the position as in a real wah (Q about 1/frequency: -3 dB Q 2.4..3.3 at the toe, 8.5..11.7 at the heel), LEVEL 0..+12 dB over the guitar's own loudness. POSITION shows the peak's frequency in Hz | the frequency range, the mid point and the 18 dB figure are from the ElectroSmash analysis of the V847; the Q law comes from measurements of Vox-style wahs on the music-electronics-forum thread "a Vox wah project: some circuit analysis and measuring results" (-3 dB Q about 2.3..3.3 at the treble end, 8..11 at the bass end, Q = Rp*sqrt(C/L)), and ElectroSmash gives no Q; the position law and the peak height range (8..18 dB) are fits to the ElectroSmash figures. **None of it measured on a unit**: check it against a recorded sweep |
| **MAXIMIZER** (BBE) | LO CONTOUR, PROCESS | the BBE process as a structure: three bands, the low and mid bands delayed against the high band, band gains | structure from the published description; crossovers, delays and gains fitted to the real BBE 882i's measured response (0.76 dB RMS); the split of the two knobs is an assumption (only LO = PROCESS was measured) |

## Range Master

**RANGE MASTER** replaces the original RANGEMASTER in PRE / BOOST. PICKUP changes the virtual source impedance, so a humbucker rolls off more top end than a single coil. BODY opens the input coupling and bass response from TREBLE to FULL. GAIN changes drive and cleanup. VOLUME sets output level and also changes treble loading.

- GAIN 50 is the measured nominal setting. GAIN 75 and 100 add 4.36 and 5.88 dB of clean drive. VOLUME 50 is the output reference. VOLUME 25, 75 and 100 differ by −10.45, +4.89 and +6.95 dB at 1 kHz. VOLUME 0 mutes.
- The output calibration adds 6 dB to the first listening build. At the nominal controls, the five bundled dry guitar loops had a median +5.4 dB RMS change versus bypass. The factory TREBLE BOOST preset is intentionally about 4 dB louder than dry on those loops. Isolated full-scale host stress peaked at −4.9 dBFS before the output stage.
- The circuit preserves the pickup, coupling capacitor, emitter state and Ebers–Moll transistor. The solver in `engine/px_range_master.h` reduces the junction equations to a safeguarded scalar solve with an eight-update limit. The tested host stress cases never reached that limit. The circuit runs at the audio rate. Hot treble still produces more aliasing than the earlier voicing.
- Older presets and scenes preserve VOLUME, PICKUP and BODY and start at GAIN 50. Presets from the RM CAL TEST listening builds retain their stored gain.

The original circuit and its full nodal comparison remain in `engine/px_pedals.h` and `tools/research/pedals/rm_circuit.py` for reference. Earlier NAM captures of the Rangemaster, BBE and EP Booster were used offline to compare the circuit responses.

## Sixpence (BOOST / PREAMP)

A buffered treble boost with separate **Gain** and **Volume** controls, both defaulting to 50. Gain sets how hard
the boost drives its clipping stage. Volume sets output level. Either knob at zero mutes the block after it settles.
The v108 calibration increases the clipping headroom to recover dynamics at louder input levels.
[Hardware comparison summary](CHANGELOG.md)

## Levels (owner feedback: no volume control means at least unity)
Measured with `node tests/pedal_levels.mjs OUT && python3 tests/pedal_levels_measure.py OUT` (BS.1770 loudness of five guitar loops through the engine, against the same loop with the block off):
| | before | now |
|---|---|---|
| EP BOOST GAIN 0 / 50 / 85 / 100 | -34 / -19 / -5 / +1.5 dB (EARLY) | **0 / +5 / +8.5 / +10 dB in every voicing**: a boost never cuts, per-voicing normalised |
| MAXIMIZER (no output control) | -1 to -4 dB, -8.7 dB on a low-mid loop | +0.6 to +1.4 dB on average at every setting (worst loop -4.7 dB at high PROCESS) |
| ENHANCE BETTER 100 | -0.3 dB | -0.3 dB |
The MAXIMIZER's makeup is `pxp_bbe_makeup_db` (a 3 x 3 grid over the knobs with a 1.2 dB margin); the tests use a K-weighted loudness measure so they follow the loops, not plain RMS (the BBE scoops the mids the weighting favours).

## POLY OCTAVE HQ (retired in v105, replaced by POLY OCTAVE 2): the -1 and RANGE

*v105: the type id 4 now runs POLY OCTAVE 2 (below); this section describes the earlier voicing.*

RANGE thins the octave-down out (the bank follows fewer notes): on a single low E the -1 was 7 dB quieter at RANGE 1 than at 100 (a chord 13 dB), and LOWEST OCTAVE HQ is about 9 dB louder than this type anyway. Engaged (RANGE 1..99) the -1 now gets the make-up `(100 / RANGE)^0.196` (`PX_POLY_RANGE_MAKEUP`) and a further +9 dB (`PX_POLY_RANGE_LIFT`, LOWEST's volume; full by RANGE 90, fading out to nothing at 100 so there is no jump): about -27 to -28 dB across RANGE 1..90 on a single low E against -36.4 dB at 100 and LOWEST's -24 to -27 dB (`tests/engine/poly_range_test.c`). A chord at RANGE 1 is -36 dB against -45 before. RANGE 0 and 100 are unchanged.

## POG OCTAVE HQ (PIT, v98): a POG-inspired polyphonic octave

POLY OCTAVE HQ's phase-scaled octaves on a finer bank, voiced after the Electro-Harmonix POG (the Aalto thesis's measurements; the full research, every figure and the failed experiments are in [research/POG-OCTAVE.md](https://github.com/daverage/openpocket/blob/archive/pre-gold/docs/research/POG-OCTAVE.md)). Controls: DRY, OCT -1, OCT +1, OCT +2, CHARACTER.

- **46 bands** (20 Hz up, 3 % apart) instead of POLY's 26, so two notes of a chord rarely share a band: chord intermodulation on the +1 falls from about -1 to -3 dB to about -15 to -17 dB (the warble). Notes reach half level in about 30 ms instead of 13; the pick comes through at once.
- **The +1 and +2 at the band's smoothed level** (4.5 ms up, 50 ms down), capped at 1.5x the band's real level so a dying band cannot crackle. The -1 is the HQ -1 with a mild shaping.
- **OCT +2** is the POG's organ voice; at 100 it is about as loud as OCT +1. The POG sound is mostly +1 and +2 together with the dry low.
- **CHARACTER** (0..100): 50 is the POG's measured colour, 100 is 2.5x that. It adds harmonic voices on the +1 (the fundamental, the twelfth, the 4th multiple), a short top-end burst at the pick, a top-band octave, low cut and presence on the +1, low cut, a 220 Hz bump and a squarer edge on the -1. No drive stage, no chorus, no added latency.
- **Load** (BlackBox, the pitch block alone): 53 % with OCT +1 only, 57 % with +1 and +2, 66 % with every voice up (POLY OCTAVE HQ 28 %). No late blocks. Heavy blocks alongside it can push the pedal into its overload safeguard.
- **Gain staging**: a fixed trim from the knobs keeps several voices together from clipping, and each voice holds its level across CHARACTER.
- **Chords**: a band much quieter than its neighbour (mostly that neighbour's leakage) fades its +1 and +2, cutting intermodulation further; quiet chord notes keep their octaves.

## POLY OCTAVE 2 (PIT, v104; since v105 it is the type that was POLY OCTAVE HQ): POG's voicing with a RANGE that keeps notes whole

POG OCTAVE HQ's bank (36 bands from 60 Hz, 20 Hz + 5 % apart) with its +1 and -1 voicing at CHARACTER 0, no OCT +2, and the controls **DRY, OCT -1, OCT +1, RANGE, OCT -2**.

- **RANGE** is the highest note that gets an octave-down: 1 is B1, 50 is C4, 100 is about C#6; 0 is no cut. The bands above the cutoff are cut by a taper; while the lowest sounding band is below the cutoff they are restored (a 20 ms crossfade), so a note below the cutoff keeps its harmonics: on single notes E2, A2 and E3 at RANGE 20..100 the octave-down is within 0.1 dB of RANGE 0. A note above the cutoff alone stays cut (A4 -58 dB at RANGE 30), but in a chord with a lower kept note its octave returns with it: the chord matches RANGE 0.
- **Why a gate and not an EQ.** The taper alone took 30 to 50 dB out of the 250 Hz to 2 kHz bands of a kept note, and a chord lost only 1 to 3 dB of the same bands, so no single EQ curve fits both.
- **Load** (BlackBox, every knob at 50 %): 63 %, 1 point over POG OCTAVE HQ (62 %), 22 over POLY OCTAVE HQ (41 %); with the gate a RANGE below 100 costs what RANGE 0 costs, because the restored bands run. Measured on the host (all voices, RANGE 50): 36 bands 0.42 s, 32 bands 0.38 s, 30 bands 0.36 s; a coarser layout also moves individual notes' -1 level by up to 3 dB, so it was not taken.

## FUZZ FACE (BST, v75): the circuit solved, not a clipper

The first Dallas Arbiter Fuzz Face, two transistors with the Q2 emitter feeding back to Q1's base through 100k. Topology and values follow the ElectroSmash analysis (their text; their schematic image is not used). `pxp_ff_*` in `engine/px_pedals.h` solves the four node voltages (Q1 base, Q1 collector = Q2 base, Q2 emitter, Q2 collector) per sample with Newton's method: Ebers-Moll transistors, the 2.2 uF input and 20 uF wiper capacitors as trapezoid companions, and the pickup as a source with series resistance and inductance (as in RANGEMASTER), so the pedal loads the guitar and **cleans up when the guitar's volume comes down**, which a clipper cannot do. Two times oversampling (half-band in and out); a 3x3 solve while Q2's collector is above its base (almost always), the full 4x4 only when it saturates; 1.1 to 1.5 iterations per circuit step.

Controls: FUZZ (the 1k emitter pot: more fuzz, less AC degeneration), VOLUME, PICKUP (source impedance: single coil, P90, humbucker), BIAS (the Q2 collector load, the pedal's bias trim: low starves it, the gated spitting sound; high is open and cleaner), TRANSISTOR (germanium up to 50, silicon above).

The germanium values (Is 3.1e-7, beta 70 and 120) were fitted to land on the analysis's bias (Q2 collector 4.5 V, Q1 collector about 0.7 V at BIAS 50): **not measured on a unit**; silicon is a BC108-like pair. Host: about 4.8 ms/s of audio (RANGEMASTER 1.9, which is 12 % on the pedal), so expect roughly 25 to 35 % of a core; the cost table says 66 % (the scaled host figure, an overestimate). Not read on a pedal yet. Level: FUZZ 25..50 within 0 to +1.5 dB of the guitar, FUZZ 100 about +4 dB (`tools/research/ff_levels.c`). Tests: `tests/engine/fuzzface_test.c`.

## FUZZ FACE after the first listening (v76)

Heard on the pedal: FUZZ did nothing below about 80 %, and the guitar's volume did not clean it up. Two causes, both fixed. (1) The FUZZ pot was linear in resistance, but the gain follows 1 / (emitter resistance), so everything happened in the last fifth: the pot now has a law (the resistance falls as (1 - FUZZ)^3, a 1k audio pot; the total stays 1k so the bias is unchanged). (2) The circuit was fed 2 V of EMF per engine unit, so a normal guitar level drove it into hard clipping at every FUZZ: now 0.25 V per unit. Measured with a 196 Hz sine (THD = harmonics 2..5 against the fundamental): at a guitar's level (0.125) FUZZ 0 / 25 / 50 / 75 give -63 / -17 / -9 / -8 dB, and at FUZZ 60 the same note is -8.6 dB at full level, -15 dB 12 dB lower and clean (-45 dB) at 24 dB lower. The make-up gain now follows FUZZ so the loudness stays within about 6 dB across the travel. The cleanup is still more abrupt than a real pedal's (a knee within about 12 dB); loading of the pickup by the guitar's own volume pot is not modelled.

## ACOUSTIC PRE (BST) and ACOUSTIC DRIVE (SFX), v76

For a piezo pickup into a PA or a recorder; the research and its sources are in [research/ACOUSTIC-BOOSTS-RESEARCH.md](https://github.com/daverage/openpocket/blob/archive/pre-gold/docs/research/ACOUSTIC-BOOSTS-RESEARCH.md). They sit in different blocks so they can be used together. Starting points were set from that research and a synthetic test, **not tuned on a real piezo**: set them by ear.

**ACOUSTIC PRE** (seven biquads, no solver): LOW CUT 20 to 200 Hz (second-order high-pass); DEQUACK = a dip at 2.6 kHz (up to -6 dB), a high shelf at 6.5 kHz (up to -5 dB) and a further dip at 2.9 kHz that is blended in only on the pick attack (a fast level over a slow one; at DEQUACK 100 the attack at 2.9 kHz is about 0.5 of its sustained level, and a held note is not touched); BODY (below 50 a bell at 300 Hz cuts the box up to -8 dB; above 50 a low shelf at 160 Hz gives up to +5 dB and a high shelf at 8 kHz up to +3 dB); NOTCH (0 = off, else 80 Hz to 4 kHz, Q 8, 24 dB deep, for feedback); LEVEL -12 to +12 dB (unity at 50 with +0.8 dB of make-up for the default dips). It has no limiter of its own: the global limiter is after it.

**ACOUSTIC DRIVE**: before the clipper a high-pass (90 to 260 Hz with PIEZO), a one-pole low-pass (9 to 3.8 kHz) and a quack dip; a soft, slightly asymmetric tanh clipper (gain 1 to 61; it was 1 to 15 and did not overdrive at the first listening; DRIVE 60 on a guitar's level now measures THD -14 dB, DRIVE 100 about -9 dB) run at twice the rate with half-band filters; after it a DC block and the TONE low-pass (2.5 to 10 kHz); then the dry guitar is blended back, **delayed by the 18.5 samples the half-band filters take** and the low-passes kept one-pole, so the blend does not comb (at BLEND 50 and DRIVE 0 the response is within -2 to +0.6 dB from 200 Hz to 6 kHz; with a plain, undelayed dry it had a 10 dB hole above 5 kHz). Measured aliasing of a hard-driven 5 kHz sine: -77 dB with the 2x oversampling, -38 dB without, so the 2x stays. Trim -0.4 dB at noon (`engine/px_trim.h`).

Host cost 0.45 ms/s (PRE) and 0.56 ms/s (DRIVE) against RANGEMASTER's 1.9 (12 % on the pedal), so a few per cent each is expected; **not read on a pedal yet** (the cost table's 6 to 8 % is the scaled estimate). Tests: `tests/engine/acoustic_test.c`.

## SIGNATURE (BST)

SIGNATURE is a selectable preamp voicing for electric guitar. BODY shapes the low mids. FOCUS tightens the bass and pushes the mids before coloration (a −8 dB low shelf at 230 Hz and, since v99, a broad +4 dB bell at 650 Hz after the RANGEMASTER's mid hump) and adds a gentle high shelf at the end. RICHNESS adds an even-order component. PUNCH follows the difference between fast and slow envelopes to lift the pick attack. LEVEL applies independent output gain from −12 to +12 dB. The default voicing is BODY 60, FOCUS 55, RICHNESS 25, PUNCH 30 and LEVEL 0 dB. For always-on use, enable PRE / BOOST in the preset. Valve can be enabled independently and runs ahead of PRE / BOOST.

The color stage (v99) is the JFET stage of the Xotic EP Booster V2 as traced by Aion FX: an MMBF5457 common-source stage on about 8.4 V, 8k2 drain, 4k7 source bypassed by 10 µF through the 10k GAIN rheostat, then a 1k + 15k / 3n3 low-pass (3 kHz, BRIGHT off). RICHNESS turns the GAIN rheostat from 10k to 100 Ω (log); RICHNESS 0 is clean. The stage's drain is solved per gate volt when RICHNESS changes, and the sample loop reads that curve, so the coloration has the circuit's shape: mostly second harmonic, and the one-sided clipping (odd harmonics) only on hot peaks. Only what the stage *adds* is mixed in, after the 3 kHz RC; the boost's gain stays with LEVEL. The drive follows the playing level so the stage always sees a solid pick (0.3 V peak of pickup EMF): the color is the same from about −20 to −60 dBFS. The JFET's IDSS 3 mA and Vp −1.5 V are typical MMBF5457 values, not measured. [Aion FX circuit trace](https://aionfx.com/app/files/schematics/xotic-ep-booster-trace-schematic.pdf)

Four biquads handle the tonal shaping: a broad low-mid bell (BODY), a mid bell and shelves for bass and definition (FOCUS). The Maximizer influence is spectral. The target is under 5% of the BlackBox's audio processing budget, pending pedal measurement.

## Not done / open
* None of this has been **heard or measured on the pedal**. Level matching between the types and the factory presets is not done (their SFX trim is 0).
* EP BOOST uses the EP-3 circuit family. The Xotic V2 trace and a level-matched DI comparison could inform a future model.
* The BBE's phase behaviour is in the delays, but the real unit's dynamic high-frequency stage (if any) was not found in the captures; LO CONTOUR and PROCESS separately were not measured.
* The Better Box has no capture or schematic: the detector mix, time constants and the 2:1 law are the maker's words turned into a mechanism.
