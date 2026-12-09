# OpenPocket v110 · build 1010

- **Reamp is on the pedal.** Hold FX for 0.8 s to open the MIDI page. New rows: **REAMP** (on or off, live, never saved, needs USB AUDIO on), **REAMP IN** and **REAMP OUT**. PLAY's status shows `RMP` while reamp is on.
- **Levels to balance a reamp.** REAMP IN sets the playback's level into the input and REAMP OUT sets the effects sound (left channel) in the recording, each from -24 to +12 dB in 1 dB steps. The dry channel (right) stays the reference. Both are saved and read 0 dB until you change them, so reamp at 0 dB sounds as it did in v102.
- **Web editor.** The USB audio row has REAMP IN and OUT sliders when the pedal runs this firmware (editor protocol 18).

Checked by the host tests (pedal screen, store, editor protocol and USB audio) and the firmware build. Details: [USB-AUDIO.md](USB-AUDIO.md#reamp-mode-v110).

| Pedal | Firmware file |
|---|---|
| Donner Pocket X | `PocketX_1010.fwsc` |
| M-VAVE BlackBox | `BlackBox_1010.fwsc` |
