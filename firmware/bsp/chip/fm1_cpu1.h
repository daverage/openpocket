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
    volatile uint32_t tpub;                     /* research (OP_C1STAT): CPU0's timer reading when it published the job */
    volatile uint32_t ready __attribute__((aligned(32)));   /* CPU1: it started */
    volatile uint32_t complete, rejected;       /* the last job it finished; the jobs it would not run */
    volatile uint32_t misread, jobs;            /* the last refused, as it read it; how many it ran */
    volatile uint32_t taken;                    /* the job's number when CPU1 has picked it up (E4: CPU0 repeats the wake until then) */
} fm1_cpu1_mb __attribute__((aligned(32)));
#define FM1_CPU1_CHECK(fn, arg, request) ((uint32_t)(uintptr_t)(fn) ^ (arg) ^ (request) * 0x9E3779B1u)

/* ---- research/io-latency: CPU1 synchronisation experiments (default build: none of this is compiled) ----
 *  OP_C1SYNC bit 0 (E1): CPU1 waits a short, bounded while between two looks at the mailbox (no continuous reads).
 *  OP_C1SYNC bit 1 (E2): the mailbox's multi-word reads and writes run between lockset and lockclr, the chip's shared core
 *    lock (the ISA project's hardware test: while one core holds it the other waits at lockset; two cores' 1,000 locked
 *    increments each gave 2,000). Rules, as the SDK's critical sections follow them: CPU0 masks its interrupts first and
 *    restores them after lockclr; csync after lockset and before lockclr; a section is straight-line loads and stores (no
 *    call, no loop, no wait for the other core, nothing from the flash); sections never nest; no lock is held while a
 *    core waits for the other or while a job runs. CPU1 looks at `request` without the lock only as a hint and takes the
 *    lock to read the job's words together and to publish its completion.
 *  OP_C1SYNC bit 2 (E4, event-driven): CPU1 sleeps in the `idle` instruction between jobs; CPU0 wakes it by pending soft interrupt 0 (vector 120) in
 *    CPU1's own interrupt bank (0x1EEF300, latch 0x1EEF3A0), which UltraRig's kernel does for its second core (its idle task is the `idle` instruction).
 *    CPU0 repeats the wake while CPU1 has not yet taken the job, so a wake that arrives before CPU1 sleeps cannot be lost.
 *  OP_C1STAT: the counters below (words in .noinit: a crash and its restart keep them).
 * The lock has no timeout in hardware: a core that stopped between lockset and lockclr would hold the other at lockset. */
