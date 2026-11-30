# OpenPocket v99 (not released yet)

- **A new block layout.** DELAY and REVERB are gone; their two places are two new blocks, **DRIVE / FUZZ** and **FILTER**. The ten blocks are now NOISE GATE, BOOST / PREAMP, DYNAMICS (was COMPRESSOR), PITCH (was OCTAVE), SYNTH, FILTER, DRIVE / FUZZ, SPECIAL FX, EQUALIZER and MODULATION, plus VALVE INPUT outside the chain.
- **Seven effects moved, with the same sound** (bit for bit on the PC): FUZZ FACE (from BOOST), POLY OCT FUZZ (from SYNTH) and ACOUSTIC DRIVE (from SPECIAL FX) are DRIVE / FUZZ; FIXED WAH (from BOOST), ENVELOPE WAH and AUTO WAH (from SPECIAL FX) are FILTER; SQUARE SYNTH (from SPECIAL FX) is a SYNTH type.
- **Your presets are converted once**, on the pedal at the first boot and in the editor when you import an older file: the delay and reverb are dropped, the moved effects keep their settings, on/off and scene settings, and the new block goes next to where its effect was in the order. Footswitch assignments to DELAY and REVERB now switch DRIVE / FUZZ and FILTER.
- **Buttons and MIDI:** the DLY and REV buttons (and their lights) are DRIVE / FUZZ and FILTER. DELAY's and REVERB's MIDI numbers (CC 27 / 59 / 87-91, CC 28 / 60 / 92-96, toggles 15 and 16) now control DRIVE / FUZZ and FILTER.
- **Removed with the delay and reverb:** the global TAILS setting, MIDI clock sync (the MIDI page's CLOCK > DELAY row; clock and transport messages are now ignored) and the two-core wet lanes.
- **Retired effects purged:** the code of every retired synth, the six hidden SPECIAL FX types (PULSE, CHIP, CROSS, FORMANT, CROSS SAW, CROSS TRI) and the vendored Felucca synth engines. Their type numbers stay reserved, so a preset that used one loads with that block off.
- **26 factory presets, 26 for you.** Slots 01..26 are the factory sounds, one or two for each common use (clean and compressed, boosts, fuzz, wahs, modulation, octaves, synths, a slicer and a hum filter); slots 27..52 are blank (INIT 27..INIT 52) for your own presets. Presets you have saved stay where they are. Every factory preset's level is measured again without the reverb.
- **HAMMOND and BANK ORGAN hear one pick per note.** On a real guitar the pick detector fired again every 60 ms through a held note, so HAMMOND ticked and both organs restarted their percussion. HAMMOND's key click is also gone: a pick no longer adds a click.
- **Smaller and lighter:** the firmware image is about 31 KB smaller, and 25 KB more of the fast RAM code window is free.

[Pedal controls](SOUNDS-AND-CONTROLS.md) · [MIDI](MIDI.md)
