# AC79 SDK reference (WL82 / AC791N)

The vendor SDK mirror is public (Apache-2.0): https://github.com/msr002/fw-AC79_AIoT_SDK
Pinned commit used by this research: `e30b1ee375d1f2993fc23bf92c8b99006a6e5f9d` (branch `release/AC79NN_SDK_V1.2.0`).

Files the research relies on (path in the repo, at that commit):

| Topic | Path |
| --- | --- |
| Interrupt vector indexes (`IRQ_EXCEPTION_IDX`, `IRQ_RTC_WDT_IDX`) | `include_lib/driver/cpu/wl82/asm/hwi.h` |
| Watchdog API (`wdt_reset_enable()` and others) | `include_lib/driver/cpu/wl82/asm/wdt.h` |
| Reset reason API | `include_lib/driver/cpu/wl82/asm/system_reset_reason.h`, `apps/common/system/system_reset_reason.c` |
| Reset reason example | `apps/common/example/system/system_reset_reason/main.c` |
| AC791N datasheets (8 variants) | `doc/datasheet/AC791N规格书/datasheet/` |

Pin to the commit hash in links, not the branch name, so the references stay valid.