#ifndef OP_C1SYNC
#define OP_C1SYNC 0
#endif
#ifndef OP_C1BACKOFF
#define OP_C1BACKOFF 128u                       /* E1: loop passes between two looks (about 1 us at 372 MHz) */
#endif
#ifdef OP_C1STAT
#define OP_C1S_MAGIC 0x43315335u
/* CPU0's words, then CPU1's on a cache line of their own. Ticks are TIMER4's (24 per us) */
static struct { uint32_t magic, pubs, lk_n, lk_sum, lk_max, hold_max, polls, pad; } op_c1s0 __attribute__((section(".noinit"), aligned(32)));
static struct { uint32_t lk_n, lk_sum, lk_max, hold_max, pick_sum, pick_max, turn_sum, turn_max, run_sum, run_max, hint_dis, rejects, idles; } op_c1s1 __attribute__((section(".noinit"), aligned(32)));
#define C1S_ADD(f, v) ((f) += (v))
#define C1S_MAX(f, v) do { uint32_t c1s_v = (v); if (c1s_v > (f)) (f) = c1s_v; } while (0)
#else
#define C1S_ADD(f, v) ((void)0)
#define C1S_MAX(f, v) ((void)0)
#endif
#if OP_C1SYNC & 2
typedef struct { uint32_t ic, t_req, t_got; } c1l_t;
static inline __attribute__((always_inline)) void c1l_take0(c1l_t *l)          /* CPU0: interrupts off, then the lock, then the fence */
{
    l->ic = fm1_icfg();
    __asm__ volatile("cli" ::: "memory");
    l->t_req = FM1_T4_CNT;
    __asm__ volatile("lockset\n\tcsync" ::: "memory");
    l->t_got = FM1_T4_CNT;
}
static inline __attribute__((always_inline)) void c1l_drop0(c1l_t *l)          /* the fence, the lock off, then the interrupts as they were */
{
    uint32_t t = FM1_T4_CNT;
    __asm__ volatile("csync\n\tlockclr" ::: "memory");
    C1S_ADD(op_c1s0.lk_n, 1u); C1S_ADD(op_c1s0.lk_sum, l->t_got - l->t_req);
    C1S_MAX(op_c1s0.lk_max, l->t_got - l->t_req); C1S_MAX(op_c1s0.hold_max, t - l->t_got);
    if ((l->ic & 0x300u) == 0x300u)
        __asm__ volatile("sti" ::: "memory");
}
static inline __attribute__((always_inline)) void c1l_take1(c1l_t *l)          /* CPU1 (no interrupts on it) */
{
    l->t_req = FM1_T4_CNT;
    __asm__ volatile("lockset\n\tcsync" ::: "memory");
    l->t_got = FM1_T4_CNT;
}
static inline __attribute__((always_inline)) void c1l_drop1(c1l_t *l)
{
    uint32_t t = FM1_T4_CNT;
    __asm__ volatile("csync\n\tlockclr" ::: "memory");
    C1S_ADD(op_c1s1.lk_n, 1u); C1S_ADD(op_c1s1.lk_sum, l->t_got - l->t_req);
    C1S_MAX(op_c1s1.lk_max, l->t_got - l->t_req); C1S_MAX(op_c1s1.hold_max, t - l->t_got);
}
#endif
#if OP_C1SYNC & 4
extern void fm1_cpu1_wake_isr(void);            /* fm1_cpu1.S (RAM code) */
#define FM1_C1_IRQ_SOFT0 120u                   /* soft interrupt 0 (hwi.h IRQ_SOFT0_IDX); ILAT bit 0 */
#define FM1_C1_ILAT_SET (*(volatile uint32_t *)0x1EEF3A0u)
#define FM1_C1_ILAT_CLR (*(volatile uint32_t *)0x1EEF3A4u)
#define FM1_C1_WAKE() do { FM1_C1_ILAT_SET = 1u; FM1_CPU1_SYNC(); } while (0)
#endif
static inline __attribute__((always_inline)) void fm1_c1_pause(uint32_t n)     /* a short, bounded pause that touches no memory */
{
    while (n--)
        __asm__ volatile("nop");
}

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
    *(volatile uint32_t *)0x1EEF2D8u = hi;
    *(volatile uint32_t *)0x1EEF2DCu = lo;
    *(volatile uint32_t *)0x1EEF2E0u = hi;
    *(volatile uint32_t *)0x1EEF2E4u = lo;
    FM1_C1_EMU_CON = (FM1_C1_EMU_CON & ~((1u << 2) | (0x1Fu << 16))) | (1u << 3);
    done = fm1_cpu1_mb.complete;
    FM1_CPU1_SYNC();
    fm1_cpu1_mb.ready = 1;
    FM1_CPU1_SYNC();
#if OP_C1SYNC & 4
    {   /* its own bank: soft interrupt 0 on at priority 1 (the 4-bit field: priority << 1 | enable), the global enable, then interrupts on */
        uint32_t ic;
        FM1_C1_ILAT_CLR = 0xFFu;
        *(volatile uint32_t *)(0x1EEF300u + 4u * (FM1_C1_IRQ_SOFT0 >> 3)) = (((1u << 1) | 1u) << ((FM1_C1_IRQ_SOFT0 & 7u) * 4u));
        __asm__ volatile("%0 = icfg" : "=r"(ic));
        ic |= 0x100u;
        __asm__ volatile("icfg = %0" ::"r"(ic) : "memory");
        __asm__ volatile("csync\n\tsti" ::: "memory");
    }
