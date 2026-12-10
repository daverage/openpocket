# Yet Another FX changelog (OpenPocket fork)

Historical releases retain their original names and version numbers. YAFX is the new identity of the existing fork.

Every release, newest first. This file replaces the per-version WHATS-NEW files.

## YAFX 0.11.0

A noise reducer in the GATE block, a tighter low end on CONTINUUM's high-gain end, and an editor fix. **Presets are kept.** CONTINUUM sounds different above GAIN 50; everything else is unchanged.

- **GATE NOISE REDUCER: hiss taken out band by band, not the guitar switched off.** Six bands (split at 250, 700, 1500, 3000 and 6000 Hz) each find their own noise floor by minimum statistics, the method of speech and studio noise reduction, and each is turned down only when it holds nothing but hiss, so the hiss above a held low note goes too, and a note rings out until it reaches the hiss. It learns your rig's noise by itself (a steady floor in about 2 s) and never takes a decaying note or steady playing for noise. No added latency. Short quiet bursts (a button's click, USB interference) are reduced with the hiss instead of opening a band; with REDUCTION 0 the signal is untouched. Controls: STRENGTH (how far above the noise a band must be to stay open), REDUCTION (the most a band is turned down, to −60 dB), RELEASE (20 to 500 ms), HUM (as the suppressor's).
- **DRIVE CONTINUUM: a tighter 5150.** Its low end built up past the JCM900 (about 8 dB more below 90 Hz at GAIN 100): the 5150's input high-pass is now 150 Hz (was 96) and its resonance +3 dB (was +6.2), about 4 dB less bass at full GAIN. GAIN 0 to 50 is unchanged and the loudness stays matched.
- **Editor: a name still being typed is saved.** Typing a new name in the name box and then pressing Save, Save as or Ctrl/⌘+S without leaving the box saved the old name (and said so). The name in the box is now applied first, and Save is available as soon as a new name is typed.

| Pedal | Firmware file |
|---|---|
| Donner Pocket X | `PocketX_0.11.0.fwsc` |
| M-VAVE BlackBox | `BlackBox_0.11.0.fwsc` |

## YAFX 0.10.0

A new amp in the DRIVE block. **Presets are kept; every other sound is unchanged.**

- **DRIVE CONTINUUM: one amp from chime to high gain.** GAIN moves continuously through three amps fitted to captures of the real ones (the fitted amps of OpenPocket v34): a Vox AC15 Top Boost at 0, a Marshall JCM900 at 50 and a Peavey 5150 at 100. It is one preamp whose stage gains, biases and filters, tone stack and power stage move together (the 5150's fourth stage fades in over the top half), not a switch between amps; the loudness stays the same over the whole GAIN knob. Controls: GAIN, BASS, MID, TREBLE, LEVEL (±12 dB). Put a cab sim (or an amp's power section and cabinet) after the pedal.

| Pedal | Firmware file |
|---|---|
| Donner Pocket X | `PocketX_0.10.0.fwsc` |
| M-VAVE BlackBox | `BlackBox_0.10.0.fwsc` |

## YAFX 0.9.0

Gig fixes from a review of all the sound processing, and real version numbers. **Presets are kept.** PITCH SHIFT, WHAMMY and PHASE 90 sound different; everything else is unchanged.

- **Version numbers are now major.minor.patch.** This release is **0.9.0** (it was v115, build 1015); the pedal reports `PocketX_0.9.0` / `BlackBox_0.9.0` and the packages are named the same. The installer still recognises pedals on the older numbered builds.
- **Factory preset 20 is now called -1 STEP** (it was DROP D; the same sound, PITCH SHIFT −2 semitones).

- **PITCH SHIFT and WHAMMY stay clean.** After about 6 minutes of use they turned harsh and kept getting worse (-1 STEP and momentary Whammy included); bypassing the block didn't help. They now sound the same after hours as at power-on.
- **PHASE 90 reworked.** The sweep no longer follows how hard you pick, the added grit (about 10 % harmonics on a loud note) is gone, and DEPTH no longer stalls the sweep above 57: the swoosh is smooth over the whole knob.
- **PITCH SHIFT:** no burst of aliasing when going from a shift up to a shift down.
- **ACOUSTIC PRE:** turning NOTCH no longer clicks.
- **Tuner:** reads true; it was about 0.7 cents flat (it assumed 44 100 Hz, the pedal runs at 44 117.6 Hz).
- **Range Master** and the **noise gate's HUM** setting: out-of-range stored values are handled safely.

| Pedal | Firmware file |
|---|---|
| Donner Pocket X | `PocketX_0.9.0.fwsc` |
| M-VAVE BlackBox | `BlackBox_0.9.0.fwsc` |

## YAFX v114 · build 1014

Fixes from a review of the firmware, and a BYPASS you can't miss. **The sound processing (engine) is unchanged; presets are kept.**

- **BYPASS fills the screen.** When BYPASS is on (a STOMP footswitch, or a double tap / hold gesture in any footswitch mode), the play screen turns red with BYPASSED, the preset, and the footswitches (STOMP) or the scene (SCENE).
- **Timing no longer misfires every 3 minutes.** The pedal's millisecond clock jumped back to zero every 178.9 s, so a button hold, the debounce or a USB retry could fire early around that moment.
- **"SAVED" no longer freezes the pedal** for 0.7 s; the buttons and MIDI keep working while it shows.
- **MIDI model changes** (Control Change) follow the editor's rules and keep the block's settings; a failed MIDI-settings save now says NOT SAVED.
- **Store and editor:** a damaged stored HIGH-PASS value reads as off (it could wrap to 44 Hz); a failed slot write from the editor is undone in the pedal; the global settings are checked the same way by the editor and at power-on (a stored LIMITER above 24 now reads as 24).
- The diagnostics page shows the real 85 % load limit on both cores.
- Code clean-ups with no audible change (the output stage is bit-identical).

| Pedal | Firmware file |
|---|---|
| Donner Pocket X | `PocketX_1014.fwsc` |
| M-VAVE BlackBox | `BlackBox_1014.fwsc` |

## YAFX v113 · build 1013

The firmware takes the Yet Another FX name. **Names and screens only: no DSP, preset format, SysEx header, USB VID/PID, flash layout or package marker changed.**

- **Pedal screens** say YAFX at start-up and in safe mode.
- **USB**: manufacturer "Yet Another FX"; the MIDI and audio device is "YAFX" (it was "OpenPocket"); the update loader is "YAFX Update" (was "OpenPocket Update"). Your DAW or system may list the pedal as a new device once; re-select it. The USB audio device name changes the same way, so a reamp tool should look for "YAFX" (`tools/reamp/usb_reamp.py` accepts both names).
- **Upgrading from earlier fork builds needs no stock firmware.** The installer and editor of this release recognise both the YAFX and the earlier OpenPocket device and loader names, so a pedal on v112 or older updates straight to v113, and an interrupted install left by an older loader can be finished.
- **Kept on purpose:** the package identities PocketX_1013 / BlackBox_1013, the loader identity `ota-OpenPocket_900` (the update mechanism matches it; the hosts also accept `ota-YAFX_900`), SysEx headers, the `openpocket-presets` file format and the editor's storage keys. Presets and backups from this fork stay valid; presets from the original upstream OpenPocket remain incompatible.
- The command-line flasher and the simulator use the YAFX names.

## OpenPocket v112 · build 1012

- **LO-FI RADIO is exactly dry at MIX 0.** Since v107 its level trim (+1.8 dB) stayed on at MIX 0, so the effect at zero was about 2 dB louder than bypass. The trim now fades in below MIX 25 and is the same as before from the stock MIX 25 upward.
- No other sound changed. The host tests for WHAMMY now match its range of -12 to +12 semitones and the feathering to dry near unison.
- Known: WHAMMY with GLIDE at 0 (an instant jump) ticks once as it crosses unison. From GLIDE 5 up it stays clean.

| Pedal | Firmware file |
|---|---|
| Donner Pocket X | `PocketX_1012.fwsc` |
| M-VAVE BlackBox | `BlackBox_1012.fwsc` |

## OpenPocket v111 · build 1011

- **A clean-up release. The sound is unchanged from v110** (the engine is bit-identical, checked on 1064 runs).
- **The preset store reads the current format only** (formats 10 and 11, written since v99). A store from an older firmware is left untouched: it is not read and not written over. The old-layout (delay and reverb) conversions, the Valve and Rangemaster upgrades and the editor's old-layout file import are removed.
- **A leaner tree.** Research notes, lab tools, test-channel builds and the per-version notes are gone from the main branch. Everything that was removed is kept at the tag `archive/pre-gold`. These notes now live in this one file.
- **Installer page:** the `?channel=` test-build option is removed.
- **Removed with the research code:** the Bluetooth test image (and `make ble`, `make log`, the Chocolate Plus tool), the timing, watchdog, contention-probe and clock-selection research flags, and the USB measurement option. The released firmware image is byte for byte the same as before this removal.

## OpenPocket v110 · build 1010

- **Reamp is on the pedal.** Hold FX for 0.8 s to open the MIDI page. New rows: **REAMP** (on or off, live, never saved, needs USB AUDIO on), **REAMP IN** and **REAMP OUT**. PLAY's status shows `RMP` while reamp is on.
- **Levels to balance a reamp.** REAMP IN sets the playback's level into the input and REAMP OUT sets the effects sound (left channel) in the recording, each from -24 to +12 dB in 1 dB steps. The dry channel (right) stays the reference. Both are saved and read 0 dB until you change them, so reamp at 0 dB sounds as it did in v102.
- **Web editor.** The USB audio row has REAMP IN and OUT sliders when the pedal runs this firmware (editor protocol 18).

Checked by the host tests (pedal screen, store, editor protocol and USB audio) and the firmware build. Details: [USB-AUDIO.md](USB-AUDIO.md#reamp-mode-v110).

| Pedal | Firmware file |
|---|---|
| Donner Pocket X | `PocketX_1010.fwsc` |
| M-VAVE BlackBox | `BlackBox_1010.fwsc` |

## OpenPocket v109 · build 1009

When you assign a stomp action by holding a footswitch and pressing a block button, that press stays out of the double-tap sequence. The next tap plays the newly assigned action.

## Play live

- **Edit footswitch gestures on the pedal.** From PLAY, tap **HOME → FX → FX**. Turn PARA to select Left Double, Left Hold, Right Double or Right Hold. Press PUSH to edit, turn to choose an action and press again to apply. HOME backs out. Hold PUSH to save the assignments with the patch. The web editor can edit the same settings.
- **Double tap for the next patch.** In Stomp and Scene modes, an unset double tap on either footswitch goes to the next patch. Existing action assignments take precedence. Choose **Off** to disable a gesture on a particular patch. Patch mode keeps its normal per-press navigation. A switch assigned to momentary Whammy in Stomp mode follows press and release.
- **Restore blocks after overload.** When PLAY shows **SHED**, press **FX + PUSH** together to retry the paused blocks. You can also press PUSH from Global → Diagnostics. The load safeguard runs again if the patch still exceeds the available processing time.

## Sounds

- **Sixpence** joins BOOST / PREAMP with independent Volume and Gain. The shipped rail limits restore loud-input dynamics while keeping the existing EQ and tapers. In the BlackBox recordings, strongest-input compression at 440 Hz was within 0.20 dB of the physical reference across all 16 active control combinations. At Volume 50 and Gain 50, 220 Hz THD fell from 22.27% to 1.30% compared with the initial model.
- **Lowest Octave HQ** uses the evaluated low-note tracking layout for the octave-down voice. RANGE continues to set the upper note cutoff for that voice.

The [v107 Leveller, global EQ and limiter](SOUNDS-AND-CONTROLS.md#global-settings) are available across presets. See the [pedal controls guide](SOUNDS-AND-CONTROLS.md) and [installation and recovery guide](BUILDING.md).

| Pedal | Firmware file |
|---|---|
| Donner Pocket X | `PocketX_1009.fwsc` |
| M-VAVE BlackBox | `BlackBox_1009.fwsc` |

## OpenPocket v108 · build 1008

## Play live

- **Edit footswitch gestures on the pedal.** From PLAY, tap **HOME → FX → FX**. Turn PARA to select Left Double, Left Hold, Right Double or Right Hold. Press PUSH to edit, turn to choose an action and press again to apply. HOME backs out. Hold PUSH to save the assignments with the patch. The web editor can edit the same settings.
- **Double tap for the next patch.** In Stomp and Scene modes, an unset double tap on either footswitch goes to the next patch. Existing action assignments take precedence. Choose **Off** to disable a gesture on a particular patch. Patch mode keeps its normal per-press navigation. A switch assigned to momentary Whammy in Stomp mode follows press and release.
- **Restore blocks after overload.** When PLAY shows **SHED**, press **FX + PUSH** together to retry the paused blocks. You can also press PUSH from Global → Diagnostics. The load safeguard runs again if the patch still exceeds the available processing time.

## Sounds

- **Sixpence** joins BOOST / PREAMP with independent Volume and Gain. The shipped rail limits restore loud-input dynamics while keeping the existing EQ and tapers. In the BlackBox recordings, strongest-input compression at 440 Hz was within 0.20 dB of the physical reference across all 16 active control combinations. At Volume 50 and Gain 50, 220 Hz THD fell from 22.27% to 1.30% compared with the initial model.
- **Lowest Octave HQ** uses the evaluated low-note tracking layout for the octave-down voice. RANGE continues to set the upper note cutoff for that voice.

The [v107 Leveller, global EQ and limiter](SOUNDS-AND-CONTROLS.md#global-settings) are available across presets. See the [pedal controls guide](SOUNDS-AND-CONTROLS.md) and [installation and recovery guide](BUILDING.md).

| Pedal | Firmware file |
|---|---|
| Donner Pocket X | `PocketX_1008.fwsc` |
| M-VAVE BlackBox | `BlackBox_1008.fwsc` |

## What's new in v107 (build 1007)

- **LEVELLER** (Global settings, under LIMITER; also in the web editor's Global panel): OFF, or a target of 0, +3, +6, +9 or +12 dB over your guitar alone. After a preset, a scene or a change, it measures about 3 seconds of your playing, corrects the loudness the effects added or took away, and holds that correction until the next change. It never rides your dynamics. Each effect's LEVEL and VOLUME, the GAIN of EP BOOST and RANGE MASTER, ENHANCE's LOUDER, Valve Level and the patch volume stay yours, on top of the target. Details: [Sounds and controls](SOUNDS-AND-CONTROLS.md#leveller-v107). OFF (the default) leaves the sound exactly as it was.
- **Effect levels reviewed** ([report](https://github.com/daverage/yafx/blob/archive/pre-gold/docs/research/LEVEL-REVIEW-2026-12.md)). The bank synths (BANK ORGAN, STRINGS, CHOIR PAD, BRASS, PIPE ORGAN, SQ BRASS/BASS/FLUTE, the OCTAVE pads, ARCADE, HAMMOND) were 3 to 7.5 dB louder than your guitar at their default settings and now match it. ACOUSTIC SIM (+2 dB) and LO-FI RADIO (−1.8 dB) are corrected too. The factory synth presets' LEVEL went back to about 50; they sound as loud as before.
  Saved presets of your own that use a bank synth, ACOUSTIC SIM or LO-FI RADIO play at the corrected level: raise the patch volume if you had set it for the old one.
- **Load**: the bank synths and OCT FUZZ share their octave bank across both cores (bit for bit the same sound), and FUZZ FACE runs over the whole block.
- **Second core**: after an overload, it restarts by itself once the load has stayed under 70 % for 2 seconds (at most 20 times per power-on). A crash caused by a too-small stack on the second core is fixed.

v107 includes everything in [v106](#openpocket-v106), which was not published on its own: PITCH SHIFT, WHAMMY on the low-latency engine (SHIFT −12 to +12: older WHAMMY presets play half their old interval), the calibrated Range Master and cheaper bank synths.

## OpenPocket v106

- **PITCH SHIFT.** A new PITCH type moves the whole signal, chords included, from −12 to +12 semitones with FINE ±50 cents and MIX. It runs on a low-latency time-domain engine and adds about 14 ms of delay. It replaces POLY SHIFTER and DOWN TUNE. Saved presets with either type open as PITCH SHIFT with the same SHIFT, FINE and MIX.
- **WHAMMY on the same engine.** Chords stay whole and the attack is no longer delayed. SHIFT now covers −12 to +12 semitones (it was ±24), so 100 is +12. A saved WHAMMY preset keeps its stored SHIFT value, which now gives half the interval it gave before. Check it, and set SHIFT to 100 for an octave up. Factory preset 19 WHAMMY +12 is already set.
- Low notes in PITCH SHIFT and WHAMMY now stay in tune. In earlier test builds, the low E string drifted up to 143 cents flat at −12.
- **Range Master.** The calibrated Range Master replaces the Rangemaster and adds its own GAIN control. Saved Rangemaster presets open with GAIN at 50.
- **Bank synths use less processing.** CHOIR, PIPE ORGAN, BRASS and ARCADE use up to 29 % less, and the sound is bit-for-bit the same.
- Factory preset 20 is now **DROP D** (PITCH SHIFT −2 semitones at unity level). It was DETUNE.

## OpenPocket v105 

- **POLY OCTAVE 2 replaces POLY OCTAVE HQ.** The PITCH type that was POLY OCTAVE HQ now has the POLY OCTAVE 2 voicing (POG's +1 and -1, RANGE that keeps notes below the cutoff whole, OCT -2). Same five controls in the same places, so saved presets, scenes and the factory preset POLY OCTAVES keep their settings and change sound. RANGE shows its note up to C#6.
- The v104 id of POLY OCTAVE 2 is retired; a preset that holds it becomes the same type 4 on load.
- Load: this type now costs about 63 % on the BlackBox with every knob at 50 % (POLY OCTAVE HQ was 41 %).
- A Phase 90 model for the phaser (JFET history and coupling capacitors).

## OpenPocket v104 · build 1004

- **POLY OCTAVE 2** (PITCH). A polyphonic octave with the +1 and -1 voicing of POG OCTAVE HQ and no CHARACTER: **DRY, OCT -1, OCT +1, RANGE, OCT -2**. RANGE sets the highest note that gets an octave-down (1 is B1, 50 is C4, 100 is about C#6, 0 is no cut). A note below the cutoff sounds as it does with RANGE off, harmonics included, on single notes and in chords; a note above it is cut. A chord that holds one note below the cutoff keeps the octave of its other notes too. Load on the BlackBox with every knob at 50 %: 63 % (POG OCTAVE HQ 62 %, POLY OCTAVE HQ 41 %, idle 2 %).
- **POLY SHIFTER** now runs on a delay-line voice (the one WHAMMY uses) with a **WINDOW** control for the grain length: SHIFT and FINE glide, MIX 0 is the input unchanged, and the shifted voice is level-matched across the range.
- **Reamp** (editor: the **Reamp** switch in the USB audio row, once USB audio is on): turns the computer's playback into the pedal's input for testing. Not stored; off after a power cycle.

## OpenPocket v103 · build 1003

- **Momentary Whammy.** Enable WHAMMY in PITCH and assign **WHM** to either footswitch in STOMP mode (editor: **Sound → Footswitches → Whammy (momentary)**). SHIFT sets the interval underfoot, GLIDE the speed both ways: the press slides to SHIFT, holding sustains it, release glides back to unison. The assigned switch gives up its hold and double-tap actions in STOMP mode.
- **Modulation.** Bias Tremolo and the boost controls change smoothly, Script Phase 90's sweep is recalibrated, and a modulation MIX of zero is exactly unity.
- **Boosts and fuzz.** EP Boost starts at its DC operating point, Rangemaster oversampling is repaired, and Fuzz Face and Slow Swell are fixed.
- USB reamp now rejects interrupted takes.

## OpenPocket v102 · build 1002

- **USB reamp, for testing effects on the pedal itself.** With USB AUDIO on, the editor's `USB_AUDIO` command with reamp set makes the computer's playback the pedal's input. The recording then carries the effects sound on the left and the dry input as the pedal received it on the right, frame for frame. It is not stored: after a power cycle the pedal is normal again.
  - `node tools/research/usb_reamp.mjs DI.wav PREFIX` switches it on, plays the file, records wet and dry, and switches it off. `python3 tools/research/reamp/compare_render.py PREFIX` renders the dry channel through the host engine and compares it with the wet one (measured on a BlackBox: -66 dB).
  - Start the file with about 30 s of silence: the pedal learns the computer's clock ratio in its first ~20 s.
  - The dry channel differs from the file by about -11 dB (a timing wobble of about a frame, above 1 kHz). Use the dry channel, not the file, as the reference for what the effects received.
  - It costs no measurable DSP time.

[USB audio and reamp details](USB-AUDIO.md)

## OpenPocket v101 · build 1001

- **New SPECIAL FX type: ACOUSTIC SIM.** It makes an electric guitar sound like a miked steel-string acoustic. It works on chords, with no pitch tracking and no added latency.
  - **BLEND** goes from **PIEZO** (the bridge pickup's sound, no body) to **MIC** (the miked body, the default). Both ends play at about the same level.
  - **MODEL** picks the body: **DREAD**, **ORCH** or **JUMBO**. DREAD is fitted to piezo-to-microphone measurements of a real Yamaha dreadnought; ORCH and JUMBO are scaled from it.
  - **BODY** sets how much of the body's resonances and short wooden ring-out you hear: 50 as voiced, 0 none, 100 twice as much.
  - **TOP** sets the pick attack and the air. **LEVEL** is ±12 dB.
  - Inside, it takes out a single-coil pickup's own resonance and adds the presence an acoustic has; four bands sharpen the pick attack and let the treble die away sooner, as an acoustic's body does. All of it is filtering, nothing that distorts.
  - It is voiced for a single-coil pickup. Use it with the Valve off and a full-range output (PA, headphones or a recorder, not a guitar amp).
  - **Put PITCH before ACOUSTIC SIM.** An octave after it also shifts the body's resonances and its ring-out, and sounds synthetic and warbly.
  - It uses about 15 % of the pedal's DSP time.

[Pedal controls](SOUNDS-AND-CONTROLS.md) · [How ACOUSTIC SIM works](https://github.com/daverage/yafx/blob/archive/pre-gold/docs/ACOUSTIC_SIM.md)

## OpenPocket v100 · build 1000

- **Each preset keeps its footswitch mode.** Saving a preset now saves the mode it is in (PATCH, STOMP or SCENE), and loading it brings that mode back. Before, the mode was one setting for the whole pedal, and passing through a preset without scenes dropped SCENE mode for good, so a scene preset came back in PATCH mode. Presets saved before v100, and presets the editor writes from a file or the library, have no saved mode and keep the mode the pedal is in. A preset saved in SCENE mode whose scenes were turned off later loads in PATCH mode. The preset store's format is unchanged.
- **Double tap and hold in SCENE mode.** The footswitches' gestures now work in SCENE mode, as in STOMP mode. The scene still changes the moment you press. A **hold** (0.7 s) takes that scene change back, then runs its action. A **double tap** goes back to the scene you started on, then runs its action. You hear the other scene briefly while a gesture happens. A footswitch with no gesture set works as before. Pressing both footswitches still does not open the tuner in SCENE mode: use Hold HOME, or set a gesture to the tuner.
- **Editor:** in SCENE mode the footswitch panel shows each footswitch's Double tap and Hold, and hides the Press assignments, which SCENE mode does not use.
- **Build numbers:** the build is 900 + the version, so v100 is build 1000 (`PocketX_1000.fwsc`, `BlackBox_1000.fwsc`). The installer and the command-line flasher accept four-digit builds. An installer page left open from before needs a reload to install it.

[Pedal controls](SOUNDS-AND-CONTROLS.md) · [MIDI](MIDI.md)

## OpenPocket v99 · build 999

- **A new block layout.** DELAY and REVERB are gone; their two places are two new blocks, **DRIVE / FUZZ** and **FILTER**. The ten blocks are now NOISE GATE, BOOST / PREAMP, DYNAMICS (was COMPRESSOR), PITCH (was OCTAVE), SYNTH, FILTER, DRIVE / FUZZ, SPECIAL FX, EQUALIZER and MODULATION, plus VALVE INPUT outside the chain.
- **Seven effects moved, with the same sound** (bit for bit on the PC): FUZZ FACE (from BOOST), POLY OCT FUZZ (from SYNTH) and ACOUSTIC DRIVE (from SPECIAL FX) are DRIVE / FUZZ; FIXED WAH (from BOOST), ENVELOPE WAH and AUTO WAH (from SPECIAL FX) are FILTER; SQUARE SYNTH (from SPECIAL FX) is a SYNTH type.
- **Your presets are converted once**, on the pedal at the first boot and in the editor when you import an older file: the delay and reverb are dropped, the moved effects keep their settings, on/off and scene settings, and the new block goes next to where its effect was in the order. Footswitch assignments to DELAY and REVERB now switch DRIVE / FUZZ and FILTER.
- **Buttons and MIDI:** the DLY and REV buttons (and their lights) are DRIVE / FUZZ and FILTER. DELAY's and REVERB's MIDI numbers (CC 27 / 59 / 87-91, CC 28 / 60 / 92-96, toggles 15 and 16) now control DRIVE / FUZZ and FILTER.
- **Removed with the delay and reverb:** the global TAILS setting, MIDI clock sync (the MIDI page's CLOCK > DELAY row; clock and transport messages are now ignored) and the two-core wet lanes.
- **Retired effects purged:** the code of every retired synth, the six hidden SPECIAL FX types (PULSE, CHIP, CROSS, FORMANT, CROSS SAW, CROSS TRI) and the vendored Felucca synth engines. Their type numbers stay reserved, so a preset that used one loads with that block off.
- **26 factory presets, 26 for you.** Slots 01..26 are the factory sounds, one or two for each common use (clean and compressed, boosts, fuzz, wahs, modulation, octaves, synths, a slicer and a hum filter); slots 27..52 are blank (INIT 27..INIT 52) for your own presets. Presets you have saved stay where they are. Every factory preset's level is measured again without the reverb.
- **HAMMOND and BANK ORGAN hear one pick per note.** On a real guitar the pick detector fired again every 60 ms through a held note, so HAMMOND ticked and both organs restarted their percussion. HAMMOND's key click is also gone: a pick no longer adds a click.
- **SIGNATURE's RICHNESS and PUNCH work on a quiet input.** Both followed fixed thresholds that a quiet guitar never reached: on a re-amp at about -55 dBFS the pedal gave about 15 % of the RICHNESS colour and a fifth of the PUNCH lift. Both now hold their strength down to about -60 dBFS (PUNCH: +3.4 dB on the pick at -54 dBFS, was about +2), with under 0.7 dB of flutter on -80 dBFS hiss. **FOCUS** also pushes the mids now, like a Rangemaster (a broad +4 dB at 650 Hz at 100, on top of its bass cut and top-end lift): at 100 it is -7.7 dB at 80 Hz, +3.9 dB at 700 Hz and +4.8 dB at 8 kHz, and about 1 dB louder than before (use LEVEL). **RICHNESS** is now the traced Xotic EP Booster V2's JFET stage (RICHNESS turns its GAIN): mostly second harmonic (about -34 / -26 / -17 dB at 25 / 50 / 100), smoothed by the circuit's 3 kHz filter, with the circuit's one-sided clipping on hot picks. Measurements: [SIGNATURE.md](https://github.com/daverage/yafx/blob/archive/pre-gold/docs/SIGNATURE.md).
- **Smaller and lighter:** the firmware image is about 31 KB smaller, and 25 KB more of the fast RAM code window is free.

[Pedal controls](SOUNDS-AND-CONTROLS.md) · [MIDI](MIDI.md)

## OpenPocket v98 · build 998

- New pitch type POG OCTAVE HQ: a POG-inspired polyphonic octave with DRY, OCT -1, OCT +1, OCT +2 and CHARACTER. A finer 46-band bank keeps chords from warbling on the +1; CHARACTER adds the POG's organ-like colour. Details in [PEDALS.md](PEDALS.md#pog-octave-hq-pit-v98-a-pog-inspired-polyphonic-octave) and [research/POG-OCTAVE.md](https://github.com/daverage/yafx/blob/archive/pre-gold/docs/research/POG-OCTAVE.md).
- POLY OCTAVE HQ and POLY OCT FUZZ sound exactly as before.
- Delay and reverb run their filters at half rate by default; delay, reverb and the shimmer use less memory.
- The editor re-reads the pedal's controls when a type gains a parameter, even if the firmware version is unchanged.
- Code-review fixes: a two-core race in delay and reverb, lower load on several blocks.

[Pedal controls](SOUNDS-AND-CONTROLS.md)

## OpenPocket v97 · build 997

- Save two or three scenes per patch. Each scene recalls effect states, parameters, Valve settings and patch level. Delay and reverb tails carry over when TAILS is on.
- On the pedal, open Scenes from PLAY with HOME, FX, then PUSH. Set Scene Count to 2 for A/B switching, or 3 for A/B/C. Scene C stays saved when hidden. Hold CAB to cycle footswitch modes on a scene-enabled patch.
- The PLAY screen shows the active scene and patch level. The web editor puts scene selection above the signal chain and groups patch and footswitch controls beside the effect editor.
- Strings Octave and Choir Octave use the pad's existing octave voices. Octave Mix adjusts their level.
- Poly Shifter uses the Poly Octave HQ voices at exact octaves. Older patches using Drop Tune open with the pitch block bypassed.

[Pedal controls](SOUNDS-AND-CONTROLS.md)

## OpenPocket v96 (build 996)

In build 996 the synths are rebuilt so that none of them guesses which note you play. Each one is built straight from the guitar's own waveform, as SQUARE SYNTH and POLY OCTAVE HQ always were. They follow picks, bends, slides and mutes with no tracking delay, and the chord types play chords. POLY SHIFTER now works the same way, and a new DROP TUNE gives drop tuning on a standard-tuned guitar. The rest of v95 is kept.

## SYNTH block

| Type | What it is | Controls |
|---|---|---|
| BANK ORGAN | Drawbar organ (16′ 8′ 4′ 2⅔′ 2′) from POLY OCTAVE HQ's 26 bands. PERC restarts on each pick. Pair it with MOD ROTARY. | REGISTER (JAZZ, FULL, GOSPEL, CHURCH), PERC, SUSTAIN, TONE, LEVEL |
| STRINGS | Bowed pad with an ensemble chorus | TONE, ATTACK, RELEASE, CHORUS, LEVEL |
| CHOIR PAD | The string pad through three vowel formants | VOWEL (AH OH OO EH EE), ATTACK, RELEASE, CHORUS, LEVEL |
| BRASS | Brass section: the filter opens on the pick, then settles | TONE, BITE, RELEASE, WIDTH, LEVEL |
| PIPE ORGAN | Stops from 16′ to 1′ | STOPS (FLUTES, DIAPASON, FULL, MIXTURE), SWELL, RELEASE, TONE, LEVEL |
| SQ BRASS, SQ BASS, SQ FLUTE | SQUARE SYNTH's own square and sub, shaped into a brass lead, a bass or a flute. SQ FLUTE's breath is on ENVELOPE, so ENVELOPE 0 gives a clean note. | CUTOFF, RESONANCE, ENVELOPE, SUB, LEVEL |
| POLY OCT FUZZ | Unchanged | DOWN, UP, FUZZ, TONE, LEVEL |

The chord types process every harmonic of every string, so a chord sounds rich rather than like a clean synth. On a BlackBox one chord pad takes about half of the DSP, BANK ORGAN about a third, and the SQ voices under a tenth.

**Retired:**
- **SYNTH:** ANALOG, ARCADE, ARCADE SPLIT, INSTRUMENT, ENSEMBLE and CHOIR (the note-tracking synths, which missed notes and jumped octaves on a normal pickup).
- **SFX:** CROSS OSC and SQUARE SYNTH HQ.

A preset that uses a retired type loads with that block off, and its settings are kept. The factory synth presets 19–30 now use the new types: SQUARE LEAD, JAZZ ORGAN, STRING PAD, CHOIR AAH, BRASS SECTION, PIPE ORGAN, FULL ORGAN, CHOIR OOH, SQ FLUTE, SQ BASS, SQ BRASS and POLY FUZZ.

## OCTAVE block

- **POLY SHIFTER** now runs on POLY OCTAVE HQ's filter bank, replacing the phase vocoder. Every partial of every string moves by the interval, so chords stay clean. On a low E chord about 60 % of the output lands on the right notes, against about 8 % before.
  - Latency is a few milliseconds instead of 17.
  - Same controls as before: SHIFT −12 to +12 semitones, FINE, MIX and ATTACK.
  - The shifted voice stops near 5 kHz.
  - To tune the whole guitar down, use SHIFT −1 (E♭ standard) or −2 (D standard) at MIX 100.
- **DROP TUNE** (new) moves only the low E string's notes down, so you can play drop-D riffs on a standard-tuned guitar with the same fingering.
  - DROP sets 1–5 semitones (2 = drop D).
  - RANGE sets the highest fret counted as the low string (default 3).
  - MIX defaults to 100.
  - Limits: one pickup mixes the strings, so only notes under about A2 can be recognised as the low string. Harmonics shared with other strings move with the low note.

Preset files to load in the editor: `docs/presets/synth-showcase.json` (the synths) and `docs/presets/tunings.json` (E♭, D and C standard, drop D and drop C♯).

## Memory

Retiring the phase vocoder and the old note tracker frees about 29 KB of DSP memory and 3 KB of low RAM. The firmware is about 10 KB smaller.

## Preserved features

Build 996 keeps v95's noise suppressor, patch volume, SIGNATURE, the Fuzz Face and Rangemaster optimisations, Valve and the global settings.

Install from the [web installer](https://daverage.github.io/yafx/) and select **v96 · build 996**. The packages are `PocketX_996.fwsc` and `BlackBox_996.fwsc`.

## OpenPocket v95 (build 995)

Build 995 brings the device-tested noise suppression and independent patch volume into the published v94 firmware, fixes the editor slider fill for Patch volume and Valve controls, and adds CROSS OSC as an experimental SFX.

## Noise suppression and patch balance

- The GATE block now offers **NOISE GATE** and **NOISE SUPPRESSOR**. The suppressor combines threshold and release with mains HUM reduction and per-preset HUSH.
- The old EQ HUM FILTER and global Smart Gate Hush are migrated into the new suppressor settings when presets are loaded. Existing preset data and global settings are preserved by the store migration.
- **Patch volume** is now independent of the gate and other effects. It ranges from −15 to +15 dB in 0.3 dB steps, and can be edited on the pedal or in the browser editor.

## Experimental SFX

**CROSS OSC** tracks the input note using the existing method and shapes a synthesized voice. Its WAVE control offers square, pulse, triangle, saw, brass, string and flute modes. This is an experiment; it does not replace the existing synth instruments or trackers.

The editor now paints the orange slider fill from the current value when Patch volume and Valve controls are rendered.

## Preserved features

Build 995 retains v94's stronger SIGNATURE settings and the shared Fuzz Face / Rangemaster exponential lookup and RAM placement optimizations. Valve, boosts, Fuzz Face, global settings, and synth tracking remain available.

Install from the [web installer](https://daverage.github.io/yafx/) and select **v95 · build 995**. Packages are `PocketX_995.fwsc` and `BlackBox_995.fwsc`.

## OpenPocket v94 (build 994)

Build 994 makes SIGNATURE's FOCUS, RICHNESS and PUNCH controls more pronounced on Donner Pocket X and M-VAVE BlackBox. It retains SIGNATURE from [v93](https://github.com/daverage/yafx/blob/archive/pre-gold/docs/WHATS-NEW-v93.md), the boost performance improvements, and independent Valve output Level.

## Wider SIGNATURE ranges

- **FOCUS** now reaches a −8 dB low shelf at 230 Hz and a +4.8 dB high shelf at 2.8 kHz, up from −5 / +2.4 dB. The shelf frequencies stay the same.
- **RICHNESS** adds three times the second-harmonic coloration. It keeps the same bounded shape, filtering and input-level dependence; quiet notes remain cleaner than strong notes.
- **PUNCH** has three times the gain coefficient and a 70 ms slow envelope instead of 45 ms. Picks receive a stronger, longer lift, returning to unity on sustain.
- **BODY** and **LEVEL** retain their ranges. BODY 50 is neutral; BODY 0 cuts the low mids by 4 dB. LEVEL 50 is 0 dB.

The default control values remain BODY 60, FOCUS 55, RICHNESS 25, PUNCH 30 and LEVEL 50 (0 dB). Existing presets retain their values and will sound stronger after updating; lower FOCUS, RICHNESS or PUNCH if needed. No preset format change is required.

## Measured response

These software measurements use the firmware's DSP and math library at 44.1 kHz, with a 440 Hz sine at 0.12 peak (−18.4 dBFS). All other controls are 0, and LEVEL is 50. BODY 0 therefore includes its low-mid cut. Punch is measured after a sudden note onset, relative to PUNCH 0.

| Control setting | 0 | 25 | 50 | 100 |
| --- | ---: | ---: | ---: | ---: |
| RICHNESS: second harmonic / fundamental | ≈0% | 1.85% | 3.70% | 7.40% |
| PUNCH: peak extra gain | 0 dB | +1.49 dB | +2.75 dB | +4.84 dB |

Pedal DSP load and listening tests still need hardware measurement. This change adjusts coefficients and retains the existing per-sample processing structure.

## Install

Open the [web installer](https://daverage.github.io/yafx/) in desktop Chrome or Edge and check **v94 · build 994** under Available firmware. Back up your presets with the editor, connect the powered pedal over USB and click **Install**. Keep power and USB connected until the installer verifies **PocketX_994** or **BlackBox_994** after restart.

Packages are `PocketX_994.fwsc` for Donner Pocket X and `BlackBox_994.fwsc` for M-VAVE BlackBox.

[Build and installation guide](BUILDING.md) · [SIGNATURE model guide](PEDALS.md#signature-bst) · [Preset editor](https://daverage.github.io/yafx/editor.html)

## OpenPocket v93 (build 993)

Build 993 adds **SIGNATURE** to PRE / BOOST on Donner Pocket X and M-VAVE BlackBox. It also includes the lower-cost Fuzz Face and Rangemaster processing and independent Valve output Level introduced in [v89](https://github.com/daverage/yafx/blob/archive/pre-gold/docs/WHATS-NEW-v89.md).

## SIGNATURE boost

- **BODY** shapes the low mids around 350 Hz.
- **FOCUS** tightens the bass and adds high-frequency definition.
- **RICHNESS** adds restrained, JFET-inspired second-harmonic coloration.
- **PUNCH** lifts the pick attack and returns to unity gain on sustain.
- **LEVEL** adjusts output from −12 to +12 dB independently of the coloration.

The default voicing is BODY 60, FOCUS 55, RICHNESS 25, PUNCH 30, and LEVEL 0 dB. Select SIGNATURE in PRE / BOOST on the pedal or in the editor. Valve remains independently switchable before PRE / BOOST, with its own Drive and Level controls.

The host-based DSP estimate for SIGNATURE is 5.9%. The under-5% target still needs measurement on BlackBox hardware. See the [model controls and design](PEDALS.md#signature-bst).

## Install

Open the [web installer](https://daverage.github.io/yafx/) in desktop Chrome or Edge. The normal installer now offers **v93 · build 993**, without a test-channel link. Connect the powered pedal over USB, click **Install**, and keep power and USB connected until the installer verifies **PocketX_993** or **BlackBox_993** after restart.

Packages are `PocketX_993.fwsc` for Donner Pocket X and `BlackBox_993.fwsc` for M-VAVE BlackBox. Back up your presets with the editor before updating.

## Verification

Both published model packages match their manifest sizes and SHA-256 checksums. The firmware builds successfully, and SIGNATURE DSP and editor checks pass. The host suite completes with the same two poly-octave sweep warnings and seven delay-tail flags as v89. Optional browser checks require Playwright; hardware DSP measurements remain pending.

[Build and installation guide](BUILDING.md) · [Pedal controls](SOUNDS-AND-CONTROLS.md) · [Preset editor](https://daverage.github.io/yafx/editor.html)

## OpenPocket v89 (build 989)

Build 989 reduces Fuzz Face DSP load, shares the transistor lookup table with Rangemaster, and adds independent Valve output Level to the public firmware. It supports Donner Pocket X and M-VAVE BlackBox.

## Boost DSP load

Fuzz Face and Rangemaster look up the transistor junction curves while their circuit solvers continue to update pickup and capacitor states from the input. Fuzz Face retains 2× oversampling, germanium and silicon settings, bias, and guitar-volume cleanup. Rangemaster retains PICKUP and BODY.

The table compares median total DSP load in the pre-release tests on one BlackBox running on one core. Settings were matched within each comparison. The readings used live input without a fixed playback signal.

| Setup | Before | With lookup table |
| --- | ---: | ---: |
| Fuzz Face alone, high-FUZZ silicon patch | 49% | 39% |
| Same Fuzz Face patch with Valve | 56% | 49% |
| Rangemaster alone, all controls at 50 | 14% | 13% |

The isolated Rangemaster block profiler read 11% with both builds, so its measured gain on the pedal was small. All effects off read 2%.

## Valve output Level

Set **Level** from −12 to +12 dB in 0.5 dB steps while keeping the same Drive. Tap **FX** from the Valve Drive page, then turn **PARA** to set Level. On a connected pedal, the preset editor shows the Level control under **Sound → Valve**. Older presets load at 0 dB Level.

## Install

Open the [web installer](https://daverage.github.io/yafx/) in desktop Chrome or Edge. Connect the powered pedal over USB and check that **Available firmware** shows **v89 · build 989**. Keep USB and power connected until the installer verifies the restart. The package names are `PocketX_989.fwsc` for Donner Pocket X and `BlackBox_989.fwsc` for M-VAVE BlackBox.

[Build and installation guide](BUILDING.md) · [Pedal controls](SOUNDS-AND-CONTROLS.md) · [Preset editor](https://daverage.github.io/yafx/editor.html)

## OpenPocket v81 (build 981)

Build 981 adds a per-preset Valve input stage, Valve footswitch assignments, and a Global settings menu on the pedal. It runs on the Donner Pocket X and M-VAVE BlackBox.

## Valve input stage

- Valve models a single 12AX7 stage ahead of the reorderable effects. It can run alongside any COMP model.
- **Drive** adds 0 to +24 dB inside the model. Automatic output compensation keeps the level closer to the bypassed signal. The default is off at +12 dB.
- Saved presets that used **COMP → VALVE** retain their Valve on/off state and Drive. Existing COMP footswitch assignments and gestures on those presets follow Valve to its new location. COMP opens as SQUASH, switched off, so you can choose a compressor when you want one.
- On the pedal, tap **FX** until **VALVE INPUT** appears. Turn **PARA** for Drive and press it to switch Valve on or off. Hold **PARA** to open SAVE and press it again to confirm.

### Valve Level in current source builds

Current source builds add independent **Level** after the valve stage, from −12 to +12 dB in 0.5 dB steps. Tap **FX** again from Drive to select Level and turn **PARA** to adjust it. Older presets load at 0 dB Level. In the editor, the Level slider appears when the connected firmware supports it (editor protocol 11 or later). Use `make package` and `make serve` to try a local firmware build, or `make sim` to try the controls and audio without a pedal.

## Footswitches and the editor

- Hold **CAB** to enter **STOMP** mode. Hold either footswitch and tap **FX** until **VLV** appears in its assignment. Save the preset to keep the assignment.
- Expand **Valve** in the editor’s **Sound** tab for on/off and Drive. Expand **Footswitches** to choose press, double-tap and hold actions. Valve is available for all three, and an assigned Valve switch shows its state in **Stage** view.

## Global settings on the pedal

Hold **HOME** for the tuner, release it, then hold it again to open **GLOBAL**. Turn **PARA** to select a row, press to edit, turn to adjust, and press again to confirm.

- **Output EQ** opens all five bands (80 Hz, 250 Hz, 1 kHz, 3.5 kHz and 9 kHz), with ±12 dB in half-dB steps.
- The main list includes **Input High-Pass**, **Smart Gate Hush**, **Limiter**, **Tails**, **Tuner Lights** and **Button Lights**. Smart Gate Hush works when the active preset uses Smart Gate.
- Changes apply live across presets. Press **HOME** from EQ to go back, then press **HOME** from the main list to save and exit. **Diagnostics** is the last item in Global. Adjust **reference A** by turning PARA in the tuner, and hold **FX** for MIDI and USB audio settings.

The web editor’s **Global** panel edits the same settings. The simulator supports the new screens and applies Global audio settings while playing a loop, file or audio input.

## Install or try it

Use the [browser installer](index.html) in desktop Chrome or Edge. Connect your powered pedal with a USB data cable, allow MIDI access, and click **Install** when the page shows **v81 · build 981**. Wait for the pedal to restart and the installer to report **PocketX_981** or **BlackBox_981**. For local builds, use `make package` followed by `make serve`. [Build and installation guide](BUILDING.md)

Run `make sim` to try the controls and audio on your computer. [Simulator guide](SIMULATOR.md)

## What's new in OpenPocket v76: boosts and fuzz you can play, acoustic tools, a better tuner

Changes since v73. What is measured on a pedal and what is only measured on the host is stated for each item; the pending hardware checks are at the end.

## A new BST (PRE / BOOST) block

Ten blocks now. BST sits right after the gate and holds the boosts:

- **RANGEMASTER, EP BOOST, MAXIMIZER** moved here from SPECIAL FX; saved presets are converted when read.
- **FIXED WAH** is new: a Vox-style wah parked at one position. Its Q follows published measurements of Vox-style wahs (not a V847 itself).
- **ENHANCE** moved here too (BETTER and a LOUDER 0 to +12 dB boost).
- **FUZZ FACE** is new: the Dallas Arbiter circuit solved sample by sample (two transistors, the feedback resistor, the pickup loading), germanium or silicon. It cleans up when you turn the guitar's volume down, which a clipper cannot do. Controls FUZZ, VOLUME, PICKUP, BIAS, TRANSISTOR. The germanium values were fitted to the published bias, not measured on a unit. On a BlackBox it takes about 30 to 40 % of the DSP time (read with no guitar plugged in, so it may be higher while playing).
- **ACOUSTIC PRE** is new, for a piezo pickup into a PA or a recorder: LOW CUT, DEQUACK (a quack dip, a treble shelf and an extra dip on the pick attack only), BODY, a feedback NOTCH, LEVEL.

BST can sit on a footswitch in STOMP mode and is reached with the FX button.

## SPECIAL FX: ACOUSTIC DRIVE

A drive voiced for a piezo: it takes the bass and fizz off before a soft clipper, runs the clipper at twice the sample rate (aliasing measured at -77 dB, against -38 dB without), and blends the dry guitar back, delay-aligned so the blend does not comb. DRIVE, BLEND, PIEZO, TONE, LEVEL.

The acoustic settings are starting points from the research (docs/research/ACOUSTIC-BOOSTS-RESEARCH.md), not tuned on a real piezo.

## Pitch and tuning

- **POLY SHIFTER** (OCTAVE block): a phase-vocoder shifter for chords. About 26 % of the DSP time on a BlackBox, 17 ms of delay.
- **A new tuner**: 25 Hz to 1.5 kHz (a 5-string bass's low B is 31 Hz), with a phase refinement that removes the small error a string's inharmonic partials cause; the A reference is on the knob. Lights: blink, needle or strobe, or off. Tested on synthetic strings only.
- **HUM FILTER** (EQ block): a true notch at 50 Hz, 60 Hz or AUTO.

## Staying inside the DSP budget

- **Load shedding**: when four or more blocks run over 85 %, the heaviest is switched off, up to three, then BYPASS. The screen says SHED; the editor shows the tile hatched with a Bring back button. Working on a BlackBox.
- **Tails**: a delay or reverb you switch off plays out (3 s and 6 s), if the TAILS setting is on.

## Global settings, gestures, editor

- **Global settings** (outside the presets): input high-pass, output EQ, limiter, TAILS, smart-gate HUSH, tuner lights.
- **Footswitch gestures** in STOMP mode: double tap and hold on each switch, per preset (blocks, BYPASS, tuner, next / previous preset, STOMP / PATCH).
- **Web editor** (protocol 9): a Stage view for a phone or tablet, the Global panel, a Footswitches row.
- **New factory bank**: 52 presets. The "RETIRED TYPE" messages are gone.
- **Levels**: every effect type now sits within about 1 dB of the plain guitar at noon settings. The synths are 6 to 17 dB quieter than before at the same knobs; raise their LEVEL if a pad should sit above the guitar.

## Before you update

- **The first save** on this firmware converts the preset store to format 7, which older firmware cannot read. Export your presets from the editor first.
- Update with the web installer or `node tools/op.mjs flash --dry-run` first; see the [recovery guide](RESCUE.md) if a pedal loops.

## Not yet checked on a pedal

The tuner with a real guitar and bass, the footswitch gestures and the tuner lights by hand, the Global panel by ear, the Stage view on a phone, a preset save (format 7), listening to FIXED WAH, POLY SHIFTER, FUZZ FACE and the two acoustic effects, and the DSP load of ACOUSTIC PRE and DRIVE. Everything above passes the host tests (`make test`).

## What's new in OpenPocket v49: a clean HQ octave, a new note tracker

The details and every measurement are in [NOTE-TRACKING.md](https://github.com/daverage/yafx/blob/archive/pre-gold/docs/archive/NOTE-TRACKING.md).

## The HQ octave without the gargle, at half the DSP

POLY OCTAVE HQ, STRINGS HQ, CHOIR HQ, ORGAN HQ, CHURCH ORGAN HQ and POLY OCT FUZZ share a new band bank: 29 bands from 60 Hz to 2 kHz, running at a quarter of the rate.

- **What was wrong:** v48's bands were wider than a guitar note's harmonic spacing above a few hundred Hz. Doubling several partials together made the octave gargle, warble and drop out.
- **Single notes:** now come out much cleaner. On the host, 91% of the octave's energy lands where it should, against 85%; at 440 Hz it's 99.7% against 93%.
- **Octave down:** chords and repicks are more even.
- **DSP:** the cost roughly halves. On the pedal, STRINGS HQ dropped from 59% to 34% of a core and POLY OCT FUZZ from 70% to 35%.
- **Levels:** the octave voices stay within about 1 dB of v48.

## Trumpet and cello follow your playing

TRUMPET, TRUMPET MODEL, CELLO and CELLO SECTION now find notes with a new tracker built on the same band bank. It pairs harmonic analysis with a check on the waveform itself for the low strings.

| Notes right | v48 | v49 |
| --- | ---: | ---: |
| GuitarSet solo takes (real guitar pickup, annotated) | 68% | 85% |
| Your M-VAVE recording | 54% | 78% |
| Your low-string riffs | 44% | 84% |

Half the notes reach the right pitch within about 8 ms of the pick, and 90% within about 41 ms. v48 needed 16 ms and 79 ms. One note at a time, as before. On the pedal the voices use 27–40% of a core.

## The cello answers sooner

CELLO's bow now starts faster, and the string is already moving when the bow catches it. CELLO SECTION skips most of each recording's slow bow-in. The first sound now comes 10–54 ms after the pick for CELLO, against 43–227 ms before, and 25–39 ms for CELLO SECTION, against 37–61 ms. The bowed note still swells to full level over a few hundred ms.

## Louder HQ octaves, a brighter trumpet

- **POLY OCTAVE HQ:** its octave voices were about 10 dB (up) and 3 dB (down) under the dry guitar, as they had been in v48. They now match the standard POLY OCTAVE.
- **TRUMPET:** now plays its loud (fortissimo) recordings for everything but the gentlest picks. The soft recordings are close to pure tones, which made it sound like a flute. TONE is fully open from the middle up.

## HQ synths that track, a steady 2'

- **BASS SYNTH HQ, PWM SYNTH HQ and SQUARE SYNTH HQ** now follow the new tracker. On the owner's low-string riffs, 84% of notes are right, against 61% with their old tracker. They use about 21% of a core, against about 10%. The standard BASS SYNTH, PWM SYNTH and SQUARE SYNTH stay the light options.
- **CHURCH ORGAN HQ's 2'** no longer warbles: it comes from the band bank, as the 4' and 16' do.

## Steadier under chords

- **Accidental chords:** a second note under TRUMPET, CELLO SECTION or the HQ synths makes them jump about 40% less (measured on GuitarSet's comping takes).
- **BASS SYNTH HQ:** its lower sub no longer drops below 35 Hz, where a low E's would be 20.6 Hz.

## No squeak on the cello's attack

A low note could speak for a moment on one of its high partials before its fundamental settled, which the bowed CELLO played as a squeak. The tracker now waits 7 ms before a high candidate may start a note, and lets the fundamental take over at once when it arrives.

## The octave bank rests when its voices are off

STRINGS HQ, CHOIR HQ, the HQ organs, POLY OCT FUZZ and the HQ PITCH octaves ran their band bank even with every octave level at zero. It now stops 64 samples after the last voice reaches zero and clears its state. A voice turned back up starts from silence and builds up with the bands over 10–17 ms, so it fades in instead of stepping in on stale filter state. On the pedal (BlackBox, AMP and CAB off), STRINGS HQ with OCT at 0 uses 14% of a core instead of 34%.

## A new TRUMPET

TRUMPET sounded more like a flute. Its VSCO recordings had about half a real trumpet's brightness. v49 rebuilds it from the University of Iowa's non-vibrato trumpet recordings (mf and ff, sounding E3, C4 and C5):

- **The attack is the recording.** Each note keeps its recorded attack, up to 20 ms past where the attack ends.
- **The sustain is synthesised.** Up to 64 harmonics are fitted to the recording just before the splice, so the 20 ms crossfade meets the same waveform. Their levels come from the recording's steady part. The result is one loop of a whole number of cycles, within 1 cent of the recording's pitch.

The existing sample player plays it, so TRUMPET still uses 20% of a core. The held tone's brightness is within 4% of the recordings' (1,290–1,490 Hz). The old trumpet's was 830–920 Hz. The trumpet data shrank from 95,057 to 24,628 bytes, so the firmware image is 70 KB smaller. Picks below a quarter strength use the mf take. That is 14–31% of the picks in the owner's recordings, mostly light or legato ones; normal picks use ff. Pick to trigger is 10–19 ms and trigger to sound 4–5 ms (host, plucked DI).

## TRUMPET MODEL plays above the 9th fret

The owner found that TRUMPET MODEL did not play past the 9th fret of the G string. The tracker had the right pitch on every fret; the brass model itself stopped oscillating. Above sounding C5 its lip needed more blowing pressure than expression gave, and above G♯5 it fell silent even at full expression (plucked level −19 dB at fret 8, −45 dB at fret 12, −62 dB at fret 15). As for a player, the blowing pressure now rises 1.5 times an octave above sounding E4 (`PXA_BR_P0`, `PXA_BR_PUP`), with the extra level taken back out. The pitch table was re-solved (`acoustic_test --calibrate`). Plucked notes from the open G string to fret 15 now come out at −19.5 to −20.5 dB and in tune. The voice's level against BRASS was matched again.

## Also in v49

STOMP mode and the four acoustic types from v48 are included (see [WHATS-NEW-v48.md](https://github.com/daverage/yafx/blob/archive/pre-gold/docs/WHATS-NEW-v48.md)).

## What's new in OpenPocket v48: STOMP mode, trumpet and cello played from the guitar

## STOMP mode: footswitches that switch effects

**Hold CAB** (0.8 s) to change between PATCH mode (the footswitches change presets, as before) and STOMP mode. In STOMP
mode each footswitch switches what the preset assigns it: a block on or off, or **BYPASS** (the dry guitar with the DSP
off; the footer turns red). Both footswitches together still open the tuner. Presets do not change in STOMP mode: hold
CAB again to go back to PATCH.

To assign a footswitch: in STOMP mode, hold it and press a block button (MOD, AMP, CAB, DLY, REV), or press FX to step
through DRV, SFX, SYN, PIT, CMP, GT, EQ, BYPASS and nothing. The footer on PLAY shows both (`STOMP   L: DRV   R: BYP`).
The assignment belongs to the preset: hold PUSH to save it with the preset. STOMP mode itself is kept in the flash with
the next save (switching modes never writes the flash, so it never mutes the sound). The web editor's protocol can read
and set both (`FOOTSWITCH`, protocol 5: [EDITOR-PROTOCOL.md](EDITOR-PROTOCOL.md)); the editor page has no control for it
yet.

A short CAB press still opens the CAB page, now at its release (as PUSH, HOME and FX do), since it can be held.

## Trumpet and cello played from the guitar

Four new SYN types play an instrument from your guitar instead of reshaping the guitar's sound. The pedal follows the
note you play (one note at a time), with its bends, slides and slurs, and turns your pick strength and the string's
level into the instrument's dynamics. The research, the host prototype and its measurements are in
[REALISTIC-INSTRUMENT-SYNTHESIS.md](https://github.com/daverage/yafx/blob/archive/pre-gold/docs/research/REALISTIC-INSTRUMENT-SYNTHESIS.md) and
[REALISTIC-INSTRUMENT-PROTOTYPE.md](https://github.com/daverage/yafx/blob/archive/pre-gold/docs/research/REALISTIC-INSTRUMENT-PROTOTYPE.md).

| Type | What it is | Register at OCTAVE 0 |
| --- | --- | --- |
| TRUMPET | recorded trumpet (VSCO 2 CE, CC0), soft and loud, 3 roots | an octave above the guitar |
| TRUMPET MODEL | physical model of lips and a brass bore (after STK Brass) | an octave above the guitar |
| CELLO | physical model of a bowed string and a cello body (after STK Bowed) | the guitar's pitch |
| CELLO SECTION | recorded cello section (VSCO 2 CE, CC0), soft and loud, 3 roots | the guitar's pitch |

Settings: OCTAVE (−1 / 0 / +1), then TONE or BRIGHT or BOW, DYNAMICS or VIBRATO, RELEASE, and DRY (clean guitar mixed in).
The full list is in [SOUNDS-AND-CONTROLS.md](SOUNDS-AND-CONTROLS.md).

## How it follows the guitar

- **The note** comes from the HQ tracker that BASS SYNTH HQ uses, run twice: on its own low band, and on 200 Hz to
  1 kHz for notes above about 300 Hz, where the low band's filters bury the note. On the host, the bundled lead loop
  came out 26 of 27 notes right against its transcription (the miss is a note that overlaps the one before).
- **A new pick** is heard in the attack's click, so a softer repick of a ringing string still starts a new note.
- **Latency:** the instrument starts once the pitch is locked, about 30 to 60 ms after the pick on the host (longer on
  the low E). Use DRY to keep the guitar's own attack under it.
- **Chords** are not followed: play single notes.

## What it costs

- Flash: 152 KB of samples (8-bit mu-law; trumpet at 22.05 kHz, cello section at 11.025 kHz).
- RAM: none added. The voices share the SYN block's existing buffers.
- DSP time has not yet been measured on the pedal. PING and the DSP load page show it. If a preset with one of these
  types and a heavy amp runs out of time, turn other blocks off.
- The Bluetooth test image has no room for the samples: there, TRUMPET and CELLO SECTION play the models.

Presets, other sounds and their indices are unchanged. The new types come after POLY OCT FUZZ.
