# OpenPocket

<!-- codebase-memory-mcp:start -->
For structural codebase exploration, use the installed `codebase-memory` skill.
<!-- codebase-memory-mcp:end -->

OpenPocket is firmware for the Donner Pocket X and M-VAVE BlackBox. See the [README layout](README.md#layout) for the firmware, DSP engine, update loader, web installer, and host tools.

## Build and verify

- Follow [docs/BUILDING.md](docs/BUILDING.md) for toolchain setup and packaging. `make doctor` checks prerequisites, and `make package` builds the firmware and installer packages.
- Run `make test` for host verification. The suite covers DSP, preset storage, and the installer and editor against a simulated pedal. See the [README test section](README.md#test-no-pedal-needed) for the optional factory firmware input.
- Use `make sim` to exercise the pedal UI, web installer, preset editor, or audio interactively without hardware. See [docs/SIMULATOR.md](docs/SIMULATOR.md).
- Reamp for testing runs directly on the unit over USB (no interface, no cables): `node tools/research/usb_reamp.mjs DI.wav PREFIX` records wet (L) and dry (R) frame-aligned; compare with the host engine via `tools/research/reamp/compare_render.py`. Start the DI with ~30 s of silence; the dry channel, not the file, is the reference. See [docs/USB-AUDIO.md](docs/USB-AUDIO.md#reamp-mode-v102-prototype).
