# OpenPocket v101 · build 1001

- **New SPECIAL FX type: ACOUSTIC SIM.** It makes an electric guitar sound like a miked steel-string acoustic. It works on chords, with no pitch tracking and no added latency.
  - **BLEND** goes from **PIEZO** (the bridge pickup's sound, no body) to **MIC** (the miked body, the default). Both ends play at about the same level.
  - **MODEL** picks the body: **DREAD**, **ORCH** or **JUMBO**. DREAD is fitted to piezo-to-microphone measurements of a real Yamaha dreadnought; ORCH and JUMBO are scaled from it.
  - **BODY** sets how much of the body's resonances and short wooden ring-out you hear: 50 as voiced, 0 none, 100 twice as much.
  - **TOP** sets the pick attack and the air. **LEVEL** is ±12 dB.
  - Inside, it takes out a single-coil pickup's own resonance and adds the presence an acoustic has; four bands sharpen the pick attack and let the treble die away sooner, as an acoustic's body does. All of it is filtering, nothing that distorts.
  - It is voiced for a single-coil pickup. Use it with the Valve off and a full-range output (PA, headphones or a recorder, not a guitar amp).
  - **Put PITCH before ACOUSTIC SIM.** An octave after it also shifts the body's resonances and its ring-out, and sounds synthetic and warbly.
  - It uses about 15 % of the pedal's DSP time.

[Pedal controls](SOUNDS-AND-CONTROLS.md) · [How ACOUSTIC SIM works](ACOUSTIC_SIM.md)