#endif
    for (;;) {
        uint32_t request = fm1_cpu1_mb.request;
        FM1_CPU1_SYNC();
        if (request == done) {
#if OP_C1SYNC & 4
            C1S_ADD(op_c1s1.idles, 1u);
            __asm__ volatile("idle" ::: "memory");   /* E4: asleep until the wake interrupt (or any other); then the mailbox is looked at again */
#elif OP_C1SYNC & 1
            fm1_c1_pause(OP_C1BACKOFF);         /* E1: not another read at once */
#endif
            continue;
        }
        {
            fm1_cpu1_fn fn = 0;
            uint32_t arg = 0, chk = 0, tp = 0;
#if OP_C1SYNC & 2
            {   /* E2: the hint says there is something: the job's words are read together, under the lock */
                c1l_t l;
                c1l_take1(&l);
                request = fm1_cpu1_mb.request;
                fn = fm1_cpu1_mb.fn;
                arg = fm1_cpu1_mb.arg;
                chk = fm1_cpu1_mb.check;
#ifdef OP_C1STAT
                tp = fm1_cpu1_mb.tpub;
#endif
                c1l_drop1(&l);
                if (request == done) {          /* the hint was a misread: nothing is there (counted) */
                    C1S_ADD(op_c1s1.hint_dis, 1u);
                    continue;
                }
            }
            if (request == done + 1u) {
#else
            if (request == done + 1u) {
                fn = fm1_cpu1_mb.fn;
                arg = fm1_cpu1_mb.arg;
                chk = fm1_cpu1_mb.check;
#ifdef OP_C1STAT
                tp = fm1_cpu1_mb.tpub;
#endif
#endif
                fm1_cpu1_mb.taken = request;
                if (chk == FM1_CPU1_CHECK(fn, arg, request)) {
#ifdef OP_C1STAT
                    uint32_t t0 = FM1_T4_CNT, t1;
                    C1S_ADD(op_c1s1.pick_sum, t0 - tp); C1S_MAX(op_c1s1.pick_max, t0 - tp);
#endif
                    fn(arg);                    /* the work itself runs from the flash */
#ifdef OP_C1STAT
                    t1 = FM1_T4_CNT;
                    C1S_ADD(op_c1s1.run_sum, t1 - t0); C1S_MAX(op_c1s1.run_max, t1 - t0);
                    C1S_ADD(op_c1s1.turn_sum, t1 - tp); C1S_MAX(op_c1s1.turn_max, t1 - tp);
#endif
#if OP_C1SYNC & 2
                    {
                        c1l_t l;
                        c1l_take1(&l);
                        fm1_cpu1_mb.jobs++;
                        fm1_cpu1_mb.complete = request;
                        c1l_drop1(&l);
                    }
                    done = request;
#else
                    fm1_cpu1_mb.jobs++;
                    done = request;
                    FM1_CPU1_SYNC();
                    fm1_cpu1_mb.complete = request;
                    FM1_CPU1_SYNC();
#endif
                    continue;
                }
            }
        }
#if OP_C1SYNC & 2
        {
            c1l_t l;
            c1l_take1(&l);
            fm1_cpu1_mb.misread = request;
            fm1_cpu1_mb.rejected++;
            c1l_drop1(&l);
        }
#else
        fm1_cpu1_mb.misread = request;
        FM1_CPU1_SYNC();
        fm1_cpu1_mb.rejected++;
        FM1_CPU1_SYNC();
#endif
        C1S_ADD(op_c1s1.rejects, 1u);
    }
}

