/* v101: SFX ACOUSTIC SIM (engine/px_acsim.h): the catalogue, each stage's effect, bounded and silent output, no click on a model change.
 * A synthetic pluck stands in for a guitar note: harmonics of f0 at 1/k, each decaying as an electric string does (the lows slower). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "px_dsp.c"
static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)
#define FS 44100.0f
enum { N = 44100 * 2 };
static float x[N], y[N], z[N];
static void sim(px_preset_t *p, int pu, int mo, int body, int top, int lv)
{
    px_preset_base(p); for (int k = 0; k < PX_NBLK; k++) p->on[k] = 0;
    p->on[PX_B_SFX] = 1; p->type[PX_B_SFX] = PX_SFX_ACSIM;
    p->p[PX_B_SFX][0] = (uint8_t)pu; p->p[PX_B_SFX][1] = (uint8_t)mo; p->p[PX_B_SFX][2] = (uint8_t)body; p->p[PX_B_SFX][3] = (uint8_t)top; p->p[PX_B_SFX][4] = (uint8_t)lv;
}
static void render(const px_preset_t *p, const float *in, float *out, int n)
{
    static px_engine e; px_engine_init(&e, FS); px_engine_set(&e, p);
    for (int at = 0; at + 64 <= n; at += 64) px_engine_process(&e, in + at, out + at, 64);
}
static float mag(const float *s, int n, float hz)
{
    double re = 0, im = 0; for (int i = 0; i < n; i++) { const double w = 6.283185307179586 * hz * i / FS; re += s[i] * cos(w); im += s[i] * sin(w); }
    return (float)(sqrt(re * re + im * im) * 2.0 / n);
}
static float gain_db(const px_preset_t *p, float hz, float amp)
{
    for (int i = 0; i < 44100; i++) x[i] = amp * sinf(6.2831853f * hz * (float)i / FS);
    render(p, x, y, 44100);
    return 20.0f * log10f(mag(y + 22050, 22050, hz) / amp + 1e-9f);
}
static float mid_db(const px_preset_t *p)   /* 800 .. 1250 Hz, power-averaged: the body tail's fine comb teeth average out, as they do by ear */
{
    float e = 0.0f;
    for (int i = 0; i < 9; i++) e += powf(10.0f, gain_db(p, 800.0f * powf(1.25f / 0.8f, (float)i / 8.0f), 0.05f) / 10.0f);
    return 10.0f * log10f(e / 9.0f);
}
static void pluck(float *s, int at, float f0, float amp)   /* adds a note at sample at */
{
    for (int k = 1; k * f0 < 9000.0f; k++) {
        const float f = k * f0, tau = f < 250 ? 2.5f : f < 1200 ? 1.8f : f < 3500 ? 0.9f : 0.5f;
        for (int i = at; i < N; i++) { const float t = (float)(i - at) / FS; s[i] += amp / (float)k * expf(-t / tau) * sinf(6.2831853f * f * t); }
    }
}
static float hp_energy(const float *s, int a, int b, float fc)   /* energy above fc (a one-pole high-pass, four times: 24 dB / octave, so the body's
                                                                  * strong low modes (take 4: +20 dB near 200 Hz) do not leak into it) */
{
    const float k = expf(-6.2831853f * fc / FS); float l[4] = {0, 0, 0, 0}; double e = 0;
    for (int i = (a > 2000 ? a - 2000 : 0); i < b; i++) {
        float h = s[i];
        for (int j = 0; j < 4; j++) { l[j] = h + (l[j] - h) * k; h -= l[j]; }
        if (i >= a) e += h * h;
    }
    return (float)e;
}
static float lp_energy(const float *s, int a, int b, float fc)
{
    const float k = expf(-6.2831853f * fc / FS); float l1 = 0, l2 = 0; double e = 0;
    for (int i = (a > 2000 ? a - 2000 : 0); i < b; i++) { l1 = s[i] + (l1 - s[i]) * k; l2 = l1 + (l2 - l1) * k; if (i >= a) e += l2 * l2; }
    return (float)e;
}
#define DB(v) (10.0f * log10f((v) + 1e-20f))
int main(void)
{
    px_preset_t p, q;
    char buf[8];
    CHECK(!strcmp(px_type_name(PX_B_SFX, PX_SFX_ACSIM), "ACOUSTIC SIM") && px_nparams(PX_B_SFX, PX_SFX_ACSIM) == 5 && !px_type_retired(PX_B_SFX, PX_SFX_ACSIM), "catalogue");
    CHECK(px_param_text(PX_B_SFX, PX_SFX_ACSIM, 0, 0, buf) && !strcmp(buf, "PIEZO"), "BLEND 0 = PIEZO (%s)", buf);
    CHECK(px_param_text(PX_B_SFX, PX_SFX_ACSIM, 0, 100, buf) && !strcmp(buf, "MIC"), "BLEND 100 = MIC (%s)", buf);
    CHECK(px_param_text(PX_B_SFX, PX_SFX_ACSIM, 1, 100, buf) && !strcmp(buf, "JUMBO"), "MODEL 100 = JUMBO (%s)", buf);
    { uint8_t d[5]; px_type_defaults(PX_B_SFX, PX_SFX_ACSIM, d); CHECK(d[0] == 100 && d[1] == 0 && d[2] == 50 && d[3] == 50 && d[4] == 50, "defaults MIC, DREAD, 50, 50, 0 dB"); }
    /* the static response (a steady sine is never damped: its level is its own reference) */
    sim(&p, 100, 0, 50, 50, 50);
    { const float g1k = gain_db(&p, 1000, 0.05f), g40 = gain_db(&p, 30, 0.05f), g15k = gain_db(&p, 16000, 0.05f), g10k = gain_db(&p, 9000, 0.05f);
      printf("MIC / DREAD: 30 Hz %.1f, 1 kHz %.1f, 9 kHz %.1f, 16 kHz %.1f dB\n", g40, g1k, g10k, g15k);
      CHECK(g40 < g1k - 8.0f, "conditioning high-pass: 30 Hz %.1f", g40); CHECK(g15k < g10k - 3.0f, "conditioning low-pass: 16 kHz %.1f", g15k);
      CHECK(g10k - g1k < 14.0f, "the top lift stays regularised: 9 kHz %.1f over 1 kHz", g10k - g1k); }
    {   /* BODY: the air mode of each model rises with it, the 1 kHz region moves little (the top mode's skirt and the tail add up to 3.5 dB there, as the
         * measured body does) */
        static const float AIR[3] = {228.0f, 255.0f, 205.0f};   /* (each model's top mode, its largest) */
        for (int m = 0; m < 3; m++) {
            sim(&p, 100, m * 50, 0, 50, 50); const float a0 = gain_db(&p, AIR[m], 0.05f), k0 = mid_db(&p);
            sim(&p, 100, m * 50, 100, 50, 50); const float a1 = gain_db(&p, AIR[m], 0.05f), k1 = mid_db(&p);
            printf("model %d BODY 0 -> 100: %.0f Hz %.1f -> %.1f, 0.8..1.25 kHz %.1f -> %.1f dB\n", m, AIR[m], a0, a1, k0, k1);
            CHECK(a1 > a0 + 4.0f && fabsf(k1 - k0) < 3.5f, "BODY sets the modes (model %d)", m);
        }
    }
    {   /* BLEND (take 6): the piezo side has no body, the mic side has it; the two sit within a few dB of each other on a strum, above 300 Hz */
        static float bx[N], by[N];
        float air[2], mid[2], lv[2];
        memset(bx, 0, sizeof bx); pluck(bx, 0, 82.4f, 0.02f); pluck(bx, 220, 123.5f, 0.02f); pluck(bx, 440, 164.8f, 0.02f); pluck(bx, 660, 246.9f, 0.02f);
        for (int k = 0; k < 2; k++) {
            sim(&p, k ? 100 : 0, 0, 50, 50, 50); air[k] = gain_db(&p, 228.0f, 0.05f); mid[k] = mid_db(&p);
            render(&p, bx, by, N); lv[k] = DB(hp_energy(by, 0, N, 300.0f));   /* weighted as the ear does (take 7): raw RMS is the body's lows */
        }
        printf("BLEND PIEZO / MIC: 228 Hz over 0.8..1.25 kHz %.1f / %.1f dB; strum level %.1f / %.1f dB\n", air[0] - mid[0], air[1] - mid[1], lv[0], lv[1]);
        CHECK(air[1] - mid[1] > air[0] - mid[0] + 4.0f, "MIC has the body, PIEZO not: %.1f against %.1f", air[1] - mid[1], air[0] - mid[0]);
        CHECK(fabsf(lv[1] - lv[0]) < 3.0f, "PIEZO and MIC levels matched: %.1f against %.1f", lv[0], lv[1]);
    }
    {   /* DECAY: the upper bands of a pluck die away faster than the input's, the lows less so */
        memset(x, 0, sizeof x); pluck(x, 0, 196.0f, 0.05f);   /* (a guitar's level: louder, the body's +20 dB near 200 Hz reaches the output limiter) */
        sim(&p, 100, 0, 50, 50, 50); render(&p, x, y, N);
        const int a0 = 2205, a1 = 13230, b0 = 44100, b1 = 57330;   /* 0.05..0.3 s against 1.0..1.3 s */
        const float hi_in = DB(hp_energy(x, b0, b1, 1500)) - DB(hp_energy(x, a0, a1, 1500)), hi_out = DB(hp_energy(y, b0, b1, 1500)) - DB(hp_energy(y, a0, a1, 1500));
        const float lo_in = DB(lp_energy(x, b0, b1, 200)) - DB(lp_energy(x, a0, a1, 200)), lo_out = DB(lp_energy(y, b0, b1, 200)) - DB(lp_energy(y, a0, a1, 200));
        printf("decay over 0.95 s: above 1.5 kHz in %.1f out %.1f dB; below 200 Hz in %.1f out %.1f dB\n", hi_in, hi_out, lo_in, lo_out);
        CHECK(hi_out < hi_in - 4.0f, "the upper bands are damped: %.1f against %.1f", hi_out, hi_in);
        CHECK(lo_out < lo_in - 0.5f && (lo_in - lo_out) < (hi_in - hi_out), "the lows damped less: %.1f against %.1f", lo_in - lo_out, hi_in - hi_out);
    }
    {   /* ATTACK: TOP raises the upper bands' onset against their sustain */
        memset(x, 0, sizeof x); pluck(x, 4410, 330.0f, 0.05f);   /* (a guitar's level: louder reaches the output limiter) */
        float r[2];
        for (int k = 0; k < 2; k++) { sim(&p, 100, 0, 50, k ? 100 : 0, 50); render(&p, x, y, 22050); r[k] = DB(hp_energy(y, 4410, 4410 + 441, 1500)) - DB(hp_energy(y, 4410 + 4410, 4410 + 8820, 1500)); }
        printf("onset (10 ms) against 100..200 ms above 1.5 kHz: TOP 0 %.1f, TOP 100 %.1f dB\n", r[0], r[1]);
        CHECK(r[1] > r[0] + 1.5f, "TOP shapes the attack: %.1f against %.1f", r[1], r[0]);
    }
    {   /* a quieter note after a loud strum is not held under */
        memset(x, 0, sizeof x); memset(z, 0, sizeof z);
        pluck(x, 0, 110.0f, 0.3f); pluck(x, 26460, 392.0f, 0.06f); pluck(z, 26460, 392.0f, 0.06f);
        sim(&p, 100, 0, 50, 50, 50); render(&p, x, y, N);
        static float y2[N]; render(&p, z, y2, N);
        const float with = mag(y + 26460 + 2205, 8820, 392.0f), alone = mag(y2 + 26460 + 2205, 8820, 392.0f);
        printf("a note 14 dB quieter 0.6 s after a loud one: %.1f dB against alone\n", 20.0f * log10f(with / alone));
        CHECK(with > alone * 0.5f, "not held under: %.1f dB", 20.0f * log10f(with / alone));
    }
    {   /* continuous playing does not sink: notes every 0.15 .. 0.4 s over ringing strings for 8 s; the bands above 1.2 kHz in seconds 6 .. 8
         * against second 1, out less in (take 1 sank 8 .. 10 dB: its attack detector missed notes played over ringing strings) */
        enum { M = 44100 * 8 };
        static float cx[M], cy[M];
        static const float NOTES[9] = {82.4f, 110.0f, 146.8f, 196.0f, 246.9f, 329.6f, 130.8f, 164.8f, 220.0f};
        unsigned rs = 3u;
        for (int t = 11025; t < M - 4410; ) {
            rs = rs * 1103515245u + 12345u; const float f0 = NOTES[(rs >> 16) % 9u], amp = 0.03f + 0.02f * (float)((rs >> 8) & 255u) / 255.0f;
            for (int k = 1; k * f0 < 9000.0f; k++) {
                const float f = k * f0, tau = f < 250 ? 2.5f : f < 1200 ? 1.8f : f < 3500 ? 0.9f : 0.5f;
                for (int i = t; i < M && i < t + 44100 * 3; i++) { const float tt = (float)(i - t) / FS; cx[i] += amp / (float)k * expf(-tt / tau) * sinf(6.2831853f * f * tt); }
            }
            rs = rs * 1103515245u + 12345u; t += 6615 + (int)((rs >> 8) % 11025u);
        }
        sim(&p, 100, 0, 50, 50, 50); render(&p, cx, cy, M);
        const float early = DB(hp_energy(cy, 44100, 88200, 1200)) - DB(hp_energy(cx, 44100, 88200, 1200));
        const float late = DB(hp_energy(cy, 264600, 352800, 1200)) - DB(hp_energy(cx, 264600, 352800, 1200));
        printf("continuous playing above 1.2 kHz, out less in: second 1 %.1f, seconds 6..8 %.1f dB\n", early, late);
        CHECK(late > early - 4.0f, "continuous playing does not sink: %.1f against %.1f", late, early);
    }
    {   /* steady strumming does not sink: an E major chord every 0.5 s for 8 s, down (6 strings) and up (top 3) in turn, unevenly hard, the strings
         * left ringing; the whole band and above 1.2 kHz in seconds 6 .. 8 against second 1, out less in (take 2 sank 4 .. 9 dB on this and on
         * the owner's DI: each strum topped the last one's falling peak by only a dB) */
        enum { M = 44100 * 8 };
        static float cx[M], cy[M];
        static const float CH[6] = {82.4f, 123.5f, 164.8f, 207.7f, 246.9f, 329.6f};
        unsigned rs = 3u; int n = 0;
        memset(cx, 0, sizeof cx);
        for (int t = 4410; t < M - 4410; t += 22050, n++) {
            rs = rs * 1103515245u + 12345u; const float g = 0.6f + 0.4f * (float)((rs >> 8) & 255u) / 255.0f;
            const int up = n & 1;
            for (int j = 0, s6 = up ? 3 : 0; s6 < 6; j++, s6++) {
                const int at = t + j * 220;   /* a strum over 30 ms */
                for (int k = 1; k * CH[s6] < 9000.0f; k++) {
                    const float f = k * CH[s6], tau = f < 250 ? 2.5f : f < 1200 ? 1.8f : f < 3500 ? 0.9f : 0.5f;
                    for (int i = at; i < M && i < at + 44100 * 3; i++) { const float tt = (float)(i - at) / FS; cx[i] += 0.012f * g / (float)k * expf(-tt / tau) * sinf(6.2831853f * f * tt + (float)s6); }
                }
            }
        }
        sim(&p, 100, 0, 50, 50, 50); render(&p, cx, cy, M);
        const float e1 = DB(hp_energy(cy, 44100, 88200, 20)) - DB(hp_energy(cx, 44100, 88200, 20)), e3 = DB(hp_energy(cy, 264600, 352800, 20)) - DB(hp_energy(cx, 264600, 352800, 20));
        const float h1 = DB(hp_energy(cy, 44100, 88200, 1200)) - DB(hp_energy(cx, 44100, 88200, 1200)), h3 = DB(hp_energy(cy, 264600, 352800, 1200)) - DB(hp_energy(cx, 264600, 352800, 1200));
        printf("steady strumming, out less in: all second 1 %.1f, seconds 6..8 %.1f dB; above 1.2 kHz %.1f, %.1f dB\n", e1, e3, h1, h3);
        CHECK(e3 > e1 - 2.0f && h3 > h1 - 2.0f, "steady strumming does not sink: %.1f against %.1f, above 1.2 kHz %.1f against %.1f", e3, e1, h3, h1);
    }
    /* bounded, finite, silent for every blend and model, settings at the ends */
    for (int pu = 0; pu < 3; pu++) for (int mo = 0; mo < 3; mo++) for (int e = 0; e < 2; e++) {
        sim(&p, pu * 50, mo * 50, e ? 100 : 0, e ? 100 : 0, 100);
        for (int i = 0; i < N; i++) x[i] = 0.9f * sinf(6.2831853f * 98.0f * (float)i / FS) + 0.3f * (float)((i * 1103515245u + 12345u) >> 16 & 0xFF) / 255.0f - 0.15f;
        render(&p, x, y, N);
        float mx = 0; int fin = 1; for (int i = 0; i < N; i++) { if (!isfinite(y[i])) fin = 0; if (fabsf(y[i]) > mx) mx = fabsf(y[i]); }
        CHECK(fin && mx < 30.0f, "blend %d model %d ends %d: finite, peak %.2f", pu, mo, e, mx);
        memset(x, 0, sizeof x); render(&p, x, y, N); mx = 0; for (int i = 22050; i < N; i++) if (fabsf(y[i]) > mx) mx = fabsf(y[i]);
        CHECK(mx < 1e-4f, "blend %d model %d: silence in, %.6f out", pu, mo, mx);
    }
    {   /* no click on a MODEL / BLEND change (px_engine_knobs, as the knob does) */
        static px_engine e; sim(&p, 100, 0, 50, 50, 50); q = p; q.p[PX_B_SFX][0] = 0; q.p[PX_B_SFX][1] = 100; q.p[PX_B_SFX][2] = 90;
        for (int i = 0; i < N; i++) x[i] = 0.08f * sinf(6.2831853f * 196.0f * (float)i / FS);
        px_engine_init(&e, FS); px_engine_set(&e, &p);
        for (int at = 0; at + 64 <= N; at += 64) { if (at == 44100 / 64 * 64) px_engine_knobs(&e, &q); px_engine_process(&e, x + at, y + at, 64); }
        float ref = 0, jmp = 0; for (int i = 4000; i < N; i++) { const float d = fabsf(y[i] - y[i - 1]); if (i < 44000) { if (d > ref) ref = d; } else if (i < 50000 && d > jmp) jmp = d; }
        printf("model change: largest step %.4f against %.4f before\n", jmp, ref);
        CHECK(jmp < ref * 3.0f + 0.02f, "no click on a model change: step %.3f against %.3f", jmp, ref);
    }
    {
        static px_engine e;
        float in[64], out[64];
        sim(&p, 100, 0, 50, 0, 50);
        px_engine_init(&e, FS);
        px_engine_set(&e, &p);
        for (int block = 0; block < 90; ++block) {
            for (int k = 0; k < 64; ++k)
                in[k] = 0.075f * sinf(6.2831853f * 196.0f * (block * 64 + k) / FS);
            if (block == 64 || block == 66 || block == 68) {
                p.p[PX_B_SFX][1] = block == 64 ? 100 : block == 66 ? 0 : 50;
                px_engine_knobs(&e, &p);
                CHECK(e.as.model == 0, "MODEL edits do not switch a running tail immediately");
            }
            px_engine_process(&e, in, out, 64);
            if (block <= 67) CHECK(e.as.model == 0, "MODEL reversal cancels the pending switch");
        }
        CHECK(e.as.model == 1 && e.as.model_gain == 1.0f, "MODEL reaches the latest target and returns to full wet");
        const float shelf = e.as.voice.rs[2].b0;
        p.p[PX_B_SFX][3] = 100;
        px_engine_knobs(&e, &p);
        CHECK(e.as.voice.rs[2].b0 == shelf, "TOP edit leaves the current filter coefficient in place");
        px_engine_process(&e, in, out, 64);
        const float mid = e.as.voice.rs[2].b0;
        CHECK(mid != shelf && mid != e.as.target.rs[2].b0, "TOP glides through intermediate coefficients");
        p.p[PX_B_SFX][3] = 25;
        px_engine_knobs(&e, &p);
        CHECK(e.as.voice.rs[2].b0 == mid, "TOP reversal starts from the current coefficient");
        for (int block = 0; block < 16; ++block) px_engine_process(&e, in, out, 64);
        CHECK(e.as.top_left == 0 && e.as.voice.rs[2].b0 == e.as.target.rs[2].b0
              && e.as.voice.tmax[2] == e.as.target.tmax[2],
              "TOP settles exactly at the latest filter and attack settings");
    }
    printf(bad ? "acsim_test: %d FAILED\n" : "acsim_test: ok\n", bad);
    return bad != 0;
}
