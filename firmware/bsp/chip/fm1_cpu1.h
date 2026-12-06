/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio): from Melodee (github.com/keremimo/melodee): the start that works
 *   on the device, core 1's guards, the worker with its check word and its retirement, the bar, the fault path
 *   (fm1_multicore.h, audio_worker.h, fm1_core1_bar.h, fm1_irq.h), under MPL-2.0 by agreement
 *   (https://github.com/hugelton/felucca-bsp/issues/5)
 * Copyright (C) 2026 Charles Vestal (the PC limits around the start, the stack mark, the bar per build, the API)
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments (the first start, from the SDK)
 * Written against the public JieLi AC79 SDK (Apache-2.0); see NOTICE. */
/* FM-1 second core (CPU1): a worker that runs one job at a time for CPU0, usually a part of the audio render.
 *
 * Start (the SDK's EnableOtherCpu, as Melodee runs it): CPU1 held (fm1_cpu1_stop), its interrupt bank off
 * (0x1EEF300..), its entry address into the word at 0x01C7FFF8 (the protected top of RAM: unlocked for it), bit 3
 * of SYS_DIV (0x10008) set while it starts, C1_CON (0x1EEE004) bit 3 set and bit 1 cleared. It boots through the
 * chip's ROM, which the PC limits refuse (DBG bit 10, c1_pc_limit_err), so they are open until it has reported in.
 * Start it at power-on, before the audio and the timers run (Melodee's and X0X's finding: that is the start that
 * works), with interrupts off.
 *
 * Work: CPU0 hands a job over (fm1_cpu1_run: a function and an argument), does its own share, then waits for it
 * (fm1_cpu1_wait). One job at a time, a single writer for each word, csync around each (the cores share the
 * caches): CPU0's words, then CPU1's on a cache line of their own. CPU1's loop is in RAM (.c1_text, copied at
 * boot), so an idle CPU1 never fetches from the flash; the job itself runs from the flash, so CPU0 turns the flash
 * off only with no job outstanding (the render waits for its job before it returns: never off under it).
 *
 * Units that cannot run it (keremimo/melodee#17, charlesvestal/fm1-x0x#10; measured by Jangada,
 * github.com/zednaked/jangada): on some FM-1s CPU1 now and then reads shared RAM wrong (0x00200000 where it holds
 * 0), more often under load. So CPU1 runs only the next job, and only when its check word (the function, the
 * argument and the job's number, written before the job) matches; the jobs it finished stay in a register. A
 * misread, a fault on CPU1, a job not back in FM1_CPU1_TIMEOUT_US, or a start it does not answer is a failure:
 *   FM1_CPU1_FALLBACK 0 (the default; Melodee's releases): no fallback to one core. CPU1 is held, the failure goes
 *     in the crash record (fm1_crash: vec 0x100 + FM1_CPU1_*, pc the faulting pc or the misread job, dbg DBG_MSG,
 *     sp the misreads), and the FM-1 restarts; the boot guard (two failed starts: safe mode) covers a unit that cannot run it
 *   FM1_CPU1_FALLBACK 1: CPU1 is retired: held, and CPU0 does the work alone (the job is dropped, never run twice).
 *     Retired, or CPU0 crashed while CPU1 ran (its data can go bad too, where no check reaches): barred, one core
 *     at every start until power-off (fm1_cpu1_bar, .noinit; nothing written to the flash on a unit that may be
 *     unstable). fm1_cpu1_bar_build gives a new build two cores again.
 *
 *   fm1_cpu1_start()        0 = it runs and answered; -1 = held (barred, or it did not report in: FALLBACK only)
 *   fm1_cpu1_run(fn, arg)   1 = it has fn(arg); 0 = do it yourself (off, or a job outstanding)
 *   fm1_cpu1_wait()         0 = done; -1 = retired, the job dropped (do it yourself; FM1_CPU1_FALLBACK only)
 *   fm1_cpu1_busy()         1 = the job handed over is not done yet (0 after a misread or a fault: wait)
 *   fm1_cpu1_check()        retire it if it misread or faulted while idle (run does it too)
 *   fm1_cpu1_stop()         hold it (fm1_cpu1_stop.h: registers only)
 *   fm1_cpu1_sync()         a barrier between the cores' reads and writes (a job's own sharing)
 *   fm1_cpu1_on, fm1_cpu1_gave_up (FM1_CPU1_*), fm1_cpu1_stack_used(), fm1_cpu1_barred(), fm1_cpu1_bar_build()
 *
 * The build defines FM1_CPU1=1 (fm1_irq.h then hands CPU1's faults here), assembles fm1_cpu1.S (the entry and the
 * stacks), and links .c1_text into the RAM code (.ram_text, between _c1_start and _c1_end). */
#pragma once
#include <stdint.h>
#include "fm1_cc.h"
#include "fm1_time.h"
#include "fm1_irq.h"
#include "fm1_guard.h"
#include "fm1_cpu1_stop.h"
#include "fm1_sys.h"

#ifndef OP_C1W
#define OP_C1W 0
#endif
#ifndef FM1_CPU1_FALLBACK
#define FM1_CPU1_FALLBACK 0                     /* 1: one core after a failure, instead of a restart */
#endif
#ifndef FM1_CPU1_TIMEOUT_US
#define FM1_CPU1_TIMEOUT_US 8000u               /* a job not back by then: far past any audio block, or it faulted */
#endif
#define FM1_CPU1_SYNC() __asm__ volatile("csync" ::: "memory")
#define FM1_C1_CON (*(volatile uint32_t *)0x1EEE004u)
#define FM1_C1_SYS_DIV (*(volatile uint32_t *)0x10008u)
#define FM1_C1_ENTRY_WORD (*(volatile uint32_t *)0x01C7FFF8u)
#define FM1_C1_ICFG(i) (*(volatile uint32_t *)(0x1EEF300u + 4u * (i)))   /* CPU1's interrupt bank (CPU0's: 0x1EEF100) */
#define FM1_C1_EMU_CON (*(volatile uint32_t *)0x1EEF2D0u)                 /* CPU1's EMU bank (CPU0's: 0x1EEF0D0) */
#define FM1_C1_EMU_MSG (*(volatile uint32_t *)0x1EEF2D4u)

enum { FM1_CPU1_MISREAD = 1, FM1_CPU1_LATE = 2, FM1_CPU1_BARRED = 3, FM1_CPU1_FAULT = 4, FM1_CPU1_SILENT = 5 };

extern void fm1_cpu1_entry(void);                       /* fm1_cpu1.S */
extern uint32_t fm1_cpu1_ustack[], fm1_cpu1_sstack_top[];
#define FM1_CPU1_USTACK_WORDS (2816u / 4u)              /* (fm1_cpu1.S) */
#define FM1_CPU1_MARK 0x43314D4Bu                       /* "C1MK": how deep its stack has gone */

typedef void (*fm1_cpu1_fn)(uint32_t);
/* CPU0's words, then CPU1's on a cache line of their own */
static struct {
    volatile uint32_t request;                  /* CPU0: the job's number (request + 1 hands fn(arg) over) */
    fm1_cpu1_fn volatile fn;
    volatile uint32_t arg, check;
#if OP_E3
    volatile uint32_t tpub;                     /* WP2-E3: CPU0's timer reading when it published the job (px_e3.h) */
#endif
    volatile uint32_t ready __attribute__((aligned(32)));   /* CPU1: it started */
    volatile uint32_t complete, rejected;       /* the last job it finished; the jobs it would not run */
    volatile uint32_t misread, jobs;            /* the last refused, as it read it; how many it ran */
#if OP_C1W
    volatile uint32_t taken;                    /* WP3: the job's number once CPU1 has picked it up (CPU0 repeats the wake until then) */
#endif
} fm1_cpu1_mb __attribute__((aligned(32)));
#define FM1_CPU1_CHECK(fn, arg, request) ((uint32_t)(uintptr_t)(fn) ^ (arg) ^ (request) * 0x9E3779B1u)


/* ---- WP3 research: CPU1 wake by interrupt instead of polling (flag OP_C1W, default 0: none of this is compiled; the production image is unchanged) ----
 * Staged, so a failure says where: OP_C1W 1 = CPU1 arms one soft interrupt in its own bank, enables interrupts, and keeps polling; CPU0 never pends it.
 * 2 = CPU0 also pends it after each job is published, CPU1's handler acknowledges it, CPU1 still polls (the handler runs inside the poll loop or the job).
 * 3 = CPU1 sleeps in `idle` when no job is waiting; CPU0 repeats the pend (every 64 looks) until CPU1 has taken the job: a wake that comes before the sleep is late, not lost.
 * OP_C1W_SRC 0 (default): the source UltraRig's kernel uses (its X3 record, cpu1-wake-x3.md): soft interrupt 6 (vector 126), pended by a write to the
 * shared latch 0x1EEF1A0 bit 6, acknowledged at 0x1EEF1A4 bit 6, enabled in CPU1's bank only. 1: the earlier c1event's: soft interrupt 0 (vector 120)
 * through CPU1's own bank (0x1EEF3A0 / 0x1EEF3A4), which faulted at its first sleep on this unit (cause not recorded).
 * The record (.noinit, kept across a reset; the last boot's is kept as well) is exported by E7 (px_e7.h words 72-119). No clock, voltage, regulator,
 * watchdog or CPU0 interrupt priority is touched. A wake that never arrives ends as the existing LATE failure (restart, crash record). */
#ifndef OP_C1W
#define OP_C1W 0
#endif
#ifndef OP_C1W_SRC
#define OP_C1W_SRC 0
#endif
#if OP_C1W
#if OP_C1W_SRC == 0
#define FM1_C1W_IRQ 126u                        /* soft interrupt 6 */
#define FM1_C1W_BIT 0x40u
#define FM1_C1W_SET (*(volatile uint32_t *)0x1EEF1A0u)
#define FM1_C1W_CLR (*(volatile uint32_t *)0x1EEF1A4u)
#define FM1_C1W_ASM_CLR "0x1EEF1A4"
#define FM1_C1W_ASM_BIT "0x40"
#else
#define FM1_C1W_IRQ 120u                        /* soft interrupt 0 of CPU1's own bank */
#define FM1_C1W_BIT 0x01u
#define FM1_C1W_SET (*(volatile uint32_t *)0x1EEF3A0u)
#define FM1_C1W_CLR (*(volatile uint32_t *)0x1EEF3A4u)
#define FM1_C1W_ASM_CLR "0x1EEF3A4"
#define FM1_C1W_ASM_BIT "1"
#endif
/* CPU0's words (c1w0), then CPU1's (c1w1) on a cache line of their own; the previous boot's copies. 12 words each; indices: */
enum { C0_MAGIC = 0, C0_CFG, C0_PENDS, C0_REPENDS, C0_LATCH1, C0_FAIL_WHY, C0_FAIL_CPU, C0_FAIL_ECHOES, C0_FAIL_REJ, C0_LIVE_LATCH, C0_FAIL_EMU, C0_FAIL_DBG };
enum { C1_STAGE = 0, C1_ISR, C1_IDLES, C1_IDLE_RET, C1_ICFG_A, C1_BANK, C1_ICFG_B, C1_TAKEN, C1_FPC, C1_FRETS, C1_FCOUNT, C1_STACK };
enum { C1S_MAIN = 1u << 0, C1S_BANK = 1u << 1, C1S_GATE = 1u << 2, C1S_STI = 1u << 3, C1S_LOOP = 1u << 4, C1S_IDLE = 1u << 5, C1S_ISR = 1u << 6,
       C1S_TAKEN = 1u << 7, C1S_IDLERET = 1u << 8, C1S_JOBS100 = 1u << 9 };
#define FM1_C1W_MAGIC 0x43570001u               /* "CW", format 1 */
uint32_t fm1_c1w0[12] __attribute__((section(".noinit"), aligned(32)));   /* not static: the handler (assembly) reaches c1w1 by name */
uint32_t fm1_c1w1[12] __attribute__((section(".noinit"), aligned(32)));
uint32_t fm1_c1w0_prev[12] __attribute__((section(".noinit"), aligned(32)));
uint32_t fm1_c1w1_prev[12] __attribute__((section(".noinit"), aligned(32)));
extern void fm1_c1w_isr(void);
/* CPU1's handler (RAM code, so CPU1 never fetches from the flash in it): psr, rets, reti and r0-r2 saved; the acknowledge; one count in c1w1[C1_ISR]; csync; rti */
__asm__(".section .c1_text,\"ax\",@progbits\n"
        ".balign 4\n"
        ".globl fm1_c1w_isr\n"
        "fm1_c1w_isr:\n"
        "\t[--sp] = {psr, rets, reti}\n"
        "\t[--sp] = {r2-r0}\n"
        "\tr0 = " FM1_C1W_ASM_CLR "\n"
        "\tr1 = " FM1_C1W_ASM_BIT "\n"
        "\t[r0+0] = r1\n"
        "\tr2 = fm1_c1w1\n"
        "\tr0 = [r2+4]\n"
        "\tr0 += 1\n"
        "\t[r2+4] = r0\n"
        "\tcsync\n"
        "\t{r2-r0} = [sp++]\n"
        "\t{psr, rets, reti} = [sp++]\n"
        "\tcsync\n"
        "\trti\n");
#define C0W(i) fm1_c1w0[i]
#define C1W1(i) fm1_c1w1[i]
#endif

static uint8_t fm1_cpu1_on;                     /* started and answering: CPU0 may hand it work */
static inline void fm1_cpu1_sync(void) { FM1_CPU1_SYNC(); }   /* a barrier between the cores (a job's own sharing) */
static uint8_t fm1_cpu1_gave_up;                /* why it is off (FM1_CPU1_*), 0 = it is not */

/* its faults (fm1_cpu1_fault_c): CPU0 reads count */
static struct { volatile uint32_t count; uint32_t echoes, cpu, dbg, emu, pc, rets; } fm1_cpu1_fault;

/* one core until power-off. Not static, as fm1_crash: the compiler must not assume a zero start */
#define FM1_CPU1_BAR_MAGIC 0x52414231u          /* "1BAR" */
struct { uint32_t magic, barred, build; } fm1_cpu1_bar __attribute__((section(".noinit")));
static inline int fm1_cpu1_barred(void)
{
    return FM1_CPU1_FALLBACK && fm1_cpu1_bar.magic == FM1_CPU1_BAR_MAGIC && fm1_cpu1_bar.barred == 1u;
}
static inline void fm1_cpu1_bar_set(void)
{
    fm1_cpu1_bar.magic = FM1_CPU1_BAR_MAGIC;
    fm1_cpu1_bar.barred = 1;
}
/* at boot: a bar set by another build (another id) is lifted, as it was for that build's sake */
static void fm1_cpu1_bar_build(uint32_t build)
{
    if (fm1_cpu1_bar.magic != FM1_CPU1_BAR_MAGIC || fm1_cpu1_bar.build != build)
        fm1_cpu1_bar.barred = 0;
    fm1_cpu1_bar.magic = FM1_CPU1_BAR_MAGIC;
    fm1_cpu1_bar.build = build;
}

/* CPU1's loop (in RAM): its guards, then one look at the mailbox after another. Only request, fn, arg and check
 * come from the RAM; a misread of any of them fails the check */
void fm1_cpu1_main(void);
void __attribute__((section(".c1_text"), noreturn, used)) fm1_cpu1_main(void)
{
    /* the stack limit at CPU1's EMU bank, over both its stacks less the lowest 256 bytes (a stack that runs
     * down traps before it reaches what lies below), and EMU_CON bit 2 and bits 16..20 off, bit 3 on */
    uint32_t lo = (uint32_t)(uintptr_t)fm1_cpu1_ustack + 256u, hi = (uint32_t)(uintptr_t)fm1_cpu1_sstack_top - 1u;
    uint32_t done;
#if OP_C1W
    uint32_t c1w_seen = 0;
#endif
    *(volatile uint32_t *)0x1EEF2D8u = hi;
    *(volatile uint32_t *)0x1EEF2DCu = lo;
    *(volatile uint32_t *)0x1EEF2E0u = hi;
    *(volatile uint32_t *)0x1EEF2E4u = lo;
    FM1_C1_EMU_CON = (FM1_C1_EMU_CON & ~((1u << 2) | (0x1Fu << 16))) | (1u << 3);
    done = fm1_cpu1_mb.complete;
    FM1_CPU1_SYNC();
    fm1_cpu1_mb.ready = 1;
    FM1_CPU1_SYNC();
#if OP_C1W
    {   /* WP3: its own bank: the one source on at priority 1 (the 4-bit field: priority << 1 | enable), the global gate, then interrupts on; a marker after each step */
        uint32_t ic;
        const uint32_t w = (FM1_C1W_IRQ >> 3), sh = (FM1_C1W_IRQ & 7u) * 4u;
        C1W1(C1_STAGE) |= C1S_MAIN; FM1_CPU1_SYNC();
        FM1_C1W_CLR = FM1_C1W_BIT;
        FM1_C1_ICFG(w) = ((1u << 1) | 1u) << sh;
        C1W1(C1_BANK) = FM1_C1_ICFG(w);
        C1W1(C1_STAGE) |= C1S_BANK; FM1_CPU1_SYNC();
        __asm__ volatile("%0 = icfg" : "=r"(ic));
        ic |= 0x100u;
        __asm__ volatile("icfg = %0" ::"r"(ic) : "memory");
        __asm__ volatile("%0 = icfg" : "=r"(ic));
        C1W1(C1_ICFG_A) = ic;
        C1W1(C1_STAGE) |= C1S_GATE; FM1_CPU1_SYNC();
        __asm__ volatile("csync\n\tsti" ::: "memory");
        __asm__ volatile("%0 = icfg" : "=r"(ic));
        C1W1(C1_ICFG_B) = ic;
        C1W1(C1_STAGE) |= C1S_STI; FM1_CPU1_SYNC();
    }
#endif
    for (;;) {
        uint32_t request = fm1_cpu1_mb.request;
        FM1_CPU1_SYNC();
#if OP_C1W
        if (!(c1w_seen & C1S_LOOP)) { c1w_seen |= C1S_LOOP; C1W1(C1_STAGE) |= C1S_LOOP; }   /* once: the poll loop stays free of stores */
#endif
        if (request == done) {
#if OP_C1W >= 3
            C1W1(C1_IDLES)++; C1W1(C1_STAGE) |= C1S_IDLE;
            __asm__ volatile("idle" ::: "memory");   /* asleep until the wake interrupt (or any other); the mailbox is looked at again */
            C1W1(C1_IDLE_RET)++; C1W1(C1_STAGE) |= C1S_IDLERET;
#endif
            continue;
        }
        if (request == done + 1u) {
            fm1_cpu1_fn fn = fm1_cpu1_mb.fn;
            uint32_t arg = fm1_cpu1_mb.arg;
#if OP_C1W
            fm1_cpu1_mb.taken = request; C1W1(C1_TAKEN) = request; C1W1(C1_STAGE) |= C1S_TAKEN;
#endif
            if (fm1_cpu1_mb.check == FM1_CPU1_CHECK(fn, arg, request)) {
#if OP_E3
                const uint32_t e3_tp = fm1_cpu1_mb.tpub, e3_t0 = FM1_T4_CNT;
#endif
                fn(arg);                        /* the work itself runs from the flash */
#if OP_E3
                {
                    const uint32_t e3_t1 = FM1_T4_CNT;
                    e3_add(&e3_c1[E3_C1_RUN], e3_t1 - e3_t0, E3_LIM_RUN);
                    e3_add(&e3_c1[E3_C1_PICK], e3_t0 - e3_tp, E3_LIM_PICK);
                    e3_add(&e3_c1[E3_C1_TURN], e3_t1 - e3_tp, E3_LIM_TURN);
                }
#endif
                fm1_cpu1_mb.jobs++;
#if OP_C1W
                if (fm1_cpu1_mb.jobs == 100u) C1W1(C1_STAGE) |= C1S_JOBS100;
#endif
                done = request;
                FM1_CPU1_SYNC();
                fm1_cpu1_mb.complete = request;
                FM1_CPU1_SYNC();
                continue;
            }
        }
        fm1_cpu1_mb.misread = request;
        FM1_CPU1_SYNC();
        fm1_cpu1_mb.rejected++;
        FM1_CPU1_SYNC();
    }
}

/* CPU0, no fallback: hold it, the failure into the crash record (as fm1_fault_c writes it), and restart */
static void __attribute__((noreturn)) fm1_cpu1_failure(uint32_t why, uint32_t pc, uint32_t dbg)
{
    uint32_t count = fm1_crash.magic == FM1_CRASH_MAGIC ? fm1_crash.count : 0;
    __asm__ volatile("cli" ::: "memory");
    fm1_cpu1_stop();
#if OP_C1W
    C0W(C0_FAIL_WHY) = why; C0W(C0_FAIL_CPU) = fm1_cpu1_fault.cpu; C0W(C0_FAIL_ECHOES) = fm1_cpu1_fault.echoes; C0W(C0_FAIL_REJ) = fm1_cpu1_mb.rejected;
    C1W1(C1_FPC) = pc; C1W1(C1_FRETS) = fm1_cpu1_fault.rets; C1W1(C1_FCOUNT) = fm1_cpu1_fault.count;
#endif
    fm1_crash.magic = FM1_CRASH_MAGIC;
    fm1_crash.count = count + 1u;
    fm1_crash.vec = 0x100u + why;
    fm1_crash.pc = pc;
    fm1_crash.rets = fm1_cpu1_fault.rets;
    fm1_crash.emu = fm1_cpu1_fault.emu;
    fm1_crash.dbg = dbg;
    fm1_crash.sp = fm1_cpu1_mb.rejected;
    fm1_crash.uptime_ms = fm1_uptime_ms();
    fm1_reboot();
    for (;;)
        ;
}

/* CPU0: a failure. Without the fallback, a restart; with it, held for good (until power-off) and CPU0 works alone
 * (a job it may have been running is dropped) */
static void fm1_cpu1_retire(uint32_t why)
{
    if (!FM1_CPU1_FALLBACK)
        fm1_cpu1_failure(why, why == FM1_CPU1_FAULT ? fm1_cpu1_fault.pc : fm1_cpu1_mb.misread,
                         why == FM1_CPU1_FAULT ? fm1_cpu1_fault.dbg : 0u);
#if OP_C1W
    C0W(C0_FAIL_WHY) = why;
#endif
    fm1_cpu1_stop();
    fm1_cpu1_bar_set();
    fm1_cpu1_on = 0;
    fm1_cpu1_gave_up = (uint8_t)why;
    fm1_cpu1_mb.complete = fm1_cpu1_mb.request;
    FM1_CPU1_SYNC();
}

static int fm1_cpu1_start(void)
{
    uint32_t div, t0, i, pc[4], top;
    if (fm1_cpu1_on)
        return 0;
    fm1_cpu1_stop();
    if (fm1_cpu1_barred()) {
        fm1_cpu1_gave_up = FM1_CPU1_BARRED;
        return -1;
    }
    for (i = 0; i < FM1_CPU1_USTACK_WORDS; i++)
        fm1_cpu1_ustack[i] = FM1_CPU1_MARK;
    fm1_cpu1_mb.ready = 0;
    fm1_cpu1_mb.request = 0;
    fm1_cpu1_mb.complete = 0;
    fm1_cpu1_mb.rejected = 0;
    fm1_cpu1_mb.fn = 0;
#if OP_C1W
    {   /* the last boot's record kept (when it has one), a new one for this start */
        uint32_t boots = 0;
        if (C0W(C0_MAGIC) == FM1_C1W_MAGIC) boots = (C0W(C0_CFG) >> 8) + 1u;
        for (i = 0; i < 12u; i++) {
            fm1_c1w0_prev[i] = C0W(C0_MAGIC) == FM1_C1W_MAGIC ? fm1_c1w0[i] : 0u;
            fm1_c1w1_prev[i] = C0W(C0_MAGIC) == FM1_C1W_MAGIC ? fm1_c1w1[i] : 0u;
            fm1_c1w0[i] = 0u; fm1_c1w1[i] = 0u;
        }
        fm1_cpu1_mb.taken = 0;
        C0W(C0_MAGIC) = FM1_C1W_MAGIC; C0W(C0_CFG) = (uint32_t)OP_C1W | ((uint32_t)OP_C1W_SRC << 4) | (boots << 8);
        FM1_VEC[FM1_C1W_IRQ] = (uint32_t)(uintptr_t)fm1_c1w_isr;      /* the shared vector table; only CPU1's bank enables the source */
    }
#endif
    fm1_cpu1_fault.count = fm1_cpu1_fault.echoes = 0;
    FM1_CPU1_SYNC();
    for (i = 0; i < 32u; i++)                   /* its interrupt bank: all off (it runs polled) */
        FM1_C1_ICFG(i) = 0;
    fm1__dbg_unlock();                          /* the PC limits open while it boots through the ROM, and the */
    pc[0] = FM1_PC_LIMIT0_L, pc[1] = FM1_PC_LIMIT0_H;     /* protected top of RAM for its entry word */
    pc[2] = FM1_PC_LIMIT1_L, pc[3] = FM1_PC_LIMIT1_H;
    FM1_PC_LIMIT0_L = 0u;
    FM1_PC_LIMIT0_H = 0xFFFFFFFFu;
    FM1_PC_LIMIT1_L = 0u;
    FM1_PC_LIMIT1_H = 0xFFFFFFFFu;
    top = FM1_C0_WR_LIMIT_EN & 4u;
    FM1_C0_WR_LIMIT_EN &= ~4u;
    fm1__dbg_lock();
    FM1_C1_ENTRY_WORD = (uint32_t)(uintptr_t)fm1_cpu1_entry;
    div = FM1_C1_SYS_DIV;
    FM1_C1_SYS_DIV = div | 8u;
    FM1_CPU1_SYNC();
    FM1_C1_CON |= 8u;
    FM1_C1_CON &= ~2u;
    t0 = fm1_ticks();
    while (!fm1_cpu1_mb.ready && (uint32_t)(fm1_ticks() - t0) < 20000u * FM1_TICKS_PER_US)   /* 20 ms */
        FM1_CPU1_SYNC();
    if (!fm1_cpu1_mb.ready)
        fm1_cpu1_stop();
    FM1_C1_SYS_DIV = div;
    fm1__dbg_unlock();
    FM1_DBG_MSG_CLR = 0xFFFFFFFFu;
    FM1_PC_LIMIT0_L = pc[0], FM1_PC_LIMIT0_H = pc[1];
    FM1_PC_LIMIT1_L = pc[2], FM1_PC_LIMIT1_H = pc[3];
    FM1_C0_WR_LIMIT_EN |= top;
    fm1__dbg_lock();
    if (!fm1_cpu1_mb.ready) {
        if (!FM1_CPU1_FALLBACK)
            fm1_cpu1_failure(FM1_CPU1_SILENT, 0u, 0u);
        fm1_cpu1_gave_up = FM1_CPU1_SILENT;
        return -1;
    }
    fm1_cpu1_on = 1;
    fm1_cpu1_gave_up = 0;
    return 0;
}

static void fm1_cpu1_check(void)
{
    FM1_CPU1_SYNC();
    if (!fm1_cpu1_on)
        return;
    if (fm1_cpu1_fault.count)
        fm1_cpu1_retire(FM1_CPU1_FAULT);
    else if (fm1_cpu1_mb.rejected)
        fm1_cpu1_retire(FM1_CPU1_MISREAD);
}

static inline int fm1_cpu1_run(fm1_cpu1_fn fn, uint32_t arg)
{
    uint32_t request;
    fm1_cpu1_check();
    if (!fm1_cpu1_on || (request = fm1_cpu1_mb.request) != fm1_cpu1_mb.complete)
        return 0;
    request++;
    fm1_cpu1_mb.fn = fn;
    fm1_cpu1_mb.arg = arg;
    fm1_cpu1_mb.check = FM1_CPU1_CHECK(fn, arg, request);
#if OP_E3
    fm1_cpu1_mb.tpub = FM1_T4_CNT;
#endif
    FM1_CPU1_SYNC();
    fm1_cpu1_mb.request = request;
    FM1_CPU1_SYNC();
#if OP_C1W >= 2
    FM1_C1W_SET = FM1_C1W_BIT;                  /* the wake: a write of the one bit */
    FM1_CPU1_SYNC();
    if (!C0W(C0_PENDS)) C0W(C0_LATCH1) = FM1_C1W_SET;   /* the latch as read back after the first one */
    C0W(C0_PENDS)++;
#endif
    return 1;
}

static inline int fm1_cpu1_busy(void)            /* (a misread or a fault: not busy; fm1_cpu1_wait retires it) */
{
    FM1_CPU1_SYNC();
    return fm1_cpu1_on && fm1_cpu1_mb.complete != fm1_cpu1_mb.request && !fm1_cpu1_mb.rejected && !fm1_cpu1_fault.count;
}

static int fm1_cpu1_wait(void)
{
    uint32_t t0 = fm1_ticks();
#if OP_C1W >= 3
    uint32_t looks = 0;
#endif
    for (;;) {
        FM1_CPU1_SYNC();
#if OP_C1W >= 3
        if (fm1_cpu1_mb.taken != fm1_cpu1_mb.request && fm1_cpu1_mb.complete != fm1_cpu1_mb.request && (++looks & 63u) == 0u) {
            FM1_C1W_SET = FM1_C1W_BIT;          /* not taken yet: pend again (a wake before the sleep is not kept) */
            FM1_CPU1_SYNC();
            C0W(C0_REPENDS)++;
        }
#endif
        if (!fm1_cpu1_on)
            return -1;
        if (fm1_cpu1_fault.count) {
            fm1_cpu1_retire(FM1_CPU1_FAULT);
            return -1;
        }
        if (fm1_cpu1_mb.rejected) {
            fm1_cpu1_retire(FM1_CPU1_MISREAD);
            return -1;
        }
        if (fm1_cpu1_mb.complete == fm1_cpu1_mb.request) {
#if OP_E3
            e3_add(&e3_c0[E3_C0_WAIT], fm1_ticks() - t0, E3_LIM_WAIT);
#endif
            return 0;
        }
        if ((uint32_t)(fm1_ticks() - t0) >= FM1_CPU1_TIMEOUT_US * FM1_TICKS_PER_US) {
            fm1_cpu1_retire(FM1_CPU1_LATE);
            return -1;
        }
    }
}

/* how deep its stack has gone, in bytes (the mark left untouched since the start) */
static uint32_t fm1_cpu1_stack_used(void)
{
    uint32_t i = 0;
    while (i < FM1_CPU1_USTACK_WORDS && fm1_cpu1_ustack[i] == FM1_CPU1_MARK)
        i++;
    return (FM1_CPU1_USTACK_WORDS - i) * 4u;
}

/* fm1_fault_c (fm1_irq.h), first: 1 = a fault of CPU1's, handled, CPU0 resumes; 0 = CPU0's own (the crash report).
 * CPU1 enables no interrupt, so the debug unit's errors about it (a fetch outside the PC limits, a bus error) raise
 * the exception on CPU0, whose own state is intact: CPU1 is held, the fault recorded, and CPU0 retires it at its
 * next look (fm1_cpu1_wait, _check) and goes on. CPU1 can also take the exception itself (a misread pointer it
 * called): it records it and parks until CPU0 holds it (the crash screen and fm1_reboot on CPU1 would hold CPU1
 * itself: a frozen FM-1). Only CPU0 can finish restoring the debug guards after a hold. Without the fallback, CPU0
 * restarts there (fm1_cpu1_failure). With it, CPU0's own crash beside a running CPU1 bars it */
static int fm1_cpu1_fault_c(const uint32_t *f)
{
    uint32_t cpu = fm1_cnum(), dbg = FM1_DBG_MSG, was;
    if (!cpu && (dbg & FM1_DBG_C0))
        goto own;
    /* CPU1 took it too and cleared DBG_MSG first. Once per CPU1 fault, so a genuine CPU0 exception with DBG_MSG
     * clear that lands in that window is resumed once; it faults again and is reported then */
    if (!cpu && !(dbg & FM1_DBG_C1)) {
        if (fm1_cpu1_fault.echoes >= fm1_cpu1_fault.count)
            goto own;
        fm1_cpu1_fault.echoes++;
        return 1;
    }
    if (!cpu && fm1_cpu1_fault.count >= 16u)
        goto own;                               /* a hold that did not take */
    if (!cpu)
        fm1_cpu1_stop();
    fm1_cpu1_fault.cpu = cpu;
    fm1_cpu1_fault.dbg = dbg;
    fm1_cpu1_fault.emu = cpu ? FM1_C1_EMU_MSG : FM1_EMU_MSG;     /* the faulting core's EMU_MSG */
    fm1_cpu1_fault.pc = f[16];
    fm1_cpu1_fault.rets = f[25];
    fm1_cpu1_fault.count++;                     /* (before DBG_MSG clears: see the echo above) */
#if OP_C1W
    if (!C1W1(C1_FCOUNT)) {                     /* WP3: the first fault's record, in the exported record (plain stores; from either core) */
        C0W(C0_FAIL_CPU) = cpu; C0W(C0_FAIL_ECHOES) = fm1_cpu1_fault.echoes; C0W(C0_FAIL_DBG) = dbg; C0W(C0_FAIL_EMU) = fm1_cpu1_fault.emu;
        C1W1(C1_FPC) = f[16]; C1W1(C1_FRETS) = f[25]; C1W1(C1_FCOUNT) = fm1_cpu1_fault.count;
    }
#endif
    was = FM1_DBG_WR_EN & 1u;                   /* (writing 0xE7 toggles the unlock) */
    if (!was)
        FM1_DBG_WR_EN = 0xE7u;
    FM1_DBG_MSG_CLR = dbg;
    if (!was)
        FM1_DBG_WR_EN = 0xE7u;
    if (cpu) {
        FM1_CPU1_SYNC();                        /* publish the fault; CPU0 sees it and holds us */
        for (;;)
            ;
    }
    if (!FM1_CPU1_FALLBACK)
        fm1_cpu1_failure(FM1_CPU1_FAULT, f[16], dbg);
    return 1;
own:
    if (FM1_CPU1_FALLBACK && fm1_cpu1_on)
        fm1_cpu1_bar_set();
    return 0;
}