/* CPU0, no fallback: hold it, the failure into the crash record (as fm1_fault_c writes it), and restart */
static void __attribute__((noreturn)) fm1_cpu1_failure(uint32_t why, uint32_t pc, uint32_t dbg)
{
    uint32_t count = fm1_crash.magic == FM1_CRASH_MAGIC ? fm1_crash.count : 0;
    __asm__ volatile("cli" ::: "memory");
    fm1_cpu1_stop();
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
    fm1_cpu1_mb.taken = 0;
#if OP_C1SYNC & 4
    FM1_VEC[FM1_C1_IRQ_SOFT0] = (uint32_t)(uintptr_t)fm1_cpu1_wake_isr;   /* the shared vector table; only CPU1's bank enables it */
#endif
#ifdef OP_C1STAT
    {   /* a start with CPU1 on: new counters. (A barred start returned above and leaves the last run's: a crash's record) */
        uint32_t *z = (uint32_t *)(void *)&op_c1s0;
        for (i = 0; i < sizeof op_c1s0 / 4u; i++) z[i] = 0;
        z = (uint32_t *)(void *)&op_c1s1;
        for (i = 0; i < sizeof op_c1s1 / 4u; i++) z[i] = 0;
        op_c1s0.magic = OP_C1S_MAGIC;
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

/* CPU0: the words CPU1 writes, read together (E2: under the lock; otherwise as they come) */
static inline void fm1_c1_snap(uint32_t *req, uint32_t *comp, uint32_t *rej)
{
#if OP_C1SYNC & 2
    c1l_t l;
    c1l_take0(&l);
    *req = fm1_cpu1_mb.request;
    *comp = fm1_cpu1_mb.complete;
    *rej = fm1_cpu1_mb.rejected;
    c1l_drop0(&l);
#else
    FM1_CPU1_SYNC();
    *req = fm1_cpu1_mb.request;
    *comp = fm1_cpu1_mb.complete;
    *rej = fm1_cpu1_mb.rejected;
#endif
}

static void fm1_cpu1_check(void)
{
    uint32_t req, comp, rej;
    FM1_CPU1_SYNC();
    if (!fm1_cpu1_on)
        return;
    fm1_c1_snap(&req, &comp, &rej);
    if (fm1_cpu1_fault.count)
        fm1_cpu1_retire(FM1_CPU1_FAULT);
    else if (rej)
        fm1_cpu1_retire(FM1_CPU1_MISREAD);
}

static inline int fm1_cpu1_run(fm1_cpu1_fn fn, uint32_t arg)
{
    uint32_t request;
    fm1_cpu1_check();
    if (!fm1_cpu1_on)
        return 0;
#if OP_C1SYNC & 2
    {
        c1l_t l;
        c1l_take0(&l);
        request = fm1_cpu1_mb.request;
        if (request != fm1_cpu1_mb.complete) {
            c1l_drop0(&l);
            return 0;
        }
        request++;
        fm1_cpu1_mb.fn = fn;
        fm1_cpu1_mb.arg = arg;
        fm1_cpu1_mb.check = FM1_CPU1_CHECK(fn, arg, request);
#ifdef OP_C1STAT
        fm1_cpu1_mb.tpub = FM1_T4_CNT;
#endif
        FM1_CPU1_SYNC();
        fm1_cpu1_mb.request = request;
        c1l_drop0(&l);
    }
#if OP_C1SYNC & 4
    FM1_C1_WAKE();
#endif
#else
    if ((request = fm1_cpu1_mb.request) != fm1_cpu1_mb.complete)
        return 0;
    request++;
    fm1_cpu1_mb.fn = fn;
    fm1_cpu1_mb.arg = arg;
    fm1_cpu1_mb.check = FM1_CPU1_CHECK(fn, arg, request);
#ifdef OP_C1STAT
    fm1_cpu1_mb.tpub = FM1_T4_CNT;
#endif
    FM1_CPU1_SYNC();
    fm1_cpu1_mb.request = request;
    FM1_CPU1_SYNC();
#if OP_C1SYNC & 4
    FM1_C1_WAKE();
#endif
#endif
    C1S_ADD(op_c1s0.pubs, 1u);
    return 1;
}

static inline int fm1_cpu1_busy(void)            /* (a misread or a fault: not busy; fm1_cpu1_wait retires it) */
{
    uint32_t req, comp, rej;
    if (!fm1_cpu1_on)
        return 0;
    fm1_c1_snap(&req, &comp, &rej);
    return comp != req && !rej && !fm1_cpu1_fault.count;
}

static int fm1_cpu1_wait(void)
{
    uint32_t t0 = fm1_ticks(), req, comp, rej, wpoll = 0;
    for (;;) {
        FM1_CPU1_SYNC();
        if (!fm1_cpu1_on)
            return -1;
        fm1_c1_snap(&req, &comp, &rej);
        C1S_ADD(op_c1s0.polls, 1u);
        if (fm1_cpu1_fault.count) {
            fm1_cpu1_retire(FM1_CPU1_FAULT);
            return -1;
        }
        if (rej) {
            fm1_cpu1_retire(FM1_CPU1_MISREAD);
            return -1;
        }
        if (comp == req)
            return 0;
#if OP_C1SYNC & 4
        if (fm1_cpu1_mb.taken != req && !(++wpoll & 63u))   /* not picked up yet: wake it again (a wake before it slept cannot be lost) */
            FM1_C1_WAKE();
#endif
        if ((uint32_t)(fm1_ticks() - t0) >= FM1_CPU1_TIMEOUT_US * FM1_TICKS_PER_US) {
            fm1_cpu1_retire(FM1_CPU1_LATE);
            return -1;
        }
#if OP_C1SYNC & 2
        fm1_c1_pause(24);                       /* a pause between two takings of the lock, so that CPU1's own can come in */
#endif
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
#ifdef OP_C1DIAG   /* research/io-latency: what the fault handler saw, kept in .noinit (shown at the next boot and in PING) */
#define OP_C1D_MAGIC 0x43314431u
struct op_c1d_s { uint32_t magic, calls, br, cpu, dbg, emu0, emu1, count, echoes, req, comp, rej, jobs, ready, pc, rets; };
struct op_c1d_s op_c1d __attribute__((section(".noinit")));
#define C1D_BR(b) (op_c1d.br = (b))
#else
#define C1D_BR(b) ((void)0)
#endif
static int fm1_cpu1_fault_c(const uint32_t *f)
{
    uint32_t cpu = fm1_cnum(), dbg = FM1_DBG_MSG, was;
#ifdef OP_C1DIAG
    if (op_c1d.magic != OP_C1D_MAGIC) { uint32_t *z = (uint32_t *)&op_c1d; for (uint32_t i = 0; i < sizeof op_c1d / 4u; i++) z[i] = 0; op_c1d.magic = OP_C1D_MAGIC; }
    op_c1d.calls++; op_c1d.cpu = cpu; op_c1d.dbg = dbg; op_c1d.emu0 = FM1_EMU_MSG; op_c1d.emu1 = FM1_C1_EMU_MSG;
    op_c1d.count = fm1_cpu1_fault.count; op_c1d.echoes = fm1_cpu1_fault.echoes;
    op_c1d.req = fm1_cpu1_mb.request; op_c1d.comp = fm1_cpu1_mb.complete; op_c1d.rej = fm1_cpu1_mb.rejected;
    op_c1d.jobs = fm1_cpu1_mb.jobs; op_c1d.ready = fm1_cpu1_mb.ready; op_c1d.pc = f[16]; op_c1d.rets = f[25];
#endif
    if (!cpu && (dbg & FM1_DBG_C0)) {
        C1D_BR(1);
        goto own;
    }
    /* CPU1 took it too and cleared DBG_MSG first. Once per CPU1 fault, so a genuine CPU0 exception with DBG_MSG
     * clear that lands in that window is resumed once; it faults again and is reported then */
    if (!cpu && !(dbg & FM1_DBG_C1)) {
        if (fm1_cpu1_fault.echoes >= fm1_cpu1_fault.count) {
            C1D_BR(2);
            goto own;
        }
        fm1_cpu1_fault.echoes++;
        C1D_BR(3);
        return 1;
    }
    if (!cpu && fm1_cpu1_fault.count >= 16u) {
        C1D_BR(4);
        goto own;
    }
    C1D_BR(cpu ? 6 : 5);                               /* a hold that did not take */
    if (!cpu)
        fm1_cpu1_stop();
    fm1_cpu1_fault.cpu = cpu;
    fm1_cpu1_fault.dbg = dbg;
    fm1_cpu1_fault.emu = cpu ? FM1_C1_EMU_MSG : FM1_EMU_MSG;     /* the faulting core's EMU_MSG */
    fm1_cpu1_fault.pc = f[16];
    fm1_cpu1_fault.rets = f[25];
    fm1_cpu1_fault.count++;                     /* (before DBG_MSG clears: see the echo above) */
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
