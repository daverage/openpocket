/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket: the chip's hardware arithmetic as small inline primitives (research/io-latency, 2026-12-03).
 *
 * STATUS: a measured-candidate library, not yet used by any shipped effect. firmware/hwbench.c times and checks every
 * primitive against the plain-C form on the pedal (diagnostic image, test channel only). Nothing here is in the v106
 * audio path.
 *
 * What the toolchain does NOT do for us (pi32v2-isa docs/COMPILER.md, checked by compiling here):
 *   - `a*b + c` becomes mul.f then add.f; madd.f/msub.f are never emitted, also with -ffp-contract=fast
 *   - __builtin_fminf / __builtin_fmaxf do become fmin / fmax
 *   - `rep` is never emitted for ordinary loops (counted loops are dbnz); the assembler accepts `rep N {` / `rep rN {`
 *     with a body of at most 16 words (the ISA project tested bodies of 30 bytes), count 1..32
 *
 * madd.f (rd += rs * rt, product rounded to binary32 before the add) is, per the ISA project, NOT documented as fused,
 * so px_madd(c, a, b) should equal c + a*b bit for bit; hwbench.c tests that, it is not assumed.
 *
 * Host / WebAssembly builds get the plain-C meaning, so the same source runs in the simulator. */
#pragma once

#ifdef __PI32V2__
/* acc + a*b in one instruction. psr survives (ISA tests). Not fused: the product is rounded first. */
static inline __attribute__((always_inline)) float px_madd(float acc, float a, float b)
{
    __asm__("%0 += %1 * %2 (f)" : "+r"(acc) : "r"(a), "r"(b));
    return acc;
}
/* acc - a*b */
static inline __attribute__((always_inline)) float px_msub(float acc, float a, float b)
{
    __asm__("%0 -= %1 * %2 (f)" : "+r"(acc) : "r"(a), "r"(b));
    return acc;
}
/* fmin / fmax: "preferring a number to NaN" (ISA project), set the comparison flags in psr (the compiler knows) */
static inline __attribute__((always_inline)) float px_fminf(float a, float b) { return __builtin_fminf(a, b); }
static inline __attribute__((always_inline)) float px_fmaxf(float a, float b) { return __builtin_fmaxf(a, b); }
#else
static inline __attribute__((always_inline)) float px_madd(float acc, float a, float b) { volatile float p = a * b; return acc + p; }
static inline __attribute__((always_inline)) float px_msub(float acc, float a, float b) { volatile float p = a * b; return acc - p; }
static inline __attribute__((always_inline)) float px_fminf(float a, float b) { return a < b ? a : b; }
static inline __attribute__((always_inline)) float px_fmaxf(float a, float b) { return a > b ? a : b; }
#endif

static inline __attribute__((always_inline)) float px_clampf(float x, float lo, float hi) { return px_fminf(px_fmaxf(x, lo), hi); }
