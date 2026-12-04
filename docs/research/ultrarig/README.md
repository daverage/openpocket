# Private UltraRig research record

This directory is outside OpenPocket. The original Alpha 14 input remains one directory above. Keep extracted applications, instruction indexes and binary-specific notes here.

- [**Results: achievements and real improvements**](results-summary.md)
- [**Technical assessment (consolidated, start here)**](technical-assessment.md)
- [Architecture and evidence](architecture.md)
- [OpenPocket roadmap](openpocket-roadmap.md)
- [Pitch Shifter Pro recovery](pitch-shifter-pro.md)
- [Independent OpenPocket pitch feasibility](pitch-feasibility.md)
- [Release and licence sources](release-sources.md)
- [Alpha 14 function and reference index](alpha14-index.json)
- [Version comparison](version-comparison.json)

From the `Ultrarig` directory, use Python 3.11.9 and the existing clean sibling `pi32v2-isa` checkout at `058b89bb835d12b194a9f13f51ec153c1d6cc24b`.

```sh
git -C ../pi32v2-isa rev-parse HEAD
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=../pi32v2-isa python3 research-private/analyse.py
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=../pi32v2-isa python3 research-private/compare.py
```

The older payload was extracted as an archive member with 7-Zip 26.03. Its package provenance limitation is in the release record. For reproducibility, use the bundled member `UltraRig Installer.app/Contents/Resources/package/bb_ui29_020_app.bin` at `research-private/alpha13.1/bb_ui29_020_app.bin`. The comparison script requires its exact packed and decoded hashes.

`analyse.py` hashes both stages before indexing. It starts with the reset entry, then traverses from explicitly marked analyst roots. JSON links include direct and immediately resolved register transfers, conditional branch and fallthrough edges, literal candidates, aligned data pointer candidates, and a separate long-call encoding scan. Unreachable scan hits stay candidates. Startup reachability and analyst-seeded local reachability are different forms of evidence. The index lacks jump-table resolution, general register data flow, inline conditional-packet execution semantics, exhaustive string xrefs, code/data coverage and dynamic reachability. The entry owner of a shared tail is the first traversal to reach it.

`compare.py` cross-checks representative 16-, 32- and 48-bit encodings with independent bit-field code derived from the published ISA and matches local control-flow topology across versions. The product decoder used for the index is the open PI32v2 decoder table. OpenPocket pins JieLi 20260730.1, archive SHA-256 `a1545cddbc451a06bac43eb5cd96d831470c42a97c5c0b1f98879a20fc7647bd`. The terminal could not resolve GitHub and the Docker socket was denied, so this run did not execute the vendor objdump. The focused table and objdump suite ran 44 tests with three skips and no failures. The full suite ran 154 tests, with 14 skips and one C preprocessor test failing with `cc: error: no input files`. See the test logs.

The AC79 SDK mirror branch `release/AC79NN_SDK_V1.2.0` was resolved through GitHub to `e30b1ee375d1f2993fc23bf92c8b99006a6e5f9d`. The SDK driver/header files in `tools/` came from the pinned GitHub connector responses. A full SDK checkout and reference builds remain pending. The release NOTICE identifies incorporated components but does not pin UltraRig's SDK revision.

The I2S reference in `tools/openpocket-iis.ll` comes from OpenPocket's `firmware/sdk/iis.bc` at the reviewed main revision, SHA-256 `c277873db320ce11c57ecde3301e39d330b9738d4c9423fa354fd7df53b40595`. It was read with Homebrew LLVM 23.1.2 `llvm-dis`, which ignored malformed debug annotations. The IR corroborates the I2S structure layout and register locations. It does not independently decode Alpha 14 instructions.

On retry, Docker Desktop still denied access to its daemon socket. The official JieLi archive download failed DNS resolution in the terminal, and the managed approval policy rejected the out-of-sandbox Docker check. The vendor disassembly comparison remains pending.

The continued open-decoder workflow adds `oracle-check.py`. Run it with the same pinned checkout and environment to generate `oracle-check.json`. It checks representative 16-, 32- and 48-bit application sites, re-encodes their bytes and compares each instruction form against recorded oracle examples. Thirteen sites passed, including one byte-identical recorded sample. This is regression validation against recorded references. Direct vendor cross-validation remains pending. The current full-run log is `decoder-validation.log`.

The Alpha 14 index now includes 11 bounded jump tables with the guard location, data range and decoded case targets. Unresolved transfers have individual records under `issues`, with addresses, bytes and known registration context where available. Effect type 7 and the cabinet hardware path are traced in the architecture report. The index retains instruction-level edges and candidate function entries.

Run `PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=../pi32v2-isa python3 research-private/audio-phase-check.py` after rebuilding the Alpha 14 index to reproduce the matched timing, CPU1 mailbox, and pitch dispatch and initialization anchor checks. It writes `audio-phase-check.json` with the hashed inputs, selected decoded instructions, nominal service intervals and the distinct startup and pitch-allocation totals.
