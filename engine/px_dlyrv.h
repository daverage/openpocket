/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket engine: the delay and reverb loops over a block.
 * v98: split out of px_dsp.c, which includes it at this point (one translation unit, as before): it uses px_dsp.c's tools
 * above the include and is not a header to include anywhere else. */
#pragma once
/* ---- v38: the delay and the reverb over a block, each type's branches decided once for the block (on the pedal a taken
 * branch costs about 8 cycles: the per-sample code had 6 to 10 of them). Each call with constants is its own copy of
 * the loop; the operations and their order are the per-sample code's, so the output is the same, bit for bit. */
/* v98: the loop's state lives in locals through the block and goes back to the engine at the end (xb and wo are float *,
 * so with e-> fields the compiler had to load and store every one at every sample); same operations, same order */
static inline float dly_tap_at(const int16_t *buf, int w, float d)
{
    int di = (int)d;                                   /* whole samples apart from the fraction: no float wrap */
    float f = d - (float)di;
    int i = w - di - 1;                                /* d = di + f behind the write: between i and i + 1, 1 - f */
    if (i < 0) i += PX_DLY_N;
    return dly_read(buf, i, 1.0f - f);
}
PX_AINL static inline void dly_loop(px_engine *e, const float *xb, float *wo, int n, const int T, const int M, const int FL,
                                    const int Q, const int S)
{
    /* v39: in a wet lane its output is heard lg frames late: the taps heard read lg frames less far back, the ones fed
     * back keep the delay time (the repeats keep their spacing). v40: the line runs at half rate, as the stock delays
     * (one tick every two samples), so lg is in ticks there */
    const float lg = e->wl_dlag * 0.5f;
    int16_t *const buf = e->dly_buf;
    const float mix = e->dly_mix, tgt = e->dly_tgt, inc = e->dly_inc, inc2 = e->dly_inc2, wow = e->dly_wow + e->dly_mod;
    const float flut = e->dly_flut, rev_xf = e->rev_xf, hn = e->dly_hn, hf = e->dly_hf, q = e->dly_q, fb = e->dly_fb;
    const float sat = e->dly_sat, satn = e->dly_satn, qi = Q ? 1.0f / e->dly_q : 0.0f;   /* v98: LOFI's step, a multiply */
    const int heads = e->dly_heads;
    int tick = e->dly_tick, w = e->dly_w, rev_cnt = e->rev_cnt, rev_start = e->rev_start;
    float xa = e->dly_xa, y0 = e->dly_y0, y1 = e->dly_y1, len = e->dly_len, ph = e->dly_ph, ph2 = e->dly_ph2;
    float env = e->dly_env, rq = e->dly_rq, dp = e->dly_dp;
    px_bq lp = e->dly_lp, hp = e->dly_hp;
#if PX_HALF_HB
    px_hb hbd = e->dly_hbd, hbu = e->dly_hbu;
#endif
    for (int k = 0; k < n; k++) {
        float x = xb[k];
        if (!tick) {                                   /* v40: the first sample of a pair: kept, the last output held */
#if PX_HALF_HB
            xa = hb1_tick(&hbd, 1, x); tick = 1;       /* (y1: the up filter's odd output, made at the last tick) */
#else
            xa = x; tick = 1;
#endif
            wo[k] = y1 * mix;
            continue;
        }
#if PX_HALF_HB
        x = 0.5f * (hb1_tick(&hbd, 0, x) + xa);
#else
        x = 0.5f * (xa + x);                           /* the tick's input: the pair averaged (a zero at 22.05 kHz) */
#endif
        len += (tgt - len) * 0.0008f;                  /* time glides (no click); 0.0004 a sample before */
        float rd = len, d, fsrc;
        if (M) {
            ph = wrap1(ph + inc);
            rd += wow * (1.0f + lfo_sin(ph));
            if (FL) { ph2 = wrap1(ph2 + inc2); rd += flut * (1.0f + lfo_sin(ph2)); }
        }
        if (T == PX_DLY_REVERSE) {
            int G = (int)len;
            if (rev_cnt >= G) { rev_cnt = 0; rev_start = w; }
            int rp = rev_start - 1 - rev_cnt; if (rp < 0) rp += PX_DLY_N;
            float c = (float)rev_cnt, wg = c * rev_xf, w2 = (float)(G - rev_cnt) * rev_xf;
            if (wg > w2) wg = w2;
            if (wg > 1.0f) wg = 1.0f;
            d = (float)buf[rp + 1] * (1.0f / DL_Q) * wg;
            rev_cnt++;
            fsrc = d;
        } else if (T == PX_DLY_SPACE) {
            float s = 0.0f;
            if (heads & 1) s += dly_tap_at(buf, w, rd * 0.33333f);
            if (heads & 2) s += dly_tap_at(buf, w, rd * 0.66667f);
            if (heads & 4) s += dly_tap_at(buf, w, rd);
            d = s * hn; fsrc = s * hf;                 /* loop gain stays <= FDBK whatever the heads */
            if (lg > 0.0f) {
                s = 0.0f;
                if (heads & 1) s += dly_tap_at(buf, w, rd * 0.33333f - lg);
                if (heads & 2) s += dly_tap_at(buf, w, rd * 0.66667f - lg);
                if (heads & 4) s += dly_tap_at(buf, w, rd - lg);
                d = s * hn;
            }
        } else if (T == PX_DLY_DUAL) {
            float a = dly_tap_at(buf, w, rd), b = dly_tap_at(buf, w, rd * 0.75f);
            fsrc = a;
            if (lg > 0.0f) { a = dly_tap_at(buf, w, rd - lg); b = dly_tap_at(buf, w, rd * 0.75f - lg); }
            d = 0.6f * (a + 0.8f * b);
        } else {
            d = dly_tap_at(buf, w, rd); fsrc = d;
            if (lg > 0.0f) d = dly_tap_at(buf, w, rd - lg);
        }
        if (Q) {
            float v = fsrc * q;
            fsrc = (float)(int)(v + (v >= 0.0f ? 0.5f : -0.5f)) * qi;
            if (lg > 0.0f) { v = d * q; d = (float)(int)(v + (v >= 0.0f ? 0.5f : -0.5f)) * qi; }
            else d = fsrc;
        }
        float fbk = bq_run(&hp, bq_run(&lp, fsrc)) * fb;
        if (S) fbk = px_tanh(fbk * sat) * satn;        /* unity for small signals */
        float wv = x + fbk, av = px_abs(wv);
        env = av > env ? av : env * 0.9999f;           /* (0.99995 a sample before) */
        rq = env < 2e-4f ? 0.0f : 0.5f;
        dly_write(buf, w, dl_q(wv, rq));
        if (++w >= PX_DLY_N) w = 0;
#if PX_HALF_HB
        y0 = hb1_tick(&hbu, 0, d); y1 = hb1_tick(&hbu, 1, d); tick = 0;
        wo[k] = y0 * mix;
#else
        {   /* v40: a gentle lift of the top (+1 dB at 5 kHz), for what the pair's average and the interpolation take off */
            const float dl = 1.15f * d - 0.15f * dp;
            dp = d; d = dl;
        }
        y0 = y1; y1 = d; tick = 0;
        wo[k] = 0.5f * (y0 + d) * mix;                 /* v39: the wet part only (wo may be xb: x is read first) */
#endif
    }
#if PX_HALF_HB
    e->dly_hbd = hbd; e->dly_hbu = hbu;
#endif
    e->dly_tick = tick; e->dly_w = w; e->rev_cnt = rev_cnt; e->rev_start = rev_start;
    e->dly_xa = xa; e->dly_y0 = y0; e->dly_y1 = y1; e->dly_len = len; e->dly_ph = ph; e->dly_ph2 = ph2;
    e->dly_env = env; e->dly_rq = rq; e->dly_dp = dp;
    e->dly_lp.z1 = lp.z1; e->dly_lp.z2 = lp.z2; e->dly_hp.z1 = hp.z1; e->dly_hp.z2 = hp.z2;   /* (the state only: a knob may set the coefficients meanwhile, on the other core) */
}
static void dly_block(px_engine *e, const float *xb, float *wo, int n, int t)
{
    /* v98: five copies of the loop instead of ten (RAM code space: 15.6 KB): the types that read one plain tap share a
     * copy (T only picks REVERSE, SPACE and DUAL, so DIGITAL, ANALOG, MEMORY, TAPE and LOFI were the same code); DUAL,
     * REVERSE, LOFI and SPACE without flutter take the general loop */
    const int m = e->dly_wow > 0.0f || e->dly_mod > 0.0f, fl = e->dly_flut > 0.0f, q = e->dly_q > 0.0f, s = e->dly_sat > 0.0f;
    const int plain = t != PX_DLY_REVERSE && t != PX_DLY_SPACE && t != PX_DLY_DUAL;
    if (plain && !q) {
        if (!m && !fl && !s) { dly_loop(e, xb, wo, n, PX_DLY_DIGITAL, 0, 0, 0, 0); return; }
        if (m && !fl && s) { dly_loop(e, xb, wo, n, PX_DLY_DIGITAL, 1, 0, 0, 1); return; }
        if (m && fl && s) { dly_loop(e, xb, wo, n, PX_DLY_DIGITAL, 1, 1, 0, 1); return; }
    }
    if (t == PX_DLY_SPACE && m && fl && !q && s) { dly_loop(e, xb, wo, n, PX_DLY_SPACE, 1, 1, 0, 1); return; }
    dly_loop(e, xb, wo, n, t, m, fl, q, s);                /* (anything else: decided per sample) */
}
PX_AINL static inline void rv_loop(px_engine *e, const float *xb, float *wo, int n, const int ALG, const int SP, const int SH,
                                   const int GT)
{   /* v98: the loop's own state in locals (the tank, rv_plate / rv_fdn, keeps reading rv_ptr, rv_rq and dn from e) */
    const float rv_in = e->rv_in, rv_out = e->rv_out, mix = e->rv_mix, sp_a = e->sp_a, shim = e->rv_shim;
    const float sh_k = e->sh_k, sh_hk = e->sh_hk, hold = e->rv_hold, gate_rel = e->rv_gate_rel;
    int tick = e->rv_tick, sh_w = e->sh_w, hold_n = e->rv_hold_n;
    float xa = e->rv_xa, y0 = e->rv_y0, y1 = e->rv_y1, env = e->rv_env, fade = e->rv_fade, sh_out = e->sh_out;
    float sh_ph = e->sh_ph, sh_lp = e->sh_lp, sh_hp = e->sh_hp, genv = e->rv_genv, gg = e->rv_gg;
    float sp_z[6];
    for (int i = 0; i < 6; i++) sp_z[i] = e->sp_z[i];
    px_bq hp = e->rv_hp, tone = e->rv_tone;
    int16_t *const sh_buf = e->sh_buf;
    for (int k = 0; k < n; k++) {
        const float dn = (k & 1) ? 1e-15f : -1e-15f;
        e->dn = dn;
        float x = xb[k];
        float inr = x * rv_in + sh_out + dn;
        if (SP) {                                      /* spring dispersion: chirpy all-pass chain */
            for (int i = 0; i < 6; i++) { float y = -sp_a * inr + sp_z[i]; sp_z[i] = inr + sp_a * y; inr = y; }
        }
        float acc;
#if PX_HALF_HB
        if (!tick) { xa = hb1_tick(&e->rv_hbd, 1, inr); tick = 1; acc = y1; }
        else {
            float in2 = 0.5f * (hb1_tick(&e->rv_hbd, 0, inr) + xa);
#else
        if (!tick) { xa = inr; tick = 1; acc = y1; }
        else {                                         /* one tick of the tank every 2 samples */
            float in2 = 0.5f * (xa + inr);
#endif
            float y = ALG ? rv_plate(e, in2) : rv_fdn(e, in2), aa = px_abs(y) + px_abs(in2);
            e->rv_ptr = (e->rv_ptr - 1) & RV_MASK;
            env = aa > env ? aa : env * 0.9999f;
            /* the last bits of a tail: fade it out over ~0.5 s, then let the ring empty itself (cut towards zero) */
            if (env < 5e-4f) fade *= 0.9997f; else fade = 1.0f;
            e->rv_rq = fade < 0.03f ? 0.0f : 0.5f;
            y = bq_run(&hp, y * fade * rv_out);        /* v40: the low cut at the tank's rate, as the stock */
#if PX_HALF_HB
            acc = hb1_tick(&e->rv_hbu, 0, y); y1 = hb1_tick(&e->rv_hbu, 1, y); tick = 0;
#else
            y0 = y1; y1 = y; tick = 0;
            acc = 0.5f * (y0 + y);
#endif
        }
        acc = bq_run(&tone, acc);                      /* (TONE at the full rate: it also takes the half rate's images down) */
        if (SH) {                                      /* octave-up shifter in the feedback loop */
            sh_buf[sh_w] = rg_q(acc);
            float s = ps_voice(sh_buf, sh_w, &sh_ph, -1.0f / 1024.0f, 1024.0f);
            if (++sh_w >= PX_PS_N) sh_w = 0;
            sh_lp += (s - sh_lp) * sh_k;
            sh_hp += (sh_lp - sh_hp) * sh_hk;          /* v35: only the upper octave goes round again */
            sh_out = (sh_lp - sh_hp) * shim;
        } else sh_out = 0.0f;
        if (GT) {
            float a = px_abs(x);
            genv = a > genv ? a : a + (genv - a) * 0.999f;
            if (genv > 0.01f) hold_n = (int)hold;
            float tg = 0.0f;
            if (hold_n > 0) { hold_n--; tg = 1.0f; }
            gg += (tg - gg) * (tg > gg ? 0.05f : gate_rel);
            if (gg < 1e-6f) gg = 0.0f;
            acc *= gg;
        }
        wo[k] = acc * mix * 1.4f;                          /* v39: the wet part only; the dry part: x * (1 - 0.4 mix) */
    }
    e->rv_tick = tick; e->sh_w = sh_w; e->rv_hold_n = hold_n;
    e->rv_xa = xa; e->rv_y0 = y0; e->rv_y1 = y1; e->rv_env = env; e->rv_fade = fade; e->sh_out = sh_out;
    e->sh_ph = sh_ph; e->sh_lp = sh_lp; e->sh_hp = sh_hp; e->rv_genv = genv; e->rv_gg = gg;
    for (int i = 0; i < 6; i++) e->sp_z[i] = sp_z[i];
    e->rv_hp.z1 = hp.z1; e->rv_hp.z2 = hp.z2; e->rv_tone.z1 = tone.z1; e->rv_tone.z2 = tone.z2;   /* (the state only, as above) */
}
static void rv_block(px_engine *e, const float *xb, float *wo, int n)
{
    const int alg = e->rv_alg != 0, sp = e->sp_on != 0, sh = e->rv_shim > 0.0f, gt = e->rv_gate != 0;
    if (!alg && !sp && !sh && !gt) rv_loop(e, xb, wo, n, 0, 0, 0, 0);          /* room, hall, cathedral, ambient */
    else if (alg && !sp && !sh && !gt) rv_loop(e, xb, wo, n, 1, 0, 0, 0);      /* plate */
    else rv_loop(e, xb, wo, n, alg, sp, sh, gt);                                 /* spring, shimmer, gated (v98: spring's own copy went, RAM code space) */
}

