# D4: type 29 control mappings (static, 2026-12-05)

Status: **PARTIAL.** Parameter ranges and the final mix law are established; the conversion of each control into an internal constant was **not** found. Grades: A = read directly in code, B = inferred from code, U = unresolved.

## 1. Descriptors (A)
Decoded app, type 29 at `0x66D4C`, four int16 per control (min, max, default, string id):

| Control | Range | Default | Unit |
|---|---|---|---|
| semitones | -12..12 | 12 | st |
| cents | -50..50 | 0 | cents |
| blend | 0..100 | 50 | % |
| level | -30..12 | 0 | dB |
| window | 10..27 | 25 | ms |
| attack | 0..100 | 50 | % |
| mode | 0..2 | 0 | 0 Normal, 2 High |

String id minus 485 indexes the label (`0x38B06` is a UI/label-size helper reading `h[effect+80]`, `h[effect+86]`; it is **not** DSP).

## 2. What the code shows
- **Mode (A):** `h[effect+86]` is read by the mode wrapper `0x41114` (Normal body at `0x41216`). A mode change cross-fades through the dry copy over up to 8 chunks of 128 frames (D5). Only mode, among the controls, has a verified DSP read.
- **Blend and level (A for structure, U for mapping):** the final mix (`0x41158-0x41232`) is out = (dry * gA + wet * gB) in Q16 with a 64-bit accumulate, a per-sample **linear ramp** of both gains across the block (step = (target - previous) / n), and a **saturating clamp** to int32 if the 64-bit result overflows the 32-bit range after the >>16. When old and new gains are equal it takes a constant-gain library path. No per-sample smoothing filter; ramp length is the block. The conversion from percent and dB to the Q16 gain pair was not located (U; a dB-to-linear table or routine is the likely form, B).
- **Semitones and cents (U):** the only shift-derived code is `setShift` at `0x395FA`, called only from the Whammy path (`0x9CD1A`, `0x9CD6C`): shift limited to -15..15, search bounds derived from |shift| (max lag about 1152-1216, min about 32-96 samples, window clamp 8..48). How type 29 Normal obtains its ratio is not found. High's ratio load (`0x40E52/0x40180`) not traced to a control.
- **Window and attack (U):** window 10-27 ms is plausibly grain/crossfade length and attack plausibly a smoothing time; **neither is read in the 0x38000-0x4E000 DSP region** (the only `h[reg+74..86]` reads in the whole app are the label helper, the mode wrapper and `0x9C4AE`, which belongs to another effect table). Controls are therefore moved into the DSP state through a generic indexed copy that static search did not resolve.
- **Period tracker (A, D5):** `0x4092E/0x4072E` do not read ratio, attack or level.

## 3. Relevance to OpenPocket (what can and cannot be concluded)
| Finding | DSP quality | CPU | RAM | Latency | Speed |
|---|---|---|---|---|---|
| Mix is a Q16 linear gain ramp per block with 64-bit accumulate and saturation (A) | Avoids zipper noise on blend and level; cheap, standard | 2 MACs/sample | none | none | none |
| Mode switch cross-fades via dry copy over 8 x 128 frames (A) | Click-free mode change; transferable idea only | negligible | one dry copy | adds 0 (mixing only) | none |
| Window/attack/cents/semitone mappings | **unknown**, so no claim | - | - | - | - |

No algorithm is proposed. The Q16 ramped mix is the standard technique OpenPocket already can use; nothing here is a measured gain.

## 4. Retained uncertainties
1. Control-to-state copy (generic indexed path) not located; would need tracing writers of the state at effect+88.
2. dB and percent to gain law not located; saturation limits only from the clamp.
3. Window and attack meanings are B at best.
4. Index coverage is not exhaustive and nothing was heard (D6 blocked).

Recommendation: close D4 as **sufficient for the roadmap**; the unknown mappings do not change any engineering decision, because no OpenPocket task depends on copying them. Reopen only if the owner wants a specific control matched.
