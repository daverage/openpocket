/* WP10 time-domain pitch-shift engine (prototype; original code, standard techniques: a delay line read at a different rate, overlap-add of the
 * voices with raised-cosine crossfades, waveform-similarity (SOLA) alignment of each new voice by normalised correlation, cubic interpolation).
 * Everything that is a design choice is an option so that it can be measured one at a time (tools/research/wp10/ps_bench.py).
 *
 * Model: voices read the input history `buf` at a total delay D (samples). Reading at ratio r changes D by (1 - r) a sample. A voice lives while D stays
 * inside [d0, d0 + W]; before it leaves, a new voice starts at the other end and the two crossfade over L samples (raised cosine, gains sum to 1).
 * The new voice's start is moved by an offset o (o in [omin, omax]) to the place where the history before it is most like the history before the
 * voice it replaces (correlation over cl samples, coarse stride then stride 1 then a parabolic fraction), so the splice is in phase.
 * Onset reset (option): at a detected attack every voice is faded out in L_on samples and a new voice starts at the minimum delay d0: the attack
 * is not delayed by the voice's wandering delay (the limitation of every delay-line shifter without it).
 * Up-shifts (r > 1): the input is low-passed to 0.45 fs / r first (option aa) so that nothing folds back. */
#ifndef PX_TDSHIFT_H
#define PX_TDSHIFT_H
#include <math.h>
#include "px_wp10_math.h"
#include <string.h>
#include <stdint.h>
#ifdef LAB_OPT
#include <stdio.h>
#include <stdlib.h>
#endif
#ifndef TD_N
#define TD_N 4096                      /* history ring, power of two */
#endif
#define TD_NV 4
typedef struct {
    int W, L, Lon, Dr, hold, lead, bud, trk, jsc, leadgeo, d0, omin, omax, cl, js, cs, herm, refine, onset, aa, mode;
    int ucl, ujs, ucs, uomax, ulead, uL;   /* the synchronous search of an up-shift (modes 0, 1 and every upward voice change): 0 = as cl, js, cs, omax. A smaller one bounds the worst block (WP10: pedal measurement) */
    int dsoft, rehold, lmin;                     /* similarity-triggered early splice (down-shifts, mode 2; 0 = off): look for a splice as soon as the delay passes dsoft samples, take it if the best match correlates at least cthr, else try again after rehold samples; the splice at the end of the window is forced as before */
    float onth, onfloor, pen, cthr;
} td_opt_t;
typedef struct { float D, g0, g1, x, dx; int on; } td_voice_t;
typedef struct {            /* a spread-out alignment search for the next voice (mode 2) */
    int active, remain, stage, ref, R0, nc, omx, cur, best, fin, full_, nmac, nsync, nfull, ntrack, lo, hi, st;
    float Dpred, Dref0, bc, bq, oprev, cv[3], refen, bs, qfull; int credit;
} td_job_t;
typedef struct {            /* the up-shift's alignment search, spread over the lead before the voice is needed (mode 2) */
    int active, remain, ref, stage, o, best, b2, fin, w0, ref0, cl, js, cs, om, nu, budget;
    float bs, bc, e0, cm, cp, Dref0, Dbase, lam;
} td_ujob_t;
typedef struct {
    td_opt_t o; float buf[TD_N]; td_ujob_t uj; int w; float ratio, inc;
    td_voice_t v[TD_NV];
    td_job_t job; int lead_eff, macs_blk, macs_max, macs_cnt, hold2;
    float ef, es, hold, xprev;                 /* onset detector */
    float aab[5], aaz[2];                /* low-pass biquad: b0 b1 b2 a1 a2 and state */
    int ev_resets, ev_spawns, ev_skips;
} td_t;
static inline float td_f(float x) { return 0.5f - 0.5f * cosf(3.14159265f * x); }
static inline float td_herm(float y0, float y1, float y2, float y3, float f)
{
    float c1 = 0.5f * (y2 - y0), c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2), c2 = y0 - y1 + c1 - c3;
    return ((c3 * f + c2) * f + c1) * f + y1;
}
static inline float td_read(const td_t *t, float D)       /* D >= 3 */
{
    float pos = (float)t->w - D; int i = (int)wp_floorf(pos); float f = pos - (float)i; const int m = TD_N - 1;
    if (!t->o.herm) return t->buf[i & m] + (t->buf[(i + 1) & m] - t->buf[i & m]) * f;
    return td_herm(t->buf[(i - 1) & m], t->buf[i & m], t->buf[(i + 1) & m], t->buf[(i + 2) & m], f);
}
/* v115: keep the write counter small. td_read turns w into a float, which has no fractional bits left past 2^24
 * (6.3 min at 44.1 kHz): the read then stepped 2, 4, 8 samples and the shift turned harsh. Every buffer index is
 * masked, so moving w and the job positions stored from it back by TD_N together changes nothing else. */
