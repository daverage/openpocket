# OpenPocket

OpenPocket is guitar firmware for the **Donner Pocket X** and **M-VAVE BlackBox**. It is built around
pitch effects, guitar synths and boosts, with scenes and footswitch controls for playing live.
Plug in a regular guitar and play.

[Install firmware](https://daverage.github.io/openpocket/) · [Open the preset editor](https://daverage.github.io/openpocket/editor.html) · [Sounds and controls](docs/SOUNDS-AND-CONTROLS.md) · [v109 release notes](docs/WHATS-NEW-v109.md)

![OpenPocket preset editor showing a synth patch, its active scene and ten-block signal chain](docs/screenshots/editor-scenes.png)

## Sounds

- **Pitch.** Poly Octave 2 adds one octave up and one or two down. Lowest Octave HQ reinforces the
  lowest note of a chord with an octave-down voice, with RANGE to limit where that voice plays.
  Pitch Shift transposes the whole guitar up or down an octave in semitone steps. Whammy adds a
  footswitch-controlled glide, and Octaver, Harmonizer and Detune cover single-note and harmony sounds.
- **Guitar synths.** Play organs, strings, choir, brass and square-wave voices from the guitar signal.
  They follow picks, bends, slides and mutes. Strings Octave and Choir Octave have a separate octave mix.
- **Boosts and tone.** Sixpence is a buffered treble boost with independent Gain and Volume. Range Master,
  EP Boost, Maximizer, Enhance, Acoustic Pre and Signature give you different boost and preamp voicings.
  Shape the chain with a separate Valve input stage, compression, wah, fuzz, EQ and modulation.

There are ten reorderable effect blocks, 26 factory sounds and 26 slots for your own patches.
[Effect catalogue](docs/SOUNDS-AND-CONTROLS.md) · [Pedal models](docs/PEDALS.md)

## Live controls

- **Two or three scenes per patch.** Set up rhythm, lead and other variations with their own effect settings,
  bypass states, Valve and patch level. The scenes share models and routing.
- **Patch, Stomp and Scene footswitch modes.** Hold **CAB** to cycle modes. Choose hold and double-tap actions
  on the pedal at **HOME → FX → FX**, or in the editor. In Stomp and Scene modes, either switch defaults to
  **Next Patch** on a double tap. A switch assigned to momentary Whammy follows press and release.
- **Soundcheck and output.** The global Leveller measures after a patch or scene change, then holds the correction
  while you play. Intentional boost and solo levels stay yours. Global five-band EQ, input high-pass and a limiter
  apply across patches. If the display shows **SHED**, press **FX + PUSH** to retry the blocks paused by the load safeguard.

The USB web editor edits the chain live, recalls scenes, backs up presets as JSON and learns controls from
a MIDI controller. Its Stage view gives you a larger live display and tuner. The pedal also supports USB MIDI
and stereo 16-bit, 44.1 kHz USB audio.

[Pedal controls](docs/SOUNDS-AND-CONTROLS.md#controls) · [MIDI](docs/MIDI.md) · [USB audio](docs/USB-AUDIO.md)

## Try it without a pedal

Run `make sim` and open the local address it prints, usually `http://127.0.0.1:8766/`. The simulator runs the
pedal UI and audio engine, with a clickable pedal, the web editor and audio from a bundled guitar loop, a file or
your computer’s input. [Simulator guide](docs/SIMULATOR.md)

![BlackBox simulator showing the active scene on the pedal display alongside audio input and playback controls](docs/screenshots/pedal-simulator.png)

## Install

1. Back up your presets and keep a copy of the official firmware for your pedal.
2. Open the [web installer](https://daverage.github.io/openpocket/) in desktop Chrome or Edge. Connect the
   powered pedal with a USB data cable, click **Connect**, and allow MIDI access.
3. Confirm your model and **v109 · build 1009** under **Available firmware**, then click **Install**. Leave the pedal
   powered and connected until the installer verifies it after restart.

Use `PocketX_1009.fwsc` for Donner Pocket X or `BlackBox_1009.fwsc` for M-VAVE BlackBox.
The current release includes the calibrated Sixpence, improved Lowest Octave HQ tracking, on-pedal gesture
editing and a shortcut for recovering load-shed effects. [Full release notes](docs/WHATS-NEW-v109.md)

Existing OpenPocket Synth2 patches carry over. See the build guide and earlier release notes for migration
from the original OpenPocket multi-effects bank.

[Installation and local builds](docs/BUILDING.md#installing-from-the-browser) · [Restore stock firmware or recover a pedal](docs/RESCUE.md)

## Build

Use Docker and Node 18+ on macOS, Linux or Windows. Run `make doctor` to check prerequisites and `make package`
to build both firmware packages. Use `make serve` to open the locally built installer.
See the [build guide](docs/BUILDING.md) for the JieLi toolchain, native builds and optional test channels.

## Research builds (off in the release)

The published firmware (v109) is built without the research work that lives in the tree. It is switched on only by
build flags and is covered by the same host tests. The WP10 low-latency pitch engine (`engine/wp10/px_tdshift.h`) was
research until v105 and is the default from v106: [WP10 results](docs/research/WP10-RESULTS.md),
[sign-off](docs/research/WP10-SIGNOFF.md).

- **Second core, block overhead, clock selection and audio scheduling (WP2 to WP8).** The measurements and decisions are in
  `docs/research/`. The 372 MHz clock selection (`OP_CLKSEL`) is off and not qualified on the current firmware; the
  release runs at the stock 360 MHz.

Earlier work-package branches are archived as `archive/*` tags.

## Test (no pedal needed)

Run `make test` without a pedal to check DSP stability and preset loudness, preset storage under simulated
power loss, MIDI, USB audio, the installer and the editor. Browser tests cover the installer, editor, pedal
controls and simulator audio when Playwright is installed. To also verify rebuilding the official Pocket X
016 app area byte for byte, pass the original package to `tests/run_tests.sh PocketX_016.fwsc`.

## Layout

| Path | Contents |
| --- | --- |
| `engine/` | Portable C audio engine |
| `firmware/` | Pedal UI, preset store, audio, USB and board support |
| `loader/` | RAM-resident firmware update loader |
| `docs/` | Installer, editor, user guides and release notes |
| `tools/` and `tools/sim/` | Build, packaging and recovery tools, simulator and WebAssembly audio engine |
| `docs/research/`, `tools/research/` | Research notes, measurements and lab tools (WP1 to WP10) |
| `tests/` | Host DSP checks, pedal fixtures and browser tests |
| `flash/` | SD-card recovery with fm1buddy |

## Licence

OpenPocket builds on [isod89’s OpenPocket firmware](https://github.com/isod89/openpocket).

GPL-3.0-only. Board support and loader are MPL-2.0 (felucca-bsp), JieLi SDK files are Apache-2.0, and Inter is
OFL 1.1. See [NOTICE.md](NOTICE.md) for Felucca and other third-party components. OpenPocket is independent of
Donner and M-VAVE.
