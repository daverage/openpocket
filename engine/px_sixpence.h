/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SIXPENCE: circuit-informed behavioural model of buffered TL082 boost.
 * Fitted to the owner's 16 nonzero control combinations and bypass.
 * Calibration provisionally maps engine +/-0.5 to capture +/-1.0.
 * Two pre-clip HP poles, asymmetric rail clipping, two post-clip LP poles,
 * volume-dependent loading and independent gain/output. No iterative solve.
 * All transcendental operations outside the sample loop. */
#ifndef PX_SIXPENCE_H
#define PX_SIXPENCE_H
#include <math.h>
#include <stdint.h>
#ifndef PX6_OUTPUT_SCALE
#define PX6_OUTPUT_SCALE 1.0f /* capture-relative calibration, not unity loudness */
#endif
#ifndef PX6_INPUT_SCALE
#define PX6_INPUT_SCALE 1.0f /* adjust if actual converter calibration differs */
#endif
typedef struct { float drive, level, lp1, lp2; } px6_controls;
typedef struct {
    float sr, glide, hp1, hp2, dc;
    float h1, h2, l1, l2, d;
    px6_controls cur, target;
    unsigned fade;
} px_sixpence;
static inline float px6_pole(float sr, float hz) {
    float w = 3.14159265359f * hz / sr;
    float g = sinf(w) / cosf(w);
    return g / (1.0f + g);
}
static inline float px6_lp(float x, float k, float *s) {
    const float v = (x - *s) * k, y = *s + v;
    *s = y + v;
    return y;
}
/* Same shape-preserving cubic control approach as Range Master. */
static inline float px6_curve(uint8_t q, const float *v, const float *m) {
    const float p = (q > 100 ? 100 : q) * .04f;
    const unsigned i = p >= 4 ? 3 : (unsigned)p;
    const float t = p - i, u = 1.0f-t;
    return v[i]*u*u*(1+2*t) + v[i+1]*t*t*(1+2*u) + t*u*(m[i]*u-m[i+1]*t);
}
static inline float px6_mag(float sr, float hz, float f, int high) {
    float a = 3.14159265359f * hz/sr, b = 3.14159265359f * f/sr;
    float p = sinf(a)/cosf(a), w = sinf(b)/cosf(b);
    return (high ? w : p) / sqrtf(p*p+w*w);
}
static inline void px6_set(px_sixpence *s, float sr, uint8_t volume, uint8_t gain) {
    static const float gv[5] = {0, 11.24623f, 32.27290f, 51.50588f, 59.26404f};
    static const float gm[5] = {6.356f, 14.65f, 20.09f, 11.06f, 2.02f};
    static const float vv[5] = {0, .17919f, .45859f, .79783f, 1};
    static const float vm[5] = {.125f,.220f,.307f,.253f,.134f};
    static const float lpv[5] = {9683,9683,8591,9789,10730};
    static const float z[5] = {0};
    const int initial = s->sr != sr;
    if (initial) {
        *s = (px_sixpence){0}; s->sr=sr;
        s->glide=1.0f-expf(-100.0f/sr);
        s->hp1=px6_pole(sr,216.64f); s->hp2=px6_pole(sr,694.25f);
        s->dc=1.0f-expf(-6.2831853f*8.0f/sr);
    }
    /* Bilinear warping compensation at the upper pole; fitted values are
     * analogue-equivalent. Fit at 1 kHz preserves gain vs bypass. */
    float l2 = px6_curve(volume, lpv, z);
    /* Approximate warping correction at the two supported sample rates. */
    l2 *= sr <= 46000.0f ? .87f : .89f;
    if (l2 > 0.45f * sr) l2 = 0.45f * sr;
    const float l1=800.9f;
    const float pre=px6_mag(sr,216.64f,1000,1)*px6_mag(sr,694.25f,1000,1);
    const float post=px6_mag(sr,l1,1000,0)*px6_mag(sr,l2,1000,0);
    /* Rail values in the internal normalized pre-clip domain. The post
     * filter is normalized at 1 kHz, so V100 small signal gain is gv. */
    s->target=(px6_controls){PX6_INPUT_SCALE*px6_curve(gain,gv,gm)/pre,
        PX6_OUTPUT_SCALE*px6_curve(volume,vv,vm)/post,
        px6_pole(sr,l1),px6_pole(sr,l2)};
    if(initial) s->cur=s->target; else s->fade=(unsigned)(.10f*sr);
}
static inline float px6_clip(float x) {
    /* Near-hard rail limit: measured cleanup is highly linear. A narrow
     * C1 quadratic knee reduces the sharp corner without tanh coloration. */
    const float a=x<0?-x:x, r=x<0?.2158484f:.1966302f;
    const float k=.004f*r, start=r-k, end=r+k;
    float y;
    if(a<=start) return x;
    if(a>=end) y=r;
    else {const float d=a-start; y=a-d*d/(4.0f*k);}
    return x<0?-y:y;
}
static inline float px6_tick(px_sixpence *s, float x) {
    px6_controls *k=&s->cur;
    if(s->fade) {
        const float a=--s->fade?s->glide:1.0f;
        k->drive+=a*(s->target.drive-k->drive);
        k->level+=a*(s->target.level-k->level);
        k->lp1+=a*(s->target.lp1-k->lp1);
        k->lp2+=a*(s->target.lp2-k->lp2);
    }
    x-=px6_lp(x,s->hp1,&s->h1);
    x-=px6_lp(x,s->hp2,&s->h2);
    x=px6_clip(x*k->drive);
    x=px6_lp(x,k->lp1,&s->l1);
    x=px6_lp(x,k->lp2,&s->l2);
    s->d+=s->dc*(x-s->d);
    return (x-s->d)*k->level;
}
#endif
