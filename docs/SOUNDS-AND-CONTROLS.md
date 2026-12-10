# OpenPocket sounds and controls

OpenPocket is built for guitar pitch effects, synth voices and boosts, with scenes and footswitch gestures
for live switching. [Live controls](#controls) · [Footswitch gestures](#footswitch-gestures) · [Global settings](#global-settings)

## Signal chain

The default chain is **Gate → Boost / Preamp → Dynamics → Pitch → Synth → Filter → Drive / Fuzz → Special FX → EQ → Modulation**.
The separate Valve input stage sits ahead of it. Each patch stores its own block order. On PLAY,
double-click PUSH to grab the selected block, turn PARA to move it, then press PUSH to drop it.

Each block stores its effect model, on/off state and up to five parameters. The display shows values such as
semitones, gain in dB, frequency or an effect-specific setting.

### SYN — waveform-following synths
Play these voices from a normal guitar. The bank synths shape the guitar’s harmonics to follow picks,
bends, slides, mutes and chords. The square-wave voices suit single-note lines.

| Family | Type | Settings | How it works |
|---|---|---|---|
| Chords (filter bank) | BANK ORGAN | REGISTER (JAZZ, FULL, GOSPEL, CHURCH), PERC, SUSTAIN, TONE, LEVEL | drawbars 16' 8' 4' 2 2/3' 2' from POLY OCTAVE HQ's 26 bands. PERC restarts on each pick. Add MOD ROTARY. |
| | HAMMOND | REGISTER (JIMMY, BLUES, ROCK, GOSPEL), PERC, DRIVE, LESLIE (0 off, 1-49 CHORALE slow, 50-100 TREMOLO fast), LEVEL | v98: BANK ORGAN's drawbars as a tonewheel organ, with percussion, a valve drive and its own Leslie whose rotors ramp between speeds |
| | STRINGS | TONE, ATTACK, RELEASE, CHORUS, LEVEL | v98: every harmonic at about 1/k, like a bowed string's saw (it was drawbar octaves and sounded like an organ); held level, bowed attack and release, three-voice ensemble chorus |
| | CHOIR PAD | VOWEL (sets OO-AH-AH, OH-AH-EH, OO-OH-AH, AH-EH-EE, OO-AH-EE), ATTACK, RELEASE, CHORUS, LEVEL | v98: three sections, each singing its own vowel: basses on the octave down, tenors on the note, sopranos on the upper harmonics. The formants are broad, so the sound no longer moves like a wah |
| | ARCADE | WAVE (SQUARE, PULSE 25 %, PULSE 12.5 %), ARP (0 off, then an octave flip 6-24 times a second), CRUSH (sample rate and bits), RELEASE, LEVEL | v98: a polyphonic chip voice. Each note becomes a square or pulse built from its own harmonics. Nothing is pitch-tracked, so chords work |
| | STRINGS OCTAVE, CHOIR OCTAVE | TONE or VOWEL, ATTACK, RELEASE, OCTAVE MIX, LEVEL | OCTAVE MIX sets the level of the existing octave-down and octave-up voices. At 0 they are muted, at 50 they match the original blend, and at 100 they double in level. Chorus is fixed at 50. |
| | BRASS | TONE, BITE, RELEASE, WIDTH, LEVEL | drawbars with the 2 2/3', a filter that opens on the pick and settles |
| | PIPE ORGAN | STOPS (FLUTES, DIAPASON, FULL, MIXTURE), SWELL, RELEASE, TONE, LEVEL | up to 16' .. 1' including the 1 3/5' |
| One note | SQUARE SYNTH | SWEEP, RESONANCE, SUB, MIX | Square wave and sub from the guitar signal |
| One note | SQ BRASS, SQ BASS, SQ FLUTE | CUTOFF, RESONANCE, ENVELOPE, SUB, LEVEL | SFX SQUARE SYNTH's square and sub, then a brass filter, a bass filter or a rounded flute with breath |


AMP opens Synth, CAB opens Pitch, DLY opens Drive / Fuzz and REV opens Filter on the physical pedal.
The [changelog](CHANGELOG.md) describes the v99 change of block layout.

### BST — BOOST / PREAMP

RANGEMASTER, EP BOOST, MAXIMIZER, ACOUSTIC PRE (for a piezo pickup into a PA or a recorder: LOW CUT 20 to 200 Hz, DEQUACK, BODY, a feedback NOTCH 80 Hz to 4 kHz, LEVEL -12 to +12 dB), SIGNATURE, and ENHANCE (moved here from SFX: BETTER adds second-harmonic warmth in parallel with the untouched signal, LOUDER is a clean 0 to +12 dB boost; [ENHANCE.md](https://github.com/daverage/yafx/blob/archive/pre-gold/docs/ENHANCE.md)). Details in [PEDALS.md](PEDALS.md). It is reached with the FX button (GT, BST, DYN, SFX, EQ in the chain order), can be assigned to a footswitch in STOMP mode like any block, and is CC 29 (on/off), 61 (model), 97 and 102..105 (settings), toggle CC 17 in [MIDI.md](MIDI.md).

SIGNATURE combines broad tone shaping, JFET-inspired harmonic color, pick attack enhancement and clean output gain. Its controls are BODY, FOCUS, RICHNESS, PUNCH and LEVEL (−12 to +12 dB). v98: RICHNESS follows your playing level (up to −17 dB of second harmonic at 100 at any level; before, a DI guitar got −30 dB), and PUNCH lifts the pick by up to about 8 dB (it was 5). v99: both keep that strength on a quiet input, down to about -60 dBFS, FOCUS also pushes the mids (+4 dB at 650 Hz at 100, Rangemaster-style), and RICHNESS is the traced Xotic EP Booster V2's JFET stage (RICHNESS turns its GAIN). [SIGNATURE in the pedal guide](PEDALS.md#signature-bst)

SIXPENCE is a buffered treble boost with independent VOLUME and GAIN controls. Both start at 50. GAIN drives the clipping stage, and VOLUME sets the output level. Either control at zero mutes the block once the control has settled. The v108 calibration raises the clipping headroom and preserves the clean gain and EQ.

### Effects

NOISE GATE retains the original, inexpensive algorithm with THRESH and RELEASE.
NOISE SUPPRESSOR uses a clean-input sidechain before Valve and PRE / BOOST, regardless of its position in the chain.
Its controls are THRESH, RELEASE, HUM (OFF / 50 HZ / 60 HZ / AUTO), and HUSH. THRESH 0 disables broadband reduction while HUM and HUSH remain available.
HUM removes three narrow mains harmonics at the input. HUSH gently expands the high band using a fixed complementary crossover.
The suppressor manages hold, hysteresis and its approximately 80 dB maximum reduction internally.
Set THRESH as low as practical for quiet picking, legato and volume swells. A gate cannot distinguish a wanted note below the noise floor from noise.

NOISE REDUCER (0.10.0) removes hiss rather than switching the guitar off. It splits the clean input into six bands (250, 700, 1500, 3000, 6000 Hz) and finds each band's noise floor by itself by minimum statistics: the floor is learnt in about 2 s of steady noise and only rises slowly otherwise, so a decaying note, a held note or steady playing is not taken for noise. Each band is turned down only while it holds little more than its noise, so the hiss above a low note is reduced while the note sounds, and a note rings until it reaches the hiss. No latency is added, and the bands sum back to the input exactly when nothing is reduced.
Its controls are STRENGTH (how far, 0 to 10 dB, a band must rise above its noise to stay fully open), REDUCTION (the most a band is turned down: 0 = off, 50 = −30 dB, 100 = −60 dB), RELEASE (20 to 500 ms) and HUM (as the suppressor's). It does not need a threshold for your rig. It costs more processing than the suppressor (an estimated 14 % of a core).

**Patch settings → Patch volume** balances patches independently of any effect, from −15 to +15 dB in 0.3 dB steps (50 = 0 dB).
On the pedal, FX visits Patch settings after Valve Level; turn PARA to adjust. FX from the patch list opens volume directly; the browser list has a Patch volume action. Patch lists show the level alongside each name.
MASTER retains its existing behavior.

Keep GATE before pitch processing.
When placed after pitch processing, an additional internal 100 ms hold accommodates delayed wet output without adding audio latency.
See [implementation and validation](https://github.com/daverage/yafx/blob/archive/pre-gold/docs/research/NOISE-SUPPRESSOR.md).

| Block | Types |
|---|---|
| GT | NOISE GATE (THRESH, RELEASE), NOISE SUPPRESSOR (THRESH, RELEASE, HUM, HUSH), NOISE REDUCER (STRENGTH, REDUCTION, RELEASE, HUM) |
| DYN | SQUASH (Dyna Comp), STUDIO (parallel, MIX), OPTO LA-2 (optical, slow release), SLOW SWELL (violin-style attack) |
| PIT | OCTAVER (analog: SUB −1, SUB −2, UP +1), LOWEST OCTAVE HQ, POLY OCTAVE 2 (since v105 the polyphonic octave of type 4: it replaced POLY OCTAVE HQ, and saved presets keep their settings; POG's +1 and −1 voicing with no CHARACTER, the finer bank: DRY, OCT −1, OCT +1, RANGE, OCT −2), POG OCTAVE HQ (a POG-inspired octave on a finer 46-band bank: DRY, OCT −1, OCT +1, OCT +2, CHARACTER; CHARACTER 50 is the POG's measured colour, 100 more of it: a brighter, organ-like +1 that carries the pick, and a thicker −1 with more midrange; see docs/research/POG-OCTAVE.md), WHAMMY (SHIFT −12 to +12 semitones, MIX, GLIDE; since v106 on PITCH SHIFT's low-latency engine, so chords stay whole), HARMONIZER, DETUNE and PITCH SHIFT. PITCH SHIFT moves the whole signal, chords included, from −12 to +12 semitones with FINE ±50 cents and MIX, with about 14 ms of added delay. Presets saved with POLY SHIFTER or DOWN TUNE load as PITCH SHIFT with the same interval. |
| SFX | RING MOD, BITCRUSHER, SLICER (8 rhythm patterns), LO-FI RADIO, ACOUSTIC SIM (v101: an electric guitar as a miked steel-string acoustic, polyphonic, no pitch tracking. BLEND goes from PIEZO (the bridge pickup's sound, no body) to MIC (the miked body, the default), level-matched; MODEL DREAD / ORCH / JUMBO picks the body; BODY sets how much the body's resonances and its short wooden ring-out sound (50 as voiced, 0 none, 100 twice); TOP sets the string attack and the air; LEVEL ±12 dB. Inside, a single-coil pickup's resonance is undone and four bands sharpen the pick attack and make the treble die away sooner, as an acoustic's body takes it. Use it with the Valve off and a full-range output. DREAD's body is fitted to measured piezo-to-microphone responses of a real Yamaha dreadnought; ORCH and JUMBO are scaled from it; see [ACOUSTIC_SIM.md](https://github.com/daverage/yafx/blob/archive/pre-gold/docs/ACOUSTIC_SIM.md)) |
| DRV | FUZZ FACE (the two-transistor circuit solved sample by sample, with FUZZ, VOLUME, PICKUP, BIAS and a germanium / silicon TRANSISTOR switch: it cleans up with the guitar's volume), POLY OCT FUZZ (octaves up and down on a filter bank into a Fuzz Face clipper: DOWN, UP, FUZZ, TONE, LEVEL), ACOUSTIC DRIVE (a drive for a piezo: it takes the lows and fizz off before a soft clipper and blends the dry guitar back; DRIVE, BLEND, PIEZO, TONE, LEVEL), CONTINUUM (one amp, not a choice of amps: GAIN moves through three amps fitted to captures of the real ones — Vox AC15 Top Boost at 0, Marshall JCM900 at 50, Peavey 5150 at 100 — their stage gains, biases, filters, tone stack and power stage moving together, the 5150's fourth stage fading in over the top half; level matched over GAIN; use a cab sim after it; GAIN, BASS, MID, TREBLE, LEVEL ±12 dB) |
| FLT | FIXED WAH (the Vox V847 tone curve with the pedal parked; POSITION, PEAK, LEVEL), ENVELOPE WAH (Mu-Tron), AUTO WAH (LFO, or fixed wah with DEPTH 0) |
| EQ | 5 BAND, GRAPHIC 5 (the Mesa "V"), PARAMETRIC |
| MOD | CE CHORUS, DIMENSION (4 modes), FLANGER, PHASE 90, SMALL STONE, UNI-VIBE, OPTO TREMOLO, BIAS TREMOLO, HARMONIC TREM, ROTARY (Leslie, real SLOW↔FAST ramp), VIBRATO |
### Overload (v75)

The pedal watches how much of each audio block's time the effects take. When it stays over 85 % for four blocks in a row it **switches off the heaviest block** (a short fade, nothing in the preset changes), then waits a moment and, if it is still over, the next heaviest, up to three. Only when that is not enough, or there is nothing left to switch off, does it do what it always did: pass the dry guitar through (BYPASS). The screen reads **SHED 71%** instead of DSP while a block is off for the load, and the web editor hatches its tile and offers **Bring back**. From PLAY, press **FX + PUSH** together when SHED is shown. From Global → Diagnostics, press PUSH. Recovery retries the paused effects. The safeguard can shed them again if the patch is still too heavy. A block comes back by itself when you switch it or change its type, and every preset change starts clean. The gate is never switched off. The web editor also warns before you switch on a block or pick a type that its estimate says will not fit (the estimate is `docs/pxcost.js`, from host timings scaled to one pedal reading; the real shares are PING's, shown in the editor's load popover).

## Factory presets and your own sounds
The factory presets are level-balanced to the dry guitar. Each preset’s **Patch volume** (Patch Settings,
-15..+15 dB) is set so that the mean loudness over the five bundled guitar loops (ITU-R BS.1770) is within 0.15 dB of the dry guitar (`tools/levels/preset_levels.py`; `tests/engine/factory_test.c` keeps it
within 0.5 dB and the peaks under -3 dBFS). The estimated processor share of every preset is under 55 % (the editor's `docs/pxcost.js`).

| Group | Slots |
|---|---|
| Clean, boost and dynamics | 01 CLEAN COMP (SQUASH), 02 STUDIO CLEAN (STUDIO + PARAMETRIC), 03 TREBLE BOOST (RANGEMASTER), 04 EP PUSH (EP BOOST + chorus), 05 SLOW SWELL |
| Drive and fuzz | 06 FUZZ FACE, 07 SILICON FUZZ, 08 POLY FUZZ (POLY OCT FUZZ) |
| Wah | 09 ENV WAH (with SQUASH), 10 LFO WAH (AUTO WAH), 11 FUZZ + WAH |
| Modulation | 12 CE CHORUS, 13 JET FLANGER, 14 PHASE 90, 15 UNI-VIBE, 16 SURF TREM (BIAS TREMOLO), 17 ROTARY |
| Pitch | 18 POLY OCTAVES (POLY OCTAVE 2), 19 WHAMMY +12, 20 -1 STEP (PITCH SHIFT −2) |
| Synths | 21 SQUARE LEAD, 22 JAZZ ORGAN (BANK ORGAN + ROTARY), 23 STRING PAD, 24 SQ BRASS |
| Special effects and utility | 25 SLICER, 26 NOISY ROOM (Noise Suppressor with AUTO hum removal, studio compressor) |
| Your presets (v99) | 27..52: blank (INIT 27..INIT 52: the gate only, LEVEL 0 dB), for your own sounds |

Presets you have saved are not touched: this is only what an unsaved slot plays and what **restore** gives back. The settings are a first set by ear-less measurement (the loudness and the processor share are
measured; the voicing is not yet judged on a pedal).

**Levels (v36)**: every block type, with its knobs at noon, keeps the loudness when switched on (`engine/px_trim.h`); each preset has its own **Patch volume** to balance your sounds. The output ends in a soft
limiter (transparent up to -2 dBFS) instead of a hard clip.

## Controls
| Control | Action |
|---|---|
| KNOB (PARA) | PLAY: pick the block · EDIT page: pick the line, in the order drawn (ON at the top, the model, the settings) · editing: change the value (turn fast = steps of 5; a list such as NAM MODEL or USER IR moves one filled entry per click) |
| PUSH (knob) | PLAY → open the block's EDIT page at once · model/setting line → edit · ON/OFF → toggle · editing → confirm |
| PUSH **double-click** (PLAY) | **MOVE** the selected block: knob = move it, PUSH = drop, HOME = put it back (the block's page shows for a moment between the clicks) |
| PUSH **long press (0.8 s)** | **SAVE**: store the current sound (see below) |
| HOME | Back to PLAY. On PLAY, opens the preset list. Hold for 0.7 s to open the tuner. Release and hold again for **GLOBAL**. |
| Right / left footswitch | next / previous preset (on a block's EDIT page it also goes back to PLAY, where the preset shows). Coming back to a preset you edited without saving gives the edit back (one edit is kept) |
| **Both footswitches** | **tuner** (the first one changes the preset at once, as always; the second within about 0.15 s changes it back and opens the tuner). Both again leave it |
| **Hold CAB** (0.8 s) | Cycles **PATCH → STOMP → SCENE** on a patch with scenes enabled. In PATCH, the footswitches change presets. In STOMP, they toggle the assigned effect, Valve or bypass. In SCENE, the left switch selects the previous scene and the right selects the next, wrapping between A and C. The PLAY footer shows the assignments, for example `STOMP   L: VLV   R: BYP`. Saving a patch saves the mode with it, and loading the patch brings that mode back. Patches saved before v100 keep whatever mode the pedal is in. Tap CAB to open PITCH. |
| Footswitch held + a block button (STOMP) | Assigns that footswitch. MOD, AMP, CAB, DLY and REV directly assign MOD, SYNTH, PITCH, DRIVE / FUZZ and FILTER (v99: DLY and REV were DELAY and REVERB). FX cycles through Valve, all ten blocks, BYPASS, momentary Whammy (WHM) and unassigned. Save the preset to keep its assignments. |
| BYPASS on a footswitch (STOMP) | the dry guitar, every block off (DSP off); the footer turns red (`BYPASSED`). Press again to come back. Leaving STOMP mode ends it. STOMP mode is kept in the flash with the next save |
| AMP, CAB, DLY, REV, MOD | jump to the block; press again = on/off |
| FX | Cycles through GATE, BOOST / PREAMP, DYNAMICS, SPECIAL FX and EQ in chain order, then **VALVE INPUT**. Hold for 0.8 s for MIDI and USB audio settings. |
| MASTER | output volume |

On the pedal, press **HOME**, **FX**, then **PUSH** from PLAY to open **Scenes** for the highlighted patch.
In the web editor, enable **Scenes** on the Sound page to copy the current sound to A, B and C.
To play **momentary Whammy**, enable WHAMMY in PITCH and assign **WHM** to either footswitch in STOMP mode. In the editor, choose **Whammy (momentary)** under **Sound → Footswitches**. Set SHIFT to the interval you want underfoot, such as +12, and use GLIDE to set the speed in both directions. The press slides toward SHIFT, holding sustains that interval, and release glides back to unison. The assigned switch reserves its hold and double-tap actions for playing Whammy in STOMP mode. Saving keeps the SHIFT interval and assignment.

The A/B/C buttons recall scenes in any footswitch mode. Choose **Stomp** under **Footswitches** to keep the pedal
switches on their stomp assignments while you select scenes in the editor. Choose **Scene** there to use both pedal
switches for scene navigation.
On the pedal, turn the knob to select a row and press **PUSH** to edit or confirm it. To enter a name,
turn the knob to choose a character, press **PUSH** to advance, and tap **FX** to finish. **HOME** cancels
an edit or returns to Patch Settings. Hold **PUSH** to save the patch.
Set **Scene Count** to **2** to use A and B. Either scene footswitch toggles between them. If C was active or
the default, A takes its place. C's sound and name remain saved and become available again at **3**.
The PLAY header shows the active scene or footswitch mode and the patch output level.
Each scene has its own block on/off states, settings, Valve and patch volume. Models and routing are shared.
Select a scene to edit it, and use **Copy scene to** to duplicate its sound settings. Set the default scene
and save the patch. A scene switch acts on press and skips the usual edit debounce. In SCENE mode the
footswitches' double tap and hold gestures work as in STOMP mode (v100); pressing both does not open the tuner, so use **Hold HOME**.

On **GLOBAL**, turn PARA to select **Output EQ**, **Input High-Pass**, **Limiter**, **Leveller**,
**Tuner Lights**, or **Button Lights**. Press PARA to edit, turn it to adjust, and press it again to confirm. The effects
apply live across presets. Output EQ opens a page for all five bands. Press HOME to go back from EQ, then press HOME on
the main Global page to save and go back to PLAY. Open **Diagnostics** from the bottom of the Global list.

On **VALVE INPUT**, turn PARA to adjust Drive (0 to +24 dB), and press it to toggle Valve. The stage sits ahead of the
effects chain and can run with COMP.

Current source builds add **Level**. Tap FX once more to select it, then turn PARA to adjust the valve output from −12
to +12 dB in 0.5 dB steps. Level changes the gain after the valve stage. Set it to 0 dB for unity or raise it for a boost
at low Drive. Press PARA from either setting to toggle Valve, or hold PARA to save the preset. Presets saved before
Level was added load at 0 dB. In the browser editor, open **Sound → Valve**. The Level slider appears on supported firmware.

**Screen (v36)**: PLAY shows the preset number and name large, the amp and cab, the chain in colour (on = filled,
off = dark) and the selected block; EDIT shows the block on its colour, the model, and up to 5 settings with value and
bar; the EDIT band also shows the preset number. `DSP xx%` (top right on PLAY, bottom right on EDIT) = DSP load (amber
above 80 %; red with `!` = a block ran late; which cores ran is on the diagnostics page). **Overload guard**: the
effects are bypassed until the next change, a red bar says `OVERLOAD: SOUND BYPASSED` (on EDIT the whole footer turns
red) and the footer says `TURN A BLOCK OFF` (with `PEAK xxx%` on PLAY). While a NAM model loads, the MODEL row of the
EDIT page reads `LOADING` in amber (on PLAY the corner does, and the amp name goes grey). Labels of blocks that are off
are dimmer than those of blocks that are on. `EDITED`: the sound differs from its saved slot.
Top centre of PLAY: the **battery** (v36), from the chip's own VBAT/4 channel (green, amber below 30 %, red below 15 %;
`USB` when the 5 V supply is there); the diagnostics page shows the same reading in volts. On PLAY, the line under the
tiles names a NAM amp's model and a user IR's name.

## MIDI over USB-C (test build v37; [MIDI.md](MIDI.md))
**Hold FX** for 0.8 s: the MIDI page (CHANNEL OMNI or 1 to 16, SEND, USB AUDIO, REAMP and its IN and OUT levels: [USB-AUDIO.md](USB-AUDIO.md)). Program Change 0 to 51 loads slot 1 to 52;
Control Change sets the sound; the pedal sends Program Change and Control Change for what you do on it.

| Block | On / off | Model | Setting 1 | 2 | 3 | 4 | 5 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| GATE | 20 | 52 | 33 | 34 | 35 | 36 | 37 |
| DYNAMICS | 21 | 53 | 39 | 40 | 41 | 42 | 43 |
| PITCH | 22 | 54 | 44 | 45 | 46 | 47 | 48 |
| SYNTH | 23 | 55 | 49 | 50 | 51 | 70 | 71 |
| SFX | 24 | 56 | 72 | 73 | 74 | 75 | 76 |
| EQ | 25 | 57 | 77 | 78 | 79 | 80 | 81 |
| MOD | 26 | 58 | 82 | 83 | 84 | 85 | 86 |
| DRIVE | 27 | 59 | 87 | 88 | 89 | 90 | 91 |
| FILTER | 28 | 60 | 92 | 93 | 94 | 95 | 96 |
| BST (BOOST / PREAMP) | 29 | 61 | 97 | 102 | 103 | 104 | 105 |

On / off: 64 and up is on. Settings 0 to 127 are 0 to 100. Model: the whole 0 to 127 range is divided between the block's models.
CC 7 is the MASTER volume. Details and the limits: [MIDI.md](MIDI.md).

## Saving your sounds (v25)
- `EDITED` at the top of the PLAY screen means the sound has been edited since the preset was loaded; the footer then reads `HOLD: SAVE`.
- **Long press on PUSH**: SAVE page. The knob picks the slot (1 to 52; the current preset is offered first; the
  screen shows the name of the sound that will be replaced), PUSH saves, HOME cancels.
- At the very end of the list: **RESTORE FACTORY** puts the current slot back to its factory preset (the footer reads
  `PUSH: RESTORE`; on a slot that already holds its factory sound, PUSH does nothing).
- A sound saved to another slot keeps its name: rename it in the web editor.
- The pedal starts on the slot saved last.
- Sounds are kept in flash (0xF0000–0xF4000, two copies): a power cut during a save leaves the previous version,
  never a damaged slot. They **survive OpenPocket updates** (the update loader only writes the app area). The sound
  is muted for about 0.1 s while saving. The block order is saved too. Sounds saved with v25–v28 are converted at
  the first start of v29 (the SYN block off, the default order).

## Tuner
Both footswitches, or a long press on HOME. The output is muted while the tuner is open (v36). The note, how far off it
is in cents, and an amber arrow on the side of the note that points toward in tune. Any switch leaves it.

v75: it reads from **25 Hz to 1.5 kHz** (a 5-string bass's low B is 31 Hz; it used to stop at 61 Hz) and is steadied: the median of the last five readings, a note change shown at once,
the in-tune state from 4 cents until 7 so it does not flicker at the edge. The reading is YIN (de Cheveigne and Kawahara) on the input low-passed to 11 kHz, then the fundamental's own frequency from how far its
phase turns between two windows, so a string's stretched upper partials do not pull it sharp (they did, by about 2 cents). On synthetic strings it is within 1.5 cents from B0 to E6 (tests/tunersim.c; not yet heard on a real
guitar). **The knob sets the reference A** (415 to 466 Hz, one hertz a detent; the editor's Global panel too; kept with the next save). Tuner lights: see "Global settings".

## Global settings

These settings apply across presets. On v81, open **GLOBAL** from the tuner with another HOME hold and press HOME from the main list to save and exit. In the web editor, open **Global** in the header. Changes apply live and the editor saves them automatically.

| Setting | What it does |
|---|---|
| Input high-pass | off, or 20 to 140 Hz: cuts a steady low rumble before every effect (25 Hz and below for bass, about 80 Hz for a guitar on a loud stage) |
| Output EQ | five bands, 80 Hz shelf, 250 Hz, 1 kHz, 3.5 kHz, 9 kHz shelf, each -12 to +12 dB |
| Limiter | off, or a ceiling from -0.5 to -12 dB on the output |
| Leveller (v107) | off, or a target of 0, +3, +6, +9 or +12 dB over your guitar alone. See below. |
| Tuner reference A | 415 to 466 Hz (also the knob on the tuner page) |
| Tuner lights | BLINK (HOME blinks, as before), NEEDLE (one of the seven button lights moves from HOME to CAB with the cents; the three in the middle are steady when in tune), STROBE (one light chases toward the side the note is out to, faster the further out) |
| Button lights | turn the lights off while you play. The tuner still uses its chosen lights mode. The editor labels this setting **Lights off**. |

The defaults change nothing in the sound. Older stores read as the defaults (v99: the TAILS setting went with the delay and reverb).

### Leveller (v107)

The leveller evens out presets and scenes without taking away the level changes you make on purpose.

- After you pick a preset or scene, or change a setting, it listens to about 3 seconds of your playing. It compares the loudness of your guitar going in with the effects coming out, corrects the difference, and then holds that correction until the next change. It never rides the level while you play, so your dynamics stay as they are.
- The setting is where everything lands: **0 dB** is as loud as your guitar alone, and **+6 dB** is 6 dB louder.
- The level controls stay yours. Each effect's **LEVEL** or **VOLUME**, the **GAIN** of EP BOOST, RANGE MASTER and SIXPENCE, ENHANCE's **LOUDER**, **Valve Level**, and the patch volume are kept on top of the target. So a boost with LEVEL +6 dB is still 6 dB louder, and a solo scene with patch volume +3 dB is still 3 dB louder.
- Tone controls, drive, mix, EQ and type changes are what it corrects. Turning EQ bands up makes the sound brighter or fuller, not louder.
- Silence and quiet gaps are not measured. While a knob keeps moving (an expression pedal, for example), it doesn't correct; it measures again once the knob has stayed put for about half a second of playing.
- It corrects by up to ±18 dB. The limiter still comes after it.

## Footswitch gestures
On PLAY, tap **HOME → FX → FX** to open **Footswitches**. Turn PARA to select a switch and gesture.
Press PUSH to edit, turn to choose an action and press again to apply. HOME cancels the current edit or goes back.
Hold PUSH to save the assignments with the patch. The same settings are under **Sound → Footswitches** in the web editor.

- **Double tap** defaults to **Next Patch** on either footswitch in Stomp and Scene modes. Choose an action or **Off** for a patch that needs different behavior. In Patch mode each press moves one patch in its usual direction.
- **Hold** defaults to Off. A configured hold takes back the initial press before its action runs. In Scene mode, a double tap returns to the scene that played before the first tap before running its action. Single presses still act immediately.
- A footswitch assigned to **momentary Whammy** in Stomp mode uses press and release for the glide.

Actions include toggling one of the blocks or Valve, bypass, tuner, next or previous patch, and cycling the footswitch mode.

## Stage view (v75)
The web editor's **Stage** button: a big second display for the pedalboard (put a phone or laptop beside it). The preset, the blocks that are on (tap one to switch it), the two footswitches with their assignment and
gestures (tap one as on the pedal), previous / next preset, a **tuner** (the pedal's own: it opens its tuner page, the output is muted, the editor draws the note and the needle), a screen lock (tap to lock, hold the padlock for
a second to unlock), and three looks (Color, AMOLED, Mono). The screen stays on where the browser allows it.

## Diagnostics

Open **GLOBAL** by holding HOME for the tuner, releasing it, and holding it again. Select **Diagnostics** at the bottom
of the list and press PARA. Turn PARA to switch diagnostic pages. Audio plays while they are open. When the load safeguard has paused blocks, PUSH retries them and keeps Diagnostics open. Green indicates normal
operation, amber indicates DSP load above 80%, and red indicates a late block or bypassed effects.

- **Page 1, the DSP:** the load as a bar with the safety bypass's limit marked (`GUARD 93%` with both cores, 85 % on one)
  and the peak since the preset was set; which cores ran (`C1` the second core, `C0` the fallback on the main core, `2C`
  both) and `PK`, the highest block load since boot; a bar for each core while the NAM network is split between them;
  `LATE` (blocks that ran late), `CLIP` (blocks at the soft clipper) and `BYPASS`; the four costliest blocks as bars, the
  heaviest in amber.
- **Page 2, input and power:** a meter for each input channel (`L -62 DB`, dB below full scale; with nothing plugged in,
  the pedal's own noise floor), with the last 3 dB marked as the clip zone; a marker that lights for 2 s when the output
  reaches the soft clipper, with the count; the battery as a cell with its volts and percent (`USB` on the 5 V supply);
  the raw battery readings (`C9`, `CH`).

## Audio input (v26–v28)
Like the official firmware: input and output in 24 bits (v26), and the guitar read from the left channel only (v28).
The right input channel only carries constant noise (−77 dB); before v28 it was mixed into the sound, and the
high-gain amps turned it into a constant hiss, even with nothing plugged in.

## Checks run on the PC (with the pedal's own math library, `firmware/px_math.c`)

_Measured at v35 on the original amp, cabinet, delay and reverb chain. Those blocks no longer exist; the current checks are in `tests/run_tests.sh`._

- 2,443 configurations (every block × type × extreme settings, changed while playing; signal, silence, very loud
  signal): 0 NaN.
- 231 long runs (3 s plucked string + 8 s of silence, every model at full settings): nothing runs away; only the
  delays at FDBK 100 keep repeating (by design).
- Pitch shifters: 100 % of the energy on the target note (440 Hz, 110 Hz, −7 semitones) thanks to phase alignment
  at every crossfade (SOLA).
- Digital silence: no more denormal numbers (silence used to cost 25× more CPU on the PC).
- Memory: engine 247 KB in the 336 KB POOL area (v35: delay and reverb in 16 bits; v34: 332 KB).
- Preset saving (`tests/test_store.c`): power cut simulated at 1,286 points of a save → old version kept 578 times,
  new one 708 times, never a damaged slot; no write outside the preset area.
- CPU: v25 loaded the pedal too much (DOOM SLUDGE in BYP at 89 % on v26). v27 computes the cabinets and the amp
  differently (same sound, 0.5 dB on average): about −16 % on DOOM SLUDGE, −19 % on GROOVE METAL, i.e. +16 to +22 %
  over v24 (BYP guard at 85 %).

## USB update (v24)
Over USB the pedal shows up as a MIDI device named "YAFX" ("OpenPocket" before v113) (and, with the USB AUDIO setting on, a sound card: [USB-AUDIO.md](USB-AUDIO.md)). The installer page (`docs/install.html`, published
on GitHub Pages) recognises it, installs a new version or takes the pedal back to the official firmware. During an
update the screen shows `UPDATE` and the current step; if it fails, `FAILED -N`, then the pedal restarts on the
previous version (nothing is written before the pedal has checked the package).


<details>
<summary>Historical reference for the v37 amplifier and cabinet chain</summary>

### AMP — NAM: neural amp models (v37; MODEL, GAIN, BASS, MID, TREBLE)
The ninth AMP type plays Neural Amp Modeler A2 networks: 12 factory models (TWIN, AC15, SUPER 59, SHIRL CL, JCM900,
SHIRLEY, JCM2000, MARK IV, JVM OD2, PRO MOD, 5150, 6505 RED) and 16 user slots filled from the web editor with A2
captures. MODEL picks the network, GAIN sets the level into it (±12 dB), BASS / MID / TREBLE are an EQ after it. The
models have no cabinet: keep a CAB after the AMP. All the factory presets use NAM. Details: [NAM.md](NAM.md).

### AMP — 8 amps, fitted to captures of the real ones (GAIN, BASS, MID, TREBLE, PRESENCE)
Since v34 there are fewer amps, and each one is fitted by computer to a capture of the real amp (method and
references: [NAM.md](NAM.md)). With the knobs at noon it sounds like the capture.

| Type | Style | Reference |
|---|---|---|
| TWIN | American clean | Fender Twin Reverb |
| AC15 TB | chime | Vox AC15 Top Boost |
| JCM900 | British crunch | Marshall JCM900 |
| JCM2000 | British lead | Marshall JCM2000 DSL |
| MARK IV | American lead | Mesa Boogie Mark IV |
| SHIRLEY | boutique crunch | Friedman Dirty Shirley |
| PRO MOD | modern rock | Splawn Pro Mod |
| 5150 | high gain | Peavey 5150 |

Each amp = 1 to 4 preamp stages (gain, asymmetry, RC filters per stage) oversampled ×4, input filter (tightness),
a "bright" cap that fades as the gain goes up, a tone stack, presence, resonance, power-stage saturation and supply
sag (asymmetric triode curve, bias shift that follows your playing, sag that reaches the preamp too). All 8 amps are
level-matched (±0.1 dB).

### CAB — 7 cabinets (BODY, BRIGHT, MIC) and USER IR (v38: IR, LOW CUT, HIGH CUT)
1x12 US OPEN (Jensen C12N) · 2x12 BLUE (Alnico Blue) · 4x12 GREEN (Greenback) · 4x12 T75 · 4x12 V30 (Vintage 30,
fitted to measurements since v34) · 1x12 CREAM · DI (NO CAB) · USER IR.
**USER IR** (v38) plays a cabinet impulse response loaded from the web editor (8 slots, a `.wav` file each): its first
23 ms (1024 samples at 44.1 kHz), convolved exactly (partitioned FFT), at the same loudness as the other cabinets. IR
picks the slot (its name shows on the PLAY page), LOW CUT 20..400 Hz, HIGH CUT 20 kHz..2 kHz.
Speaker resonance, presence dips and peaks taken from the makers' curves (the V30 from 8 measured amp / amp + cab
pairs). **MIC** moves the mic from the edge (dark) to the centre (bright).
Each cabinet also has a detail layer: the cone's breakup resonances between 1.2 and 6 kHz, the comb filtering of an
off-axis mic (MIC 0 = cone edge: dip around 6 kHz; MIC 100 = centre: out of the audio band) and the rear wave of
the open-back cabinets (1x12 US, 2x12 BLUE), computed with resonators.

### DRV — overdrive, distortion and fuzz
| Type | Style | Reference |
|---|---|---|
| TS9 | overdrive (mid hump) | Ibanez TS9 |
| KLON | transparent overdrive | Klon Centaur (clone) |
| M77 OD | boost / hot overdrive | MXR M77 Custom Badass |
| SWEDE HM-2 (LOW, HIGH) | Swedish distortion | Boss HM-2 |
| FUZZ FACE (FUZZ, LEVEL) | two-stage germanium-style fuzz | Dunlop JDF2 |

The TS9, KLON, M77 and HM-2 are fitted to pedal captures at noon. FUZZ FACE uses two biased clipping stages with
input and output coupling filters, inspired by the germanium JDF2. FUZZ sets gain and LEVEL sets the output.
The shared clipping model uses a fixed amount of work per sample in both blocks.
[Dunlop JDF2 manual](https://www.jimdunlop.com/content/manuals/JDF2.pdf) · [Fuzz Face circuit measurements](https://www.gitec-forum-eng.de/wp-content/uploads/2019/02/poteg-10-08-05-5-fuzz-face.pdf) · [Embedded circuit-model research](https://doi.org/10.1007/978-1-4020-9823-9_7)

</details>
