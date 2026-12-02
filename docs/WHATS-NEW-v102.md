# OpenPocket v102 · build 1002

- **USB reamp, for testing effects on the pedal itself.** With USB AUDIO on, the editor's `USB_AUDIO` command with reamp set makes the computer's playback the pedal's input. The recording then carries the effects sound on the left and the dry input as the pedal received it on the right, frame for frame. It is not stored: after a power cycle the pedal is normal again.
  - `node tools/research/usb_reamp.mjs DI.wav PREFIX` switches it on, plays the file, records wet and dry, and switches it off. `python3 tools/research/reamp/compare_render.py PREFIX` renders the dry channel through the host engine and compares it with the wet one (measured on a BlackBox: -66 dB).
  - Start the file with about 30 s of silence: the pedal learns the computer's clock ratio in its first ~20 s.
  - The dry channel differs from the file by about -11 dB (a timing wobble of about a frame, above 1 kHz). Use the dry channel, not the file, as the reference for what the effects received.
  - It costs no measurable DSP time.

[USB audio and reamp details](USB-AUDIO.md)
