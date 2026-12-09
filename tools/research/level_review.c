/* SPDX-License-Identifier: GPL-3.0-only
 * Level review (v107): every live type of every block, on the five bundled guitar loops (assets/loops, at the pedal's level x0.15), BS.1770 loudness
 * (the helpers of level_audit.c).
 *   cc -O2 -Iengine -Itools/research tools/research/level_review.c engine/px_dsp.c firmware/px_math.c -lm -o build/level_review
 *   build/level_review [BLOCK]  > review.csv          (BLOCK: one block's label, e.g. SYN, to run blocks in parallel)
 * Two kinds of row:
 *   type,BLK,id,name,-,-,db,peak            the type at the settings it starts with (px_type_defaults), dB against the loop with the block off
 *   knob,BLK,id,name,k,KNOB,v0..v100,tone   one setting swept 0 25 50 75 100 (the others at the defaults): dB against the defaults at each step, and
 *                                           "tone": the largest change of the spectrum's shape over the sweep (octave bands 125 Hz .. 8 kHz, loudness taken out), dB
 * tools/research/level_review.py turns them into engine/px_trim.h (the types' trims, at their defaults) and engine/px_level_law.h (the level knobs' laws). */
#define main level_audit_main
#include "level_audit.c"
#undef main

static const char *LOOPS[5] = {"arpeggio", "chords", "chug", "lead", "riff"};
static float *in[5], *buf; static int len[5]; static double lo[5];

/* the shape of the spectrum: 7 octave bands (125 Hz .. 8 kHz), each in dB against the mean of the 7 (so a level change does not count) */
static void shape(const float *x, int n, double *db)
{
    static const double F[7] = {125, 250, 500, 1000, 2000, 4000, 8000};
    double e[7], m = 0;
    for (int b = 0; b < 7; b++) {                      /* a band-pass biquad (RBJ, Q 1.4) per octave */
        const double w = 2 * M_PI * F[b] / SR, al = sin(w) / (2 * 1.4), a0 = 1 + al;
        const double bb[3] = {al / a0, 0, -al / a0}, aa[3] = {1, -2 * cos(w) / a0, (1 - al) / a0};
        double *y = malloc(sizeof(double) * (size_t)n); biquad(bb, aa, x, y, n);
        double s = 0; for (int i = 0; i < n; i++) s += y[i] * y[i];
        e[b] = 10 * log10(s / n + 1e-20); m += e[b] / 7; free(y);
    }
    for (int b = 0; b < 7; b++) db[b] = e[b] - m;
}
/* the mean loudness against the block off over the five loops, and the spectrum's shape over all five (summed) */
static double measure(const px_preset_t *p, double *sh, double *peak)
{
    double d = 0, s[7] = {0}, sec = 0;
    if (peak) *peak = -99;
    for (int l = 0; l < 5; l++) {
        render(p, in[l], buf, len[l], &sec);
        d += (lufs(buf, len[l]) - lo[l]) / 5;
        if (sh) { double t[7]; shape(buf, len[l], t); for (int b = 0; b < 7; b++) s[b] += t[b] / 5; }
        if (peak) { float pk = 0; for (int i = 0; i < len[l]; i++) if (fabsf(buf[i]) > pk) pk = fabsf(buf[i]); if (20 * log10(pk + 1e-9) > *peak) *peak = 20 * log10(pk + 1e-9); }
    }
    if (sh) for (int b = 0; b < 7; b++) sh[b] = s[b];
    return d;
}
static void preset_with(px_preset_t *p, int b, int t, const uint8_t *q)
{
    memset(p, 0, sizeof *p); px_order_default(p->order); p->patch_volume = 50;
    p->on[b] = 1; p->type[b] = (uint8_t)t; for (int k = 0; k < PX_NPAR; k++) p->p[b][k] = q[k];
}
int main(int argc, char **argv)
{
    const char *only = argc > 1 ? argv[1] : 0;
    int mx = 0;
    for (int l = 0; l < 5; l++) {
        char path[128]; snprintf(path, sizeof path, "assets/loops/%s.wav", LOOPS[l]);
        in[l] = load(path, &len[l]); if (!in[l]) { fprintf(stderr, "no %s\n", path); return 1; }
        for (int i = 0; i < len[l]; i++) in[l][i] *= 0.15f;
        if (len[l] > mx) mx = len[l];
    }
    buf = malloc(sizeof(float) * (size_t)mx);
    px_preset_t p; double dummy = 0;
    memset(&p, 0, sizeof p); px_order_default(p.order); p.patch_volume = 50;
    for (int l = 0; l < 5; l++) { render(&p, in[l], buf, len[l], &dummy); lo[l] = lufs(buf, len[l]); }
    for (int b = 1; b < PX_NBLK; b++) {
        if (only && strcmp(only, px_block_label(b))) continue;
        for (int t = 0; t < px_ntypes(b); t++) {
            if (px_type_retired(b, t) || !px_type_name(b, t)[0]) continue;
            uint8_t q[PX_NPAR]; px_type_defaults(b, t, q);
            double s0[7], pk; preset_with(&p, b, t, q);
            const double d0 = measure(&p, s0, &pk);
            printf("type,%s,%d,%s,-,-,%.2f,%.1f\n", px_block_label(b), t, px_type_name(b, t), d0, pk); fflush(stdout);
            for (int k = 0; k < px_nparams(b, t); k++) {
                double v[5], tone = 0;
                for (int i = 0; i < 5; i++) {
                    uint8_t r[PX_NPAR]; memcpy(r, q, sizeof r); r[k] = (uint8_t)(i * 25);
                    double s[7]; preset_with(&p, b, t, r);
                    v[i] = measure(&p, s, 0) - d0;
                    double dev = 0; for (int c = 0; c < 7; c++) if (fabs(s[c] - s0[c]) > dev) dev = fabs(s[c] - s0[c]);
                    if (dev > tone) tone = dev;
                }
                printf("knob,%s,%d,%s,%d,%s,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f\n", px_block_label(b), t, px_type_name(b, t), k, px_param_name(b, t, k), v[0], v[1], v[2], v[3], v[4], tone);
                fflush(stdout);
            }
        }
    }
    return 0;
}
