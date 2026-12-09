<p align="center"><img src="docs/yafx-banner.svg" alt="Yet Another FX – Small pedal. Bigger possibilities." width="100%"></p>

# Yet Another FX (YAFX)

**Open-source creative guitar effects firmware for the M-VAVE BlackBox and Donner Pocket X.**

YAFX is an independent fork and evolution of [isod89's OpenPocket](https://github.com/isod89/openpocket), built on the original contributors' hardware research, firmware architecture, update path and development tools. OpenPocket focuses on amp modelling and comprehensive multi-effects; YAFX takes the same hardware in a different musical direction, concentrating on specialist pitch effects, guitar synthesis, circuit-inspired tone, creative effects and live performance. Neither project is intended to replace the other.

[Website](https://daverage.github.io/openpocket/) · [Install firmware](https://daverage.github.io/openpocket/install.html) · [Preset editor](https://daverage.github.io/openpocket/editor.html) · [Sounds](https://daverage.github.io/openpocket/sounds.html) · [Compare firmware](https://daverage.github.io/openpocket/compare.html) · [Documentation](https://daverage.github.io/openpocket/guide.html)

[![GPL-3.0-only](https://img.shields.io/badge/licence-GPL--3.0--only-blue)](LICENSE) [![Latest release](https://img.shields.io/github/v/release/daverage/openpocket)](https://github.com/daverage/openpocket/releases/latest)

![Preset editor showing the active scene and reorderable signal chain](docs/screenshots/editor-scenes.png)

## A different kind of multi-effects

| Capability | What YAFX offers |
| --- | --- |
| Pitch & octaves | Poly Octave 2, POG Octave HQ, Lowest Octave HQ, polyphonic pitch shift, momentary Whammy, harmonizer and detune |
| Guitar synthesis | Waveform-following organs, strings, choir, brass and arcade sounds; dedicated single-note voices |
| Tone & boosts | Seven boost/preamp models, independent Valve stage, Fuzz Face and Poly Oct Fuzz |
| Creative effects | Acoustic simulation, modulation, filters, compression, EQ and noise suppression |
| Live performance | Patch, Stomp and Scene modes; configurable gestures; Leveller, global EQ, input high-pass and limiter |
| Editing & recording | Browser editor, Stage view, tuner, MIDI learn, JSON preset backup, USB audio and reamping |

Ten reorderable effect blocks, 26 factory sounds, 26 user slots and up to three scenes per patch. No specialist guitar pickup needed.

YAFX is designed to complement your existing amplifier, modeller or pedalboard. It deliberately does not include amp modelling, cabinet simulation, NAM, delay or reverb. See the [formatted comparison](https://daverage.github.io/openpocket/compare.html) or [technical comparison](docs/DIFFERENCES-FROM-UPSTREAM.md) before choosing.

## Install

| Supported hardware | Firmware download |
| --- | --- |
| M-VAVE BlackBox | `BlackBox_*.fwsc` |
| Donner Pocket X | `PocketX_*.fwsc` |

Use the installer or [latest release](https://github.com/daverage/openpocket/releases/latest) to select the matching package.

1. Back up your presets and retain a copy of the official firmware.
2. Open the [USB browser installer](https://daverage.github.io/openpocket/install.html) in desktop Chrome or Edge. Connect the powered pedal using a USB data cable, click **Connect**, and allow MIDI access.
3. Confirm the detected model and available version, click **Install**, and keep the pedal powered and connected until the installer verifies it after restart.

See [releases](https://github.com/daverage/openpocket/releases/latest), [installation and local builds](docs/BUILDING.md) and [recovery / restoring stock firmware](docs/RESCUE.md).

**Original OpenPocket presets are not compatible with YAFX.** Back up your existing presets and retain a copy of your original firmware before switching. Recreate your sounds using YAFX's effects and signal-chain architecture.


## Documentation

| User guides | Technical reference |
| --- | --- |
| [Sounds and controls](docs/SOUNDS-AND-CONTROLS.md) | [Pedal models](docs/PEDALS.md) |
| [MIDI](docs/MIDI.md) | [Hardware handbook](docs/HARDWARE-HANDBOOK.md) |
| [USB audio and reamping](docs/USB-AUDIO.md) | [Editor protocol](docs/EDITOR-PROTOCOL.md) |
| [Simulator](docs/SIMULATOR.md) | [Audio SDK](docs/AUDIO-SDK.md) |
| [Changelog](docs/CHANGELOG.md) | [Research archive](https://github.com/daverage/openpocket/tree/archive/pre-gold) |

On GitHub these Markdown files render natively; on the website use the [formatted documentation](https://daverage.github.io/openpocket/guide.html).

## Try it without hardware

Run `make sim` and open the local address it prints, normally `http://127.0.0.1:8766/`. The simulator runs the pedal interface and audio engine with the editor, bundled guitar loop, file or computer input. [Simulator guide](docs/SIMULATOR.md).

The simulator was introduced in [OpenPocket v37 by isod89](https://github.com/isod89/openpocket/commit/8e48d675e7c2f934e12d47c89e4c9ea7d84ab5e2), with subsequent controls, screens, tests and documentation contributions from [Vince Speelman (VinSpee)](https://github.com/isod89/openpocket/commit/1f6e8b89bc5ad56e876a493415c0ac8e4f1498b5). YAFX adapts this inherited work for its own signal chain and features.

![Simulated BlackBox with active scene and playback controls](docs/screenshots/pedal-simulator.png)

## Research and validation

The fork develops waveform-following synthesis, filter-bank octaves, low-latency pitch processing, circuit modelling and hardware-specific DSP optimisation. Physical reference measurements, deterministic regression testing and on-device tests inform development. See the [technology page](https://daverage.github.io/openpocket/technology.html) and [changelog](docs/CHANGELOG.md) for the measured conditions and limitations.

## Build and test

Use Docker and Node 18+ on macOS, Linux or Windows. Run `make doctor` to check prerequisites, `make package` to build both firmware packages, `make serve` for the local installer, and `make test` for host DSP, storage, MIDI, USB audio, installer and editor tests. Browser tests require Playwright. See [BUILDING.md](docs/BUILDING.md).

| Path | Contents |
| --- | --- |
| `engine/` | Portable C audio engine |
| `firmware/` | Pedal UI, preset store, audio, USB and board support |
| `loader/` | RAM-resident update loader |
| `docs/` | Product site, installer, editor and canonical Markdown guides |
| `tools/`, `tools/sim/` | Build, packaging, recovery and simulator |
| `tests/` | Host DSP checks, fixtures and browser tests |
| `flash/` | SD-card recovery with fm1buddy |

Research notes and prototypes removed in the v111 cleanup are preserved at `archive/pre-gold`. See the [project history](https://daverage.github.io/openpocket/history.html).

## Heritage and licence

YAFX builds on [isod89's original OpenPocket](https://github.com/isod89/openpocket). The new identity preserves the project history, versioning, existing identifiers, copyright notices and credits.

GPL-3.0-only. Board support and loader are MPL-2.0 (felucca-bsp), JieLi SDK files are Apache-2.0, Inter is OFL 1.1, and the documentation renderer (Showdown) is MIT. See [NOTICE.md](NOTICE.md). Independent of Donner and M-VAVE.
