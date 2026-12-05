# M4: 27,400-byte startup shrink, 13.1 vs 14 (bounded static review, 2026-12-05)

## Accounting identity (A, arithmetic on recorded values)
| Quantity | 13.1 | Alpha 14 | Delta |
|---|---:|---:|---:|
| RAM initialised copy | 85,192 | 81,480 | -3,712 |
| RAM zeroed | 138,076 | 114,388 | -23,688 |
| Static startup span | 223,268 | 195,868 | **-27,400** |
| Heap-window base | `0x01C36840` | `0x01C2FD20` | 27,424 earlier (27,400 + 24 alignment) |
| Heap window (common top `0x01C7FBA0`) | 299,872 | 327,296 | **+27,424** |

The "shrink" is therefore a re-balance of the same RAM: static initialised/zeroed data fell by 27,400 B and the dynamic heap grew by the same amount (plus 24 B alignment). No RAM was freed in total; the device has the same total, with more of it allocatable.

## Attribution to objects
- Zero-delta, identified: audio rings 6,144 B, DMA lanes 2,048 B, internal-RAM arena 13,312 B, stack requests (640 + 512 words).
- Largest recovered per-effect saving is separate: High pitch workspace 56,480 -> 36,512 B (19,968 B) comes from the heap, not from the static span.
- The 23,688 B zeroed + 3,712 B initialised reduction cannot be assigned to named objects without symbols; the decoder-level evidence (function matches, no relocation tables for data) does not support reliable per-object attribution. Estimated cost to attribute: a data-reference census of both binaries' `0x01C1xxxx-0x01C3xxxx` ranges; moderate effort, low reliability.

## Transferable technique (B)
Moving large buffers out of static storage into a heap whose lifetime is tied to the active effect (what M1/M2 already record) is the likely mechanism. OpenPocket already has 38-46 KiB spare RAM-code window (M5) and RAM is not a binding constraint; no OpenPocket effect is blocked by memory.

## Decision
**Stop.** Further attribution would not change an OpenPocket engineering decision. M4 closed as **sufficient (identity verified; per-object attribution U, not pursued)**.