static inline void td_rebase(td_t *t)
{
    if (t->w < 2 * TD_N) return;
    t->w -= TD_N; t->job.R0 -= TD_N; t->uj.w0 -= TD_N; t->uj.ref0 -= TD_N;
}
static void td_defaults(td_opt_t *o)
{
    o->W = 1024; o->L = 512; o->Lon = 48; o->d0 = 4; o->omin = 0; o->omax = 512; o->cl = 64; o->js = 4; o->cs = 8; o->herm = 0; o->refine = 0; o->onset = 0; o->aa = 0; o->mode = 0; o->ucl = o->ujs = o->ucs = o->uomax = 0; o->ulead = 256; o->uL = 0;
    o->dsoft = 0; o->rehold = 256; o->lmin = 0; o->cthr = 0.9f; o->pen = 0.15f; o->onth = 12.0f; o->onfloor = 2e-6f; o->Dr = 48; o->hold = 1100; o->lead = 1024; o->bud = 16; o->trk = 16; o->jsc = 8; o->leadgeo = 100;
}
static void td_lowpass(td_t *t, float fc_over_fs)             /* RBJ 2nd-order Butterworth low-pass */
{
    const float w0 = 6.2831853f * fc_over_fs, c = cosf(w0), al = sinf(w0) / 1.41421356f, a0 = 1.0f + al;
    t->aab[0] = (1.0f - c) * 0.5f / a0; t->aab[1] = (1.0f - c) / a0; t->aab[2] = t->aab[0]; t->aab[3] = -2.0f * c / a0; t->aab[4] = (1.0f - al) / a0;
}
static void td_set_ratio(td_t *t, float r) { t->ratio = r; t->inc = 1.0f - r; }     /* a turned control: the voices follow at once (the callers glide r) */
static void td_init(td_t *t, double st, const td_opt_t *o)
{
    memset(t, 0, sizeof *t); t->o = *o; t->ratio = expf((float)st * 0.057762265f); t->inc = 1.0f - t->ratio;
    t->w = 8; t->v[0].on = 1; t->v[0].D = (float)o->d0; t->v[0].g0 = t->v[0].g1 = 1.0f; t->v[0].x = 1.0f;
    if (o->aa && t->ratio > 1.0f) td_lowpass(t, 0.45f / t->ratio);
}
/* normalised correlation (in [-1, 1]) of the history before ref0 with the history before c0, cl samples at stride js; refen is the reference window's energy */
static float td_ncorr(const float *b, int ref0, int c0, int cl, int js, float refen)
{
    float acc = 0.0f, en = 1e-9f; const int m = TD_N - 1;
    for (int j = 0; j < cl; j += js) { const float x = b[(ref0 - j) & m], y = b[(c0 - j) & m]; acc += x * y; en += y * y; }
    return acc / sqrtf(en * refen + 1e-12f);
}
/* the offset (a float) for a voice that starts at Dbase + o, to be in phase with a voice at total delay Dref (immediate search: modes 0 and 1) */
static float td_align(const td_t *t, float Dref, float Dbase, int cl, int js, int cs, int omax)
{
    const td_opt_t *o = &t->o; const int w = t->w; const int ref0 = w - (int)Dref;
    float e0 = 1e-9f; for (int j = 0; j < cl; j += (js < 1 ? 1 : js)) { const float x = t->buf[(ref0 - j) & (TD_N - 1)]; e0 += x * x; }
    int best = 0; float bs = -1e30f;
    for (int o_ = o->omin; o_ <= omax; o_ += cs) {
        const float c = td_ncorr(t->buf, ref0, w - (int)(Dbase + (float)o_), cl, js, e0), sc = c - o->pen * (float)o_ / (float)omax;
        if (sc > bs) { bs = sc; best = o_; }
    }
    const int lo = best - cs, hi = best + cs; int b2 = best; bs = -1e30f; float bc = 0.0f;
    for (int o_ = lo; o_ <= hi; o_++) {
        if (o_ < o->omin || Dbase + (float)o_ < 4.0f) continue;
        const float c = td_ncorr(t->buf, ref0, w - (int)(Dbase + (float)o_), cl, js > 2 ? 2 : js, e0), sc = c - o->pen * (float)o_ / (float)omax;
        if (sc > bs) { bs = sc; bc = c; b2 = o_; }
    }
    float frac = 0.0f;
    if (o->refine) {
        const float cm = td_ncorr(t->buf, ref0, w - (int)(Dbase + (float)(b2 - 1)), cl, 2, e0), cp = td_ncorr(t->buf, ref0, w - (int)(Dbase + (float)(b2 + 1)), cl, 2, e0);
        const float den = cm - 2.0f * bc + cp; if (den < -1e-12f) { frac = 0.5f * (cm - cp) / den; if (frac > 1.0f) frac = 1.0f; if (frac < -1.0f) frac = -1.0f; }
    }
    return (float)b2 + frac;
}
static int td_main(const td_t *t)       /* the newest voice that is fading in or holding */
{
    int k = -1; for (int i = 0; i < TD_NV; i++) if (t->v[i].on && t->v[i].g1 > 0.5f) k = i; return k;
}
static int td_free(const td_t *t) { for (int i = 0; i < TD_NV; i++) if (!t->v[i].on) return i; return 0; }
static void td_start(td_t *t, float D, int len, int reset)
{
    const int k = td_free(t); td_voice_t *n = &t->v[k];
    for (int i = 0; i < TD_NV; i++) if (t->v[i].on && i != k) { td_voice_t *v = &t->v[i]; v->g0 = v->g0 + (v->g1 - v->g0) * td_f(v->x); v->g1 = 0.0f; v->x = 0.0f; v->dx = 1.0f / (float)len; }
    n->on = 1; n->D = D; n->g0 = 0.0f; n->g1 = 1.0f; n->x = 0.0f; n->dx = 1.0f / (float)len;
    if (reset) t->ev_resets++; else t->ev_spawns++;
}
/* lambda (the lag from the reference read position to the new voice's) for an offset o, and the correlation there, all as of the job's start */
static float td_job_eval(td_t *t, int o_, int js)
{
    td_job_t *j = &t->job; const td_opt_t *o = &t->o;
    const int lam = (int)(j->Dpred - (float)o->d0 - (float)o_);
    j->nmac += o->cl / (js < 1 ? 1 : js);
    return td_ncorr(t->buf, j->R0, j->R0 + lam, o->cl, js, j->refen * (float)o->js / (float)(js < 1 ? 1 : js));
}
/* one step: evaluate candidates until the sample's MAC budget is spent; returns 1 when the job is complete */
static int td_job_run(td_t *t, int budget)
{
    td_job_t *j = &t->job; const td_opt_t *o = &t->o; const int per = o->cl / (o->js < 1 ? 1 : o->js), perc = o->cl / (o->jsc < 1 ? 1 : o->jsc);
    while (budget > 0 && !j->fin) {
        if (j->stage == 0) {                                         /* around the last good offset */
            if (j->cur == 0) { j->lo = (int)j->oprev - o->trk; j->hi = (int)j->oprev + o->trk; if (j->lo < j->nc) j->lo = j->nc; if (j->hi > j->omx) j->hi = j->omx; j->cur = j->lo; j->bc = -1e30f; j->bs = -1e30f; j->st = 4; }
            if (j->cur > j->hi) { if (j->best > j->lo && j->best <= j->hi - j->st && j->bc >= (j->qfull - 0.1f > 0.4f ? j->qfull - 0.1f : 0.4f)) { j->stage = 2; j->cur = 0; }   /* tracked: the peak is inside the window (a peak on its edge may be beyond it) */ else { j->stage = 1; j->cur = 0; j->nfull++; j->full_ = 1; } continue; }
            const float c = td_job_eval(t, j->cur, o->js); budget -= per; { const float sc = c - o->pen * (float)j->cur / (float)o->omax; if (sc > j->bs) { j->bs = sc; j->bc = c; j->best = j->cur; } } j->cur += j->st;
        } else if (j->stage == 1) {                                   /* the whole range, coarse */
            if (j->cur == 0) { j->lo = j->nc; j->hi = j->omx; j->cur = j->lo; j->bc = -1e30f; j->bs = -1e30f; j->st = o->cs; }
            if (j->cur > j->hi) { j->stage = 2; j->cur = 0; continue; }
            const float c = td_job_eval(t, j->cur, o->jsc); budget -= perc; { const float sc = c - o->pen * (float)j->cur / (float)o->omax; if (sc > j->bs) { j->bs = sc; j->bc = c; j->best = j->cur; } } j->cur += j->st;
        } else {                                                       /* fine, stride 1, then the parabola */
            if (j->cur == 0) { j->lo = j->best - (j->st > 1 ? j->st : 4); j->hi = j->best + (j->st > 1 ? j->st : 4); if (j->lo < j->nc) j->lo = j->nc; j->cur = j->lo; j->bc = -1e30f; j->bs = -1e30f; }
            if (j->cur > j->hi) {
                float frac = 0.0f;
                if (o->refine && j->best > j->nc) {
                    const float cm = td_job_eval(t, j->best - 1, o->js), cp = td_job_eval(t, j->best + 1, o->js), c0 = j->bc, den = cm - 2.0f * c0 + cp; budget -= 2 * per;
                    if (den < -1e-12f) { frac = 0.5f * (cm - cp) / den; if (frac > 1.0f) frac = 1.0f; if (frac < -1.0f) frac = -1.0f; }
                }
                if (j->full_) j->qfull = j->bc; j->oprev = (float)j->best; j->cv[0] = frac; j->fin = 1; break;
            }
            const float c = td_job_eval(t, j->cur, o->js); budget -= per; { const float sc = c - o->pen * (float)j->cur / (float)o->omax; if (sc > j->bs) { j->bs = sc; j->bc = c; j->best = j->cur; } } j->cur += 1;
        }
    }
    j->credit = budget; return j->fin;
}
/* the up-shift's search, one candidate at a time (the same three stages as td_align: coarse, fine, parabolic refine), against the history at the job's start (w0); returns 1 when finished */
static int td_ujob_run(td_t *t, int budget)
{
    td_ujob_t *u = &t->uj; const td_opt_t *o = &t->o;
    while (budget > 0 && !u->fin) {
        if (u->stage == 0) {                                          /* coarse */
            if (u->o > u->om) { u->stage = 1; u->o = u->best - u->cs; u->bs = -1e30f; u->b2 = u->best; continue; }
            const float c = td_ncorr(t->buf, u->ref0, u->w0 - (int)(u->Dbase + (float)u->o), u->cl, u->js, u->e0), sc = c - o->pen * (float)u->o / (float)u->om;
            if (sc > u->bs) { u->bs = sc; u->best = u->o; }
            u->o += u->cs; budget -= u->cl / (u->js < 1 ? 1 : u->js);
        } else if (u->stage == 1) {                                   /* fine */
            if (u->o > u->best + u->cs) { u->stage = 2; continue; }
            if (u->o >= o->omin && u->Dbase + (float)u->o >= 4.0f) {
                const int js2 = u->js > 2 ? 2 : u->js;
                const float c = td_ncorr(t->buf, u->ref0, u->w0 - (int)(u->Dbase + (float)u->o), u->cl, js2, u->e0), sc = c - o->pen * (float)u->o / (float)u->om;
                if (sc > u->bs) { u->bs = sc; u->bc = c; u->b2 = u->o; }
                budget -= u->cl / js2;
            }
            u->o++;
        } else {                                                      /* refine */
            float frac = 0.0f;
            if (o->refine) {
                u->cm = td_ncorr(t->buf, u->ref0, u->w0 - (int)(u->Dbase + (float)(u->b2 - 1)), u->cl, 2, u->e0); u->cp = td_ncorr(t->buf, u->ref0, u->w0 - (int)(u->Dbase + (float)(u->b2 + 1)), u->cl, 2, u->e0);
                const float den = u->cm - 2.0f * u->bc + u->cp; if (den < -1e-12f) { frac = 0.5f * (u->cm - u->cp) / den; if (frac > 1.0f) frac = 1.0f; if (frac < -1.0f) frac = -1.0f; }
                budget -= u->cl;
            }
            u->lam = (u->Dbase + (float)u->b2 + frac) - u->Dref0;      /* the new voice's delay minus the reference voice's, both as at the job's start: constant while both run */
            u->fin = 1;
        }
    }
    return u->fin;
}
/* not inlined: its locals would grow pitch_run's frame, and the second core's stack (2816 B) has no room for it on the POLY OCTAVE path (WP10 firmware finding: erb_octaves2 faulted on the stack guard) */
static __attribute__((noinline)) float td_sample(td_t *t, float xin)
{
    const td_opt_t *o = &t->o; const int m = TD_N - 1;
    if (t->aaz[0] != 0.0f || t->aab[0] != 0.0f) {         /* transposed direct form II */
        const float y = t->aab[0] * xin + t->aaz[0]; t->aaz[0] = t->aab[1] * xin - t->aab[3] * y + t->aaz[1]; t->aaz[1] = t->aab[2] * xin - t->aab[4] * y; xin = y;
    }
    t->buf[t->w & m] = xin; t->w++; td_rebase(t);
    float y = 0.0f;
    for (int i = 0; i < TD_NV; i++) {
        td_voice_t *v = &t->v[i]; if (!v->on) continue;
        v->D += t->inc;
        if (v->x < 1.0f) { v->x += v->dx; if (v->x >= 1.0f) { v->x = 1.0f; if (v->g1 <= 0.0f) { v->on = 0; continue; } v->g0 = v->g1; } }
        const float g = v->g0 + (v->g1 - v->g0) * td_f(v->x);
        if (g != 0.0f) y += g * td_read(t, v->D < 3.0f ? 3.0f : v->D);
    }
    /* onset detector and reset: the power of the first difference (the attack of a plucked string is broadband; the low harmonics of a sustained chord are not),
     * a fast follower (about 0.4 ms) against a slow one (40 ms); the new voice starts Dr samples back so that it begins with the attack, not after it */
    if (o->onset) {
        const float d = xin - t->xprev; t->xprev = xin; const float p = d * d;
        t->ef += (p - t->ef) * 0.055f; t->es += (p - t->es) * 0.00057f;
        if (t->hold > 0.0f) t->hold -= 1.0f;
        else if (t->ef > o->onth * t->es + o->onfloor) {
            const int k = td_main(t);
            if (k >= 0 && t->v[k].D > (float)o->Dr + 64.0f) { td_start(t, (float)o->Dr, o->Lon, 1); t->hold = (float)o->hold; }
        }
    }
    /* regular spawn */
    td_job_t *jb = &t->job;
    if (o->mode == 2 && jb->active) {                         /* a search in progress: spend this sample's budget, spawn when the lead has run out */
        if (!jb->fin) { jb->nmac = 0; { const int est = (o->omax / (o->cs < 1 ? 1 : o->cs) + 1) * (o->cl / (o->jsc < 1 ? 1 : o->jsc)) + 24 * (o->cl / (o->js < 1 ? 1 : o->js)); int bud = (est * 9 / 8) / (t->lead_eff < 1 ? 1 : t->lead_eff); if (bud < o->bud) bud = o->bud; jb->credit += bud; } if (jb->credit > 0) td_job_run(t, jb->credit); t->macs_blk += jb->nmac; }
        if (--jb->remain <= 0) {
            if (!jb->fin) { jb->nmac = 0; td_job_run(t, 1 << 30); t->macs_blk += jb->nmac; jb->nsync++; }
#ifdef TD_DEBUG
            fprintf(stderr, "DEC t=%.3f D=%.0f bc=%.3f best=%d\n", t->w / 44100.0, t->v[jb->ref].D, jb->bc, jb->best);
#endif
            if (o->dsoft > 0 && jb->bc < o->cthr && t->v[jb->ref].D < (float)(o->d0 + o->W) - (float)o->L * t->inc - 8.0f) { jb->active = 0; t->hold2 = o->rehold; t->ev_skips++; }   /* an early look: no good match, keep the voice */
            else {
            const td_voice_t *rv = &t->v[jb->ref]; const float lam = jb->Dpred - (float)o->d0 - (float)jb->best - jb->cv[0];
            float Dn = rv->D + t->inc * 0.0f - lam; if (Dn < (float)o->d0) Dn = (float)o->d0;
            td_start(t, Dn, o->L, 0); jb->active = 0;
            }
        }
    }
    td_ujob_t *uj = &t->uj;
    if (o->mode == 2 && uj->active) {                         /* an up-shift's search in progress: this sample's share, spawn when the lead has run out */
        if (!uj->fin) td_ujob_run(t, uj->budget);
        if (--uj->remain <= 0) {
            if (!uj->fin) { td_ujob_run(t, 1 << 30); t->job.nsync++; }
            const td_voice_t *rv = &t->v[uj->ref];
            if (rv->on) { float Dn = rv->D + uj->lam; if (Dn < (float)o->d0) Dn = (float)o->d0; if (Dn > (float)(TD_N - 8)) Dn = (float)(TD_N - 8); td_start(t, Dn, o->uL ? o->uL : o->L, 0); }
            uj->active = 0;
        }
    }
    const int k = td_main(t);
    if (k >= 0 && t->v[k].x >= 1.0f && !(o->mode == 2 && (jb->active || uj->active))) {
        const td_voice_t *mv = &t->v[k]; const float dmax = (float)(o->d0 + o->W);
        if (t->inc > 1e-7f && o->mode == 2) {
            int lead = o->lead; { const int lg = (int)((float)o->leadgeo / t->inc); if (lg < lead) lead = lg; if (lead < 64) lead = 64; }
            const float dforce = dmax - (float)o->L * t->inc - (float)lead * t->inc;
            if (t->hold2 > 0) t->hold2--;
            if (mv->D >= dforce || (o->dsoft > 0 && t->hold2 <= 0 && mv->D >= (float)o->dsoft)) {
                const float oprev = jb->oprev, qfull = jb->qfull; const int nsync = jb->nsync, nfull = jb->nfull; memset(jb, 0, sizeof *jb); jb->oprev = oprev; jb->qfull = qfull; jb->nsync = nsync; jb->nfull = nfull;
                jb->active = 1; jb->remain = lead; t->lead_eff = lead; jb->refen = 1e-9f; for (int q = 0; q < o->cl; q += (o->js < 1 ? 1 : o->js)) { const float xv = t->buf[(t->w - (int)mv->D - q) & (TD_N - 1)]; jb->refen += xv * xv; } jb->ref = k; jb->R0 = t->w - (int)mv->D; jb->Dref0 = mv->D; jb->Dpred = mv->D + t->inc * (float)lead;
                jb->nc = 0; /* smallest o that keeps the candidate inside the history: lambda <= Dref0 - 3 */
                { const int need = (int)(jb->Dpred - (float)o->d0 - (mv->D - 3.0f)) + 1; jb->nc = need > o->omin ? need : o->omin; if (jb->nc < 0) jb->nc = 0; }
                jb->omx = o->omax; if (o->dsoft > 0 && o->lmin > 0) { const int cap = (int)(jb->Dpred - (float)o->d0 - (float)o->lmin); if (cap < jb->omx) jb->omx = cap; }   /* an early splice must move the voice back by at least lmin samples (else the best match is the voice itself) */
                if (jb->nc > jb->omx) jb->nc = jb->omx;
                if (jb->oprev < (float)jb->nc) jb->oprev = (float)jb->nc;
            }
        } else if (t->inc > 1e-7f && mv->D >= dmax - (float)o->L * t->inc) {
            const float Dn = (float)o->d0; const float of = td_align(t, mv->D, Dn, o->cl, o->js, o->cs, o->omax); td_start(t, Dn + of, o->L, 0);
        } else if (t->inc < -1e-7f && o->mode == 2) {                       /* up-shift: start the search early enough that it can be spread over o->ulead samples */
            const int lead = o->ulead > 32 ? o->ulead : 32;
            if (mv->D <= (float)o->d0 + (float)((o->uL ? o->uL : o->L) + lead) * (-t->inc)) {
                const int m = TD_N - 1, ucl = o->ucl ? o->ucl : o->cl, ujs = o->ujs ? o->ujs : o->js, ucs = o->ucs ? o->ucs : o->cs, uom = o->uomax ? o->uomax : o->omax;
                memset(uj, 0, sizeof *uj); uj->active = 1; uj->ref = k; uj->w0 = t->w; uj->Dref0 = mv->D; uj->ref0 = t->w - (int)mv->D;
                uj->cl = ucl; uj->js = ujs < 1 ? 1 : ujs; uj->cs = ucs < 1 ? 1 : ucs; uj->om = uom; uj->remain = lead;
                uj->Dbase = (dmax - (float)uom) + (-t->inc) * (float)lead;     /* the new voice then starts at delay Dc - lead * |inc|, between dmax - uom and dmax */
                uj->e0 = 1e-9f; for (int q = 0; q < uj->cl; q += uj->js) { const float xv = t->buf[(uj->ref0 - q) & m]; uj->e0 += xv * xv; }
                uj->o = o->omin; uj->bs = -1e30f; uj->best = o->omin; uj->bc = 0.0f;
                { const int est = ((uom - o->omin) / uj->cs + 1) * (uj->cl / uj->js) + (2 * uj->cs + 1) * (uj->cl / 2) + 2 * uj->cl; uj->budget = est / lead + 1; }
            }
        } else if (t->inc < -1e-7f && mv->D <= (float)o->d0 + (float)o->L * (-t->inc)) {
            const float Dn = dmax; const int ucl = o->ucl ? o->ucl : o->cl, ujs = o->ujs ? o->ujs : o->js, ucs = o->ucs ? o->ucs : o->cs, uom = o->uomax ? o->uomax : o->omax;
            const float of = td_align(t, mv->D, Dn - (float)uom, ucl, ujs, ucs, uom); td_start(t, Dn - (float)uom + of, o->L, 0);
        }
    }
    if ((t->macs_cnt++ & 63) == 63) { if (t->macs_blk > t->macs_max) t->macs_max = t->macs_blk; t->macs_blk = 0; }
    return y;
}
/* A cascade's second stage while its ratio is 1 (the shift is within +-12 st): it only delays by d0, so it need not run. td_relaxed: one fully faded voice at d0. td_relax: crossfade the voice back to d0 (once the ratio is 1 it would keep whatever delay it had). td_feed: the idle stage's sample (history kept, a plain read at d0) */
static inline int td_relaxed(const td_t *t)
{
    int n = 0, k = 0; for (int i = 0; i < TD_NV; i++) if (t->v[i].on) { n++; k = i; }
    return n == 1 && t->v[k].x >= 1.0f && t->v[k].g1 >= 1.0f && t->v[k].g0 >= 1.0f && t->v[k].D == (float)t->o.d0;
}
static inline void td_relax(td_t *t)
{
    int n = 0; for (int i = 0; i < TD_NV; i++) n += t->v[i].on;
    if (n == 1) td_start(t, (float)t->o.d0, 512, 0);
}
static inline float td_feed(td_t *t, float x)
{
    t->buf[t->w & (TD_N - 1)] = x; t->w++; td_rebase(t);
    return t->buf[(t->w - t->o.d0) & (TD_N - 1)];
}
/* ---- lab hooks (tools/research/wp10/ps_lab.c) ---- */
#ifdef LAB_OPT
static td_t TD, TD2; static td_opt_t TDO; static double TD_ST; static int TD_CASC;
static size_t td_lab_init(const cfg_t *c)
{
    td_defaults(&TDO); TD_ST = c->st;
    TDO.W = (int)lab_opt(c, "W", TDO.W); TDO.L = (int)lab_opt(c, "L", TDO.W / 2); TDO.Lon = (int)lab_opt(c, "Lon", TDO.Lon); TDO.d0 = (int)lab_opt(c, "d0", TDO.d0);
    TDO.ucl = (int)lab_opt(c, "ucl", 0); TDO.ujs = (int)lab_opt(c, "ujs", 0); TDO.ucs = (int)lab_opt(c, "ucs", 0); TDO.uomax = (int)lab_opt(c, "uomax", 0); TDO.ulead = (int)lab_opt(c, "ulead", TDO.ulead); TDO.uL = (int)lab_opt(c, "uL", 0);
    TDO.omin = (int)lab_opt(c, "omin", TDO.omin); TDO.omax = (int)lab_opt(c, "omax", TDO.omax); TDO.cl = (int)lab_opt(c, "cl", TDO.cl); TDO.js = (int)lab_opt(c, "js", TDO.js);
    TDO.cs = (int)lab_opt(c, "cs", TDO.cs); TDO.herm = (int)lab_opt(c, "herm", TDO.herm); TDO.refine = (int)lab_opt(c, "refine", TDO.refine);
    TDO.onset = (int)lab_opt(c, "onset", TDO.onset); TDO.aa = (int)lab_opt(c, "aa", TDO.aa); TDO.mode = (int)lab_opt(c, "mode", TDO.mode);
    TDO.pen = (float)lab_opt(c, "pen", TDO.pen); TDO.lead = (int)lab_opt(c, "lead", TDO.lead); TDO.jsc = (int)lab_opt(c, "jsc", TDO.jsc); TDO.leadgeo = (int)lab_opt(c, "leadgeo", TDO.leadgeo); TDO.bud = (int)lab_opt(c, "bud", TDO.bud); TDO.trk = (int)lab_opt(c, "trk", TDO.trk);
    TDO.dsoft = (int)lab_opt(c, "dsoft", 0); TDO.rehold = (int)lab_opt(c, "rehold", TDO.rehold); TDO.lmin = (int)lab_opt(c, "lmin", 0); TDO.cthr = (float)lab_opt(c, "cthr", TDO.cthr); TDO.onth = (float)lab_opt(c, "onth", TDO.onth); TDO.onfloor = (float)lab_opt(c, "onfloor", TDO.onfloor); TDO.Dr = (int)lab_opt(c, "Dr", TDO.Dr); TDO.hold = (int)lab_opt(c, "hold", TDO.hold);
    TD_CASC = (int)lab_opt(c, "casc", 0);
    if (TD_CASC) { const double s1 = c->st > 12 ? 12 : c->st; td_opt_t o2 = TDO; o2.ucl = (int)lab_opt(c, "s2ucl", o2.ucl); o2.ujs = (int)lab_opt(c, "s2ujs", o2.ujs); o2.ucs = (int)lab_opt(c, "s2ucs", o2.ucs); o2.uomax = (int)lab_opt(c, "s2uomax", o2.uomax); o2.ulead = (int)lab_opt(c, "s2ulead", o2.ulead); o2.uL = (int)lab_opt(c, "s2uL", o2.uL);
        td_init(&TD, s1, &TDO); td_init(&TD2, c->st - s1, &o2); return 2 * sizeof(td_t); }   /* WHAMMY beyond +-12 st: two stages in series */
    td_init(&TD, c->st, &TDO); return sizeof(td_t);
}
static void td_lab_run(const float *x, float *y, int n) { for (int i = 0; i < n; i++) y[i] = TD_CASC ? td_sample(&TD2, td_sample(&TD, x[i])) : td_sample(&TD, x[i]); }
#endif
#endif
