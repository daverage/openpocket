/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket engine: the ERB octave bank's host-only experiment hooks (v98: out of the bank's loop in px_erb.h).
 * Defined by the research programs before they include px_dsp.c: ERB_HOST_EXPERIMENTS (tools/research/octave_banks.c,
 * pocket_poly_bench.c: band coherence weighting and pick ducking), PX_LOWEST_HOST (lowest_octave.c: a per-band mask),
 * PX_LOWSIG_HOST (the selected bands at their own pitch). Without them every hook is nothing (x 1.0f: the same bits). */
#pragma once
#ifdef PX_LOWEST_HOST
static float erb_host_mask[ERB_O_BANDS];
#endif
#ifdef ERB_HOST_EXPERIMENTS
/* v64 host experiments (tools/research/octave_banks.c, docs/archive/OCTAVE-LAYOUT-v62.md): reconstruction weighting by each
 * band's dominance over its neighbours, (p_i / max(p_i-1, p_i, p_i+1))^beta from the previous sample's powers;
 * and ducking the octave voices after a pick (erb_octaves2) */
static float erb_host_beta, erb_host_pw[ERB_O_BANDS + 2], erb_host_duck_ms, erb_host_duck_ratio = 2.0f, erb_host_duck_depth;
#endif
#ifdef PX_LOWSIG_HOST
static float px_lowsig_acc;
#endif

#ifdef ERB_HOST_EXPERIMENTS
#define ERB_HOST_COHERE(i, power)                                                                            \
    float cohere = 1.0f;                                                                                     \
    if (erb_host_beta > 0.0f) {                                                                              \
        float m_ = erb_host_pw[(i) + 1];                                                                     \
        if (erb_host_pw[i] > m_) m_ = erb_host_pw[i];                                                        \
        if (erb_host_pw[(i) + 2] > m_) m_ = erb_host_pw[(i) + 2];                                            \
        cohere = powf(erb_host_pw[(i) + 1] / (m_ + 1e-30f), erb_host_beta);                                  \
    }                                                                                                        \
    erb_host_pw[(i) + 1] = (power)
#define ERB_HOST_W(c) (c) *
#define ERB_HOST_DUCK(state, input, pos) do { if (erb_host_duck_ms > 0.0f) {                                \
        /* (host only: one octave state at a time) */                                                        \
        static float fast, slow, duck = 1.0f; static int since = 1 << 30;                                    \
        const float a = (input) < 0.0f ? -(input) : (input);                                                 \
        fast += (a - fast) * 0.0224f; slow += (a - slow) * 0.00057f;   /* 1 ms, 40 ms at 44.1 kHz */          \
        if (fast > erb_host_duck_ratio * slow && fast > 1e-3f && since > 2646) { duck = erb_host_duck_depth; since = 0; } \
        since++;                                                       /* (one duck a pick: 60 ms apart) */  \
        duck += (1.0f - duck) * (1.0f / (0.001f * erb_host_duck_ms * 44100.0f));                            \
        const float y = ((pos) & 1) ? (state)->up[((pos) - 15) & 31] : 2.0f * erb_halfband((state)->up, (pos), erb_hb); \
        return y * duck;                                                                                     \
    } } while (0)
#else
#define ERB_HOST_COHERE(i, power) ((void)0)
#define ERB_HOST_W(c)
#define ERB_HOST_DUCK(state, input, pos) ((void)0)
#endif
#ifdef PX_LOWEST_HOST
#define ERB_HOST_MASK_MUL(sample, i) ((sample) *= erb_host_mask[i])
#else
#define ERB_HOST_MASK_MUL(sample, i) ((void)0)
#endif
#ifdef ERB_HOST_EXPERIMENTS
#define ERB_HOST_SAMPLE(sample, i, c) do { ERB_HOST_MASK_MUL(sample, i); (sample) *= (c); } while (0)
#else
#define ERB_HOST_SAMPLE(sample, i, c) ERB_HOST_MASK_MUL(sample, i)
#endif
#ifdef PX_LOWSIG_HOST
#define ERB_HOST_SIG(v) (px_lowsig_acc += (v))
#else
#define ERB_HOST_SIG(v) ((void)0)
#endif
