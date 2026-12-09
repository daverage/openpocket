/* Range Master, Sixpence, EP Boost and Maximizer through the engine. Range Master's
 * clean EQ, control tapers and compression are checked against the pedal
 * measurements. The older circuit reference lives in pedals_core_test.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "px_dsp.c"
static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)
#define FS 44100.0f
enum { N = 44100 * 2 };
static float x[N], y[N], z[N], ya[N], yb[N], yc[N];
static int g_body, g_gain = 50;
static void preset(px_preset_t *p, int on, int volume, int pickup)
{
    px_preset_base(p); for (int k = 0; k < PX_NBLK; k++) p->on[k] = 0;
    p->on[PX_B_BST] = (uint8_t)on; p->type[PX_B_BST] = PX_BST_RANGEMASTER; p->p[PX_B_BST][0] = (uint8_t)volume; p->p[PX_B_BST][1] = (uint8_t)pickup; p->p[PX_B_BST][2] = (uint8_t)g_body; p->p[PX_B_BST][3] = (uint8_t)g_gain;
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
static void sine(float *o, int n, float hz, float amp) { for (int i = 0; i < n; i++) o[i] = amp * sinf(6.2831853f * hz * (float)i / FS); }
/* gain in dB of a sine through the stage (engine units), measured over whole cycles in the last second */
static float gain_db(float hz, float peak, int volume, int pickup, float *thd)
{
    px_preset_t p;
    sine(x, N, hz, peak);
    preset(&p, 1, volume, pickup);
    render(&p, x, y, N);
    const float a1 = mag(y + 44100, 44100, hz);
    if (thd) {
        float power = 0;
        for (int h = 2; h <= 5; ++h) {
            const float a = mag(y + 44100, 44100, h * hz);
            power += a * a;
        }
        *thd = 100 * sqrtf(power) / a1;
    }
    return 20.0f * log10f(a1 / peak);
}

/* ---- EP BOOST: an EP-3-style JFET stage (engine/px_pedals.h). Expectations are physical (a square-law JFET is even-order dominant; the source bypass sets the treble/bass gain) and the
 * documented level (GAIN 100, EARLY: slightly above unity), not a reference simulation: the Xotic's schematic is not published. ---- */
static void epreset(px_preset_t *p, int on, int gain, int voice)
{
    px_preset_base(p); for (int k = 0; k < PX_NBLK; k++) p->on[k] = 0;
    p->on[PX_B_BST] = (uint8_t)on; p->type[PX_B_BST] = PX_BST_EPBOOST; p->p[PX_B_BST][0] = (uint8_t)gain; p->p[PX_B_BST][1] = (uint8_t)voice;
}
static float epgain(float hz, float amp, int gain, int voice, float *h2, float *h3)
{
    px_preset_t p; sine(x, N, hz, amp); epreset(&p, 1, gain, voice); render(&p, x, y, N);
    const float a1 = mag(y + 44100, 44100, hz);
    if (h2) *h2 = 20.0f * log10f(mag(y + 44100, 44100, 2 * hz) / a1 + 1e-9f);
    if (h3) *h3 = 20.0f * log10f(mag(y + 44100, 44100, 3 * hz) / a1 + 1e-9f);
    return 20.0f * log10f(a1 / amp);
}
static int ep_tests(void)
{
    px_preset_t p; char b[8]; int before = bad;
    CHECK(px_type_retired(PX_B_BST, PX_BST_EPBOOST) == 0 && !strcmp(px_type_name(PX_B_BST, PX_BST_EPBOOST), "EP BOOST") && px_nparams(PX_B_BST, PX_BST_EPBOOST) == 2 && !strcmp(px_param_name(PX_B_BST, PX_BST_EPBOOST, 0), "GAIN") && !strcmp(px_param_name(PX_B_BST, PX_BST_EPBOOST, 1), "VOICE"), "EP BOOST: GAIN and VOICE");
    CHECK(px_param_text(PX_B_BST, PX_BST_EPBOOST, 1, 0, b) == 1 && !strcmp(b, "EARLY") && px_param_text(PX_B_BST, PX_BST_EPBOOST, 1, 100, b) == 1 && !strcmp(b, "FAT"), "VOICE reads EARLY .. FAT: '%s'", b);
    epreset(&p, 1, 100, 0); memset(x, 0, sizeof x); render(&p, x, y, N);
    { float m = 0; for (int i = N / 2; i < N; i++) m = fmaxf(m, fabsf(y[i])); CHECK(m < 1e-6f, "EP: silence in, silence out (%.2g)", m); }
    { const float g0 = epgain(1000, 0.0005f, 0, 0, 0, 0), g100 = epgain(1000, 0.0005f, 100, 0, 0, 0), g50 = epgain(1000, 0.0005f, 50, 0, 0, 0);
      CHECK(fabsf(g0) < 3.0f, "EP EARLY, GAIN 0 is unity at 1 kHz: a boost never cuts (%.2f dB)", g0);
      CHECK(g100 > 8.0f && g100 < 13.0f, "EP EARLY, GAIN 100 is about +10 dB at 1 kHz (%.2f dB)", g100);
      CHECK(g100 - g50 > 3.0f && g50 - g0 > 3.0f, "GAIN rises steadily: %.1f, %.1f, %.1f dB at 0, 50, 100", g0, g50, g100); }
    { const float lo = epgain(300, 0.0005f, 100, 0, 0, 0), hi = epgain(8000, 0.0005f, 100, 0, 0, 0); CHECK(hi - lo > 6.0f, "EARLY is the bright voicing: 8 kHz %.1f dB above 300 Hz (%.1f / %.1f)", hi - lo, hi, lo); }
    { const float e = epgain(300, 0.0005f, 100, 0, 0, 0) - epgain(8000, 0.0005f, 100, 0, 0, 0), f = epgain(300, 0.0005f, 100, 100, 0, 0) - epgain(8000, 0.0005f, 100, 100, 0, 0);
      CHECK(f - e > 3.0f, "FAT thickens: 300 Hz against 8 kHz is %.1f dB more than in EARLY (%.1f / %.1f)", f - e, f, e); }
    { float h2s, h2l, h3l; epgain(440, 0.005f, 0, 0, &h2s, 0); const float gl = epgain(440, 0.5f, 0, 0, &h2l, &h3l), gs = epgain(440, 0.005f, 0, 0, 0, 0);
      CHECK(h2l > h2s + 12.0f, "the distortion grows with the playing level: H2 %.1f dB at 0.005, %.1f dB at 0.5", h2s, h2l);
      CHECK(h2l > h3l + 5.0f, "even order dominates (square law): H2 %.1f, H3 %.1f dB at 0.5", h2l, h3l);
      CHECK(gs - gl > -0.3f, "no expansion when hard driven: gain %.2f dB small, %.2f dB at 0.5 (the 18 V stage stays nearly linear: degeneration leaves about a fifth of the swing at the gate)", gs, gl); }
    sine(x, N, 440.0f, 0.5f); epreset(&p, 1, 0, 0); render(&p, x, y, N);
    { double s2 = 0; float pk = 0, nk = 0; for (int i = 44100; i < N; i++) { s2 += y[i]; pk = fmaxf(pk, y[i]); nk = fminf(nk, y[i]); } s2 /= 44100.0;
      CHECK(fabs(s2) < 0.003, "EP: no DC (%.5f)", s2); CHECK(fabsf(pk + nk) > 0.01f * (pk - nk), "EP: asymmetric clipping (peaks %+.3f / %+.3f)", pk, nk); CHECK(pk < 1.0f, "EP: usable level when hard driven (peak %.3f)", pk); }
    for (int i = 0; i < N; i++) x[i] = ((i / 200) & 1) ? 1.0f : -1.0f; epreset(&p, 1, 100, 100); render(&p, x, y, N);
    { int fin = 1; float pk = 0; for (int i = 0; i < N; i++) { if (!isfinite(y[i])) fin = 0; pk = fmaxf(pk, fabsf(y[i])); } CHECK(fin && pk < 2.5f, "EP: a full-scale square is finite and bounded (peak %.3f)", pk); }
    { unsigned r = 3u; for (int i = 0; i < N; i++) { r = r * 1664525u + 1013904223u; x[i] = ((float)(r >> 9) / 4194304.0f - 1.0f) * 0.5f; } render(&p, x, y, N);
      int fin = 1; float pk = 0; for (int i = 0; i < N; i++) { if (!isfinite(y[i])) fin = 0; pk = fmaxf(pk, fabsf(y[i])); } CHECK(fin && pk < 2.5f, "EP: loud noise is finite and bounded (peak %.3f)", pk); }
    sine(x, N, 220.0f, 0.1f);
    {
        px_preset_t pa, pb; epreset(&pa, 1, 80, 20); epreset(&pb, 0, 80, 20); render(&pa, x, ya, N); render(&pb, x, yb, N);
        float sa = 0, sb = 0; for (int i = 44100; i < N; i++) { sa = fmaxf(sa, fabsf(ya[i] - ya[i - 1])); sb = fmaxf(sb, fabsf(yb[i] - yb[i - 1])); }
        px_engine e; px_engine_init(&e, FS); px_engine_set(&e, &pa);
        for (int at = 0; at + 64 <= N; at += 64) { if (at == 44100 + 64 * 7) px_engine_set(&e, &pb); if (at == 44100 + 64 * 400) px_engine_set(&e, &pa); px_engine_process(&e, x + at, yc + at, 64); }
        float worst = 0; for (int i = 44100; i < N; i++) worst = fmaxf(worst, fabsf(yc[i] - yc[i - 1]));
        CHECK(worst < 1.5f * fmaxf(sa, sb), "EP: switching off and on mid-note: no click (largest step %.4f, steady %.4f / %.4f)", worst, sa, sb);
        epreset(&pa, 1, 30, 0); epreset(&pb, 1, 100, 0); pb.p[PX_B_BST][3] = 75; render(&pa, x, ya, N); render(&pb, x, yb, N);
        sa = sb = 0; for (int i = 44100; i < N; i++) { sa = fmaxf(sa, fabsf(ya[i] - ya[i - 1])); sb = fmaxf(sb, fabsf(yb[i] - yb[i - 1])); }
        px_engine_init(&e, FS); px_engine_set(&e, &pa);
        for (int at = 0; at + 64 <= N; at += 64) { if (at == 44160) px_engine_knobs(&e, &pb); px_engine_process(&e, x + at, yc + at, 64); }
        worst = 0; for (int i = 44100; i < N; i++) worst = fmaxf(worst, fabsf(yc[i] - yc[i - 1]));
        CHECK(worst < 1.5f * fmaxf(sa, sb), "EP: a knob jump mid-note (GAIN 30 -> 100, VOICE 0 -> 100) glides: no click (largest step %.4f, steady %.4f / %.4f)", worst, sa, sb);
    }
    return bad - before;
}

/* ---- MAXIMIZER: the BBE process. Expected numbers are the REAL unit's measured magnitude response (the BBE 882i captures, offline: tools/research/pedals/bbe_measure.py) at settings
 * LO CONTOUR = PROCESS = 3, 5, 7, 10. The model is fitted to these (0.76 dB RMS), so this checks that the engine realises the fit; the knob split is an assumption. ---- */
static void bpreset(px_preset_t *p, int on, int lo, int proc)
{
    px_preset_base(p); for (int k = 0; k < PX_NBLK; k++) p->on[k] = 0;
    p->on[PX_B_BST] = (uint8_t)on; p->type[PX_B_BST] = PX_BST_MAXIMIZER; p->p[PX_B_BST][0] = (uint8_t)lo; p->p[PX_B_BST][1] = (uint8_t)proc;
}
static float bgain(float hz, float amp, int lo, int proc, float *h2)
{
    px_preset_t p; sine(x, N, hz, amp); bpreset(&p, 1, lo, proc); render(&p, x, y, N);
    const float a1 = mag(y + 44100, 44100, hz); if (h2) *h2 = 20.0f * log10f(mag(y + 44100, 44100, 2 * hz) / a1 + 1e-9f);
    return 20.0f * log10f(a1 / amp);
}
static int bbe_tests(void)
{
    px_preset_t p; int before = bad;
    CHECK(px_type_retired(PX_B_BST, PX_BST_MAXIMIZER) == 0 && !strcmp(px_type_name(PX_B_BST, PX_BST_MAXIMIZER), "MAXIMIZER") && px_nparams(PX_B_BST, PX_BST_MAXIMIZER) == 2 && !strcmp(px_param_name(PX_B_BST, PX_BST_MAXIMIZER, 0), "LO CONTOUR") && !strcmp(px_param_name(PX_B_BST, PX_BST_MAXIMIZER, 1), "PROCESS"), "MAXIMIZER: LO CONTOUR and PROCESS");
    { static const float hz[7] = {102.0f, 399.0f, 709.0f, 1015.0f, 2585.0f, 7071.0f, 11694.0f};
      static const float ref[4][7] = {{-0.5f, -1.4f, -1.6f, -1.5f, -0.2f, 1.1f, 1.2f}, {-0.4f, -2.6f, -3.0f, -2.7f, -0.6f, 1.6f, 1.8f}, {-0.2f, -4.5f, -5.6f, -4.9f, -1.0f, 1.8f, 2.2f}, {1.8f, -6.8f, -12.2f, -9.6f, -1.2f, 2.9f, 3.4f}};
      static const int set[4] = {30, 50, 70, 100};
      for (int s = 0; s < 4; s++) for (int k = 0; k < 7; k++) { const float g = bgain(hz[k], 0.05f, set[s], set[s], 0) - pxp_bbe_makeup_db((float)set[s], (float)set[s]), tol = ((k == 2 || k == 3) && s == 3) ? 3.0f : (k == 4 ? 2.6f : 2.0f);      /* the fit's worst points: the dip at 10/10 and a small notch at the 1.8 kHz crossover */
        CHECK(fabsf(g - ref[s][k]) < tol, "MAXIMIZER %d/%d at %.0f Hz: %.1f dB (makeup removed) against the real unit's %.1f dB", set[s] / 10, set[s] / 10, hz[k], g, ref[s][k]); } }
    { float h2; bgain(709.0f, 0.3f, 100, 100, &h2); CHECK(h2 < -80.0f, "linear: no harmonics at any level (H2 %.0f dB)", h2); }
    bpreset(&p, 1, 0, 0); sine(x, N, 440.0f, 0.2f); render(&p, x, y, N); { px_preset_t q = p; q.on[PX_B_BST] = 0; render(&q, x, z, N); }
    { float m = 0; for (int i = 0; i < N; i++) m = fmaxf(m, fabsf(y[i] - z[i])); CHECK(m < 1e-6f, "0 / 0 is exactly bypass (%.2g)", m); }
    { const float lo = bgain(60.0f, 0.05f, 100, 0, 0) - pxp_bbe_makeup_db(100, 0), flat = bgain(60.0f, 0.05f, 0, 0, 0); CHECK(lo - flat > 1.0f, "LO CONTOUR alone lifts the lows (%+.1f dB at 60 Hz)", lo - flat); }
    for (int i = 0; i < N; i++) x[i] = ((i / 200) & 1) ? 1.0f : -1.0f; bpreset(&p, 1, 100, 100); render(&p, x, y, N);
    { int fin = 1; float pk = 0; for (int i = 0; i < N; i++) { if (!isfinite(y[i])) fin = 0; pk = fmaxf(pk, fabsf(y[i])); } CHECK(fin && pk < 3.0f, "MAXIMIZER: a full-scale square is finite and bounded (peak %.2f)", pk); }
    sine(x, N, 220.0f, 0.1f);
    {
        px_preset_t pa, pb; bpreset(&pa, 1, 80, 80); bpreset(&pb, 0, 80, 80); render(&pa, x, ya, N); render(&pb, x, yb, N);
        float sa = 0, sb = 0; for (int i = 44100; i < N; i++) { sa = fmaxf(sa, fabsf(ya[i] - ya[i - 1])); sb = fmaxf(sb, fabsf(yb[i] - yb[i - 1])); }
        px_engine e; px_engine_init(&e, FS); px_engine_set(&e, &pa);
        for (int at = 0; at + 64 <= N; at += 64) { if (at == 44160 + 64 * 7) px_engine_set(&e, &pb); if (at == 44160 + 64 * 400) px_engine_set(&e, &pa); px_engine_process(&e, x + at, yc + at, 64); }
        float worst = 0; for (int i = 44100; i < N; i++) worst = fmaxf(worst, fabsf(yc[i] - yc[i - 1]));
        CHECK(worst < 1.5f * fmaxf(sa, sb), "MAXIMIZER: switching off and on mid-note: no click (largest step %.4f, steady %.4f / %.4f)", worst, sa, sb);
        bpreset(&pa, 1, 10, 10); bpreset(&pb, 1, 100, 0); pb.p[PX_B_BST][3] = 75; render(&pa, x, ya, N); render(&pb, x, yb, N);
        sa = sb = 0; for (int i = 44100; i < N; i++) { sa = fmaxf(sa, fabsf(ya[i] - ya[i - 1])); sb = fmaxf(sb, fabsf(yb[i] - yb[i - 1])); }
        px_engine_init(&e, FS); px_engine_set(&e, &pa);
        for (int at = 0; at + 64 <= N; at += 64) { if (at == 44160) px_engine_knobs(&e, &pb); px_engine_process(&e, x + at, yc + at, 64); }
        worst = 0; for (int i = 44100; i < N; i++) worst = fmaxf(worst, fabsf(yc[i] - yc[i - 1]));
        CHECK(worst < 1.5f * fmaxf(sa, sb), "MAXIMIZER: a knob jump mid-note glides: no click (largest step %.4f, steady %.4f / %.4f)", worst, sa, sb);
    }
    return bad - before;
}

/* a guitar-like signal (196 Hz and 19 harmonics falling as 1/h, peak 0.14): the pedals must not be quieter than the dry signal (RMS over the last second) */
/* BS.1770 K-weighting at 44.1 kHz (the same coefficients as tools/nam_level.py), then the RMS of the last second: loudness, not plain RMS (the BBE scoops the mids the K-weighting favours) */
static float rms1(const float *s)
{
    const double f1 = 1681.974450955533, G = 3.999843853973347, Q1 = 0.7071752369554196, f2 = 38.13547087602444, Q2 = 0.5003270373238773;
    double K = tan(3.141592653589793 * f1 / 44100.0), Vh = pow(10.0, G / 20.0), Vb = pow(Vh, 0.4996667741545416), a0 = 1 + K / Q1 + K * K;
    const double b0 = (Vh + Vb * K / Q1 + K * K) / a0, b1 = 2 * (K * K - Vh) / a0, b2 = (Vh - Vb * K / Q1 + K * K) / a0, a1 = 2 * (K * K - 1) / a0, a2 = (1 - K / Q1 + K * K) / a0;
    const double K2 = tan(3.141592653589793 * f2 / 44100.0), c0 = 1 + K2 / Q2 + K2 * K2, c1 = 2 * (K2 * K2 - 1) / c0, c2 = (1 - K2 / Q2 + K2 * K2) / c0;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0, u1 = 0, u2 = 0, v1 = 0, v2 = 0, e = 0;
    for (int i = 0; i < N; i++) { const double xi = s[i], y = b0 * xi + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = xi; y2 = y1; y1 = y;
        const double v = y, w = v - 2 * u1 + u2 - c1 * v1 - c2 * v2; u2 = u1; u1 = v; v2 = v1; v1 = w; if (i >= 44100) e += w * w; }
    return (float)sqrt(e / 44100.0);
}
static void guitarish(float *o, int n) { for (int i = 0; i < n; i++) { float v = 0; for (int h = 1; h <= 20; h++) v += sinf(6.2831853f * 196.0f * (float)h * (float)i / FS) / (float)h; o[i] = v * 0.05f; } }
static void nodrop_tests(void)
{
    px_preset_t p; guitarish(x, N); { px_preset_t q; epreset(&q, 0, 0, 0); render(&q, x, z, N); } const float dry = rms1(z);
    preset(&p, 1, 100, 0); render(&p, x, y, N);
    CHECK(rms1(y) > dry, "Range Master boosts the guitar-like signal at VOLUME 100 (%.1f dB)", 20 * log10f(rms1(y) / dry));
    epreset(&p, 1, 0, 0); render(&p, x, y, N); CHECK(rms1(y) > dry * 0.9f, "EP BOOST at GAIN 0 is about unity (%.1f dB)", 20 * log10f(rms1(y) / dry));
    epreset(&p, 1, 0, 100); render(&p, x, y, N); CHECK(rms1(y) > dry * 0.9f, "EP BOOST at GAIN 0, FAT, is about unity (%.1f dB)", 20 * log10f(rms1(y) / dry));
    for (int k = 0; k < 5; k++) { const int lo[5] = {50, 100, 0, 100, 70}, pr[5] = {50, 100, 100, 50, 70}; bpreset(&p, 1, lo[k], pr[k]); render(&p, x, y, N);
        CHECK(rms1(y) > dry * 0.97f, "MAXIMIZER %d/%d is not quieter than the guitar (%.1f dB; there is no output control)", lo[k] / 10, pr[k] / 10, 20 * log10f(rms1(y) / dry)); }
}

static void sixpence_tests(void)
{
    CHECK(PX_BST_SIXPENCE == 9 && PX_BST_RANGEMASTER == 8 &&
          !strcmp(px_type_name(PX_B_BST, PX_BST_SIXPENCE), "SIXPENCE") &&
          px_nparams(PX_B_BST, PX_BST_SIXPENCE) == 2, "Sixpence is a separate Boost type");
    px_preset_t p;
    preset(&p, 1, 0, 0);
    p.valve_on = 0;
    p.type[PX_B_BST] = PX_BST_SIXPENCE;
    uint8_t *controls = p.p[PX_B_BST];
    px_type_defaults(PX_B_BST, PX_BST_SIXPENCE, controls);
    CHECK(controls[0] == 50 && controls[1] == 50, "Sixpence defaults to Volume 50 and Gain 50");

    sine(x, N, 1000.0f, 0.001f);
    render(&p, x, y, N);
    const float noon = mag(y + N / 2, N / 2 - PX_MAX_BLOCK, 1000.0f);
    CHECK(noon > 0.014f && noon < 0.016f, "Sixpence calibrated low-level boost at noon: %.6f", noon);
    controls[0] = 100;
    render(&p, x, y, N);
    const float full = mag(y + N / 2, N / 2 - PX_MAX_BLOCK, 1000.0f);
    CHECK(full > 0.031f && full < 0.034f, "Sixpence Volume uses its own taper: %.6f", full);

    static px_engine e;
    enum { edit_at = 64 * PX_MAX_BLOCK, finish = 384 * PX_MAX_BLOCK };
    for (int knob = 0; knob < 2; ++knob) {
        controls[0] = controls[1] = 100;
        px_engine_init(&e, FS);
        px_engine_set(&e, &p);
        for (int i = 0; i < edit_at; i += PX_MAX_BLOCK)
            px_engine_process(&e, x + i, y + i, PX_MAX_BLOCK);
        controls[knob] = 0;
        px_engine_knobs(&e, &p);
        for (int i = edit_at; i < finish; i += PX_MAX_BLOCK)
            px_engine_process(&e, x + i, y + i, PX_MAX_BLOCK);
        float first_period = 0.0f, late_peak = 0.0f;
        for (int i = edit_at; i < edit_at + PX_MAX_BLOCK; ++i) first_period = fmaxf(first_period, fabsf(y[i]));
        for (int i = finish - 512; i < finish; ++i) late_peak = fmaxf(late_peak, fabsf(y[i]));
        CHECK(first_period > 0.04f && late_peak < 0.00001f,
              "Sixpence knob %d fades to mute during a live edit: %.6f -> %.6f", knob, first_period, late_peak);
    }

    controls[0] = controls[1] = 100;
    static const float silence[PX_MAX_BLOCK] = {0};
    float block[PX_MAX_BLOCK];
    px_engine_set(&e, &p);
    for (int i = 0; i < edit_at; i += PX_MAX_BLOCK)
        px_engine_process(&e, x + i, block, PX_MAX_BLOCK);
    p.on[PX_B_BST] = 0;
    px_engine_knobs(&e, &p);
    for (int i = 0; i < 32; ++i) px_engine_process(&e, silence, block, PX_MAX_BLOCK);
    p.on[PX_B_BST] = 1;
    px_engine_knobs(&e, &p);
    px_engine_process(&e, silence, block, PX_MAX_BLOCK);
    float reengage_peak = 0.0f;
    for (int i = 0; i < PX_MAX_BLOCK; ++i) reengage_peak = fmaxf(reengage_peak, fabsf(block[i]));
    CHECK(reengage_peak < 0.00001f, "Sixpence re-engages from silence, peak %.6f", reengage_peak);
}

int main(void)
{
    sixpence_tests();
    px_preset_t p, off; char b[8];
    CHECK(px_type_retired(PX_B_BST, PX_BST_RANGEMASTER_LEGACY), "legacy Rangemaster is hidden");
    CHECK(!strcmp(px_type_name(PX_B_BST, PX_BST_RANGEMASTER), "RANGE MASTER")
        && px_nparams(PX_B_BST, PX_BST_RANGEMASTER) == 4
        && !strcmp(px_param_name(PX_B_BST, PX_BST_RANGEMASTER, 3), "GAIN"), "Range Master includes independent Gain");
    CHECK(px_param_text(PX_B_BST, PX_BST_RANGEMASTER, 2, 0, b) == 1 && !strcmp(b, "TREBLE")
        && px_param_text(PX_B_BST, PX_BST_RANGEMASTER, 2, 100, b) == 1 && !strcmp(b, "FULL"), "BODY reads TREBLE .. FULL");
    CHECK(px_param_text(PX_B_BST, PX_BST_RANGEMASTER, 1, 0, b) == 1 && !strcmp(b, "SINGLE")
        && px_param_text(PX_B_BST, PX_BST_RANGEMASTER, 1, 100, b) == 1 && !strcmp(b, "HUMBKR"), "PICKUP reads SINGLE .. HUMBKR");

    preset(&p, 1, 100, 0); memset(x, 0, sizeof x); render(&p, x, y, N);
    { float m = 0; for (int i = N / 2; i < N; i++) m = fmaxf(m, fabsf(y[i])); CHECK(m < 1e-6f, "silence in, silence out (%.2g)", m); }
    const float clean = .0003f;
    static const float pitch[] = {80, 100, 150, 200, 300, 440, 600, 1000, 2000, 4000, 8000};
    static const float eq[] = {-21.69f, -18.12f, -12.11f, -8.39f, -4.06f, -1.25f, 0, -.01f, -3.86f, -11.16f, -21.81f};
    const float center = gain_db(600, clean, 50, 0, 0);
    float eq_power = 0;
    for (unsigned i = 0; i < sizeof pitch / sizeof pitch[0]; ++i) {
        const float error = gain_db(pitch[i], clean, 50, 0, 0) - center - eq[i];
        eq_power += error * error;
    }
    CHECK(sqrtf(eq_power / 11) < .55f, "nominal EQ against the pedal: %.3f dB RMS", sqrtf(eq_power / 11));

    const float nominal = gain_db(1000, clean, 50, 0, 0);
    CHECK(gain_db(440, clean, 50, 0, 0) > 5, "calibrated output provides a midrange boost at noon");
    CHECK(fabsf(gain_db(1000, clean, 25, 0, 0) - nominal + 10.45f) < .5f, "VOLUME 25: measured taper");
    CHECK(fabsf(gain_db(1000, clean, 75, 0, 0) - nominal - 4.89f) < .5f, "VOLUME 75: measured taper");
    CHECK(fabsf(gain_db(1000, clean, 100, 0, 0) - nominal - 6.95f) < .5f, "VOLUME 100: measured taper");
    g_gain = 75;
    CHECK(fabsf(gain_db(1000, clean, 50, 0, 0) - nominal - 4.36f) < .5f, "GAIN 75: measured drive");
    g_gain = 100;
    CHECK(fabsf(gain_db(1000, clean, 50, 0, 0) - nominal - 5.88f) < .5f, "GAIN 100: measured drive");
    g_gain = 50;
    float thd_clean, thd_hot;
    const float gain_clean = gain_db(440, .0016f, 50, 0, &thd_clean);
    const float gain_hot = gain_db(440, .10057f, 50, 0, &thd_hot);
    CHECK(thd_clean < 1 && thd_hot > 14 && thd_hot < 25, "cleanup and drive: THD %.2f / %.2f%%", thd_clean, thd_hot);
    CHECK(gain_clean - gain_hot > 9 && gain_clean - gain_hot < 14, "440 Hz strongest drive compresses %.2f dB", gain_clean - gain_hot);

    CHECK(gain_db(5000, clean, 50, 0, 0) - gain_db(5000, clean, 50, 100, 0) > 4, "humbucker has less treble");
    const float treble_bass = gain_db(100, clean, 50, 0, 0) - nominal;
    g_body = 100;
    const float full_mid = gain_db(1000, clean, 50, 0, 0);
    const float full_bass = gain_db(100, clean, 50, 0, 0) - full_mid;
    CHECK(full_bass > treble_bass + 5, "BODY opens the low end relative to the mids (%.1f dB)", full_bass - treble_bass);
    g_body = 0;
    /* bounded, finite */
    for (int i = 0; i < N; i++) x[i] = ((i / 200) & 1) ? 1.0f : -1.0f; preset(&p, 1, 100, 50); render(&p, x, y, N);
    { int fin = 1; float pk = 0; for (int i = 0; i < N; i++) { if (!isfinite(y[i])) fin = 0; pk = fmaxf(pk, fabsf(y[i])); } CHECK(fin && pk < 1.6f, "a full-scale square: finite and bounded (peak %.3f)", pk); }
    { unsigned r = 3u; for (int i = 0; i < N; i++) { r = r * 1664525u + 1013904223u; x[i] = ((float)(r >> 9) / 4194304.0f - 1.0f) * 0.5f; } render(&p, x, y, N);
      int fin = 1; float pk = 0; for (int i = 0; i < N; i++) { if (!isfinite(y[i])) fin = 0; pk = fmaxf(pk, fabsf(y[i])); } CHECK(fin && pk < 1.6f, "loud noise: finite and bounded (peak %.3f)", pk); }
    /* no click on switching or a knob jump */
    sine(x, N, 220.0f, 0.1f);
    {
        px_preset_t pa, pb; preset(&pa, 1, 80, 20); preset(&pb, 0, 80, 20); render(&pa, x, ya, N); render(&pb, x, yb, N);
        float sa = 0, sb = 0; for (int i = 44100; i < N; i++) { sa = fmaxf(sa, fabsf(ya[i] - ya[i - 1])); sb = fmaxf(sb, fabsf(yb[i] - yb[i - 1])); }
        px_engine e; px_engine_init(&e, FS); px_engine_set(&e, &pa);
        for (int at = 0; at + 64 <= N; at += 64) { if (at == 44160 + 64 * 7) px_engine_set(&e, &pb); if (at == 44160 + 64 * 400) px_engine_set(&e, &pa); px_engine_process(&e, x + at, yc + at, 64); }
        float worst = 0; for (int i = 44100; i < N; i++) worst = fmaxf(worst, fabsf(yc[i] - yc[i - 1]));
        CHECK(worst < 1.5f * fmaxf(sa, sb), "switching RANGEMASTER off and on mid-note: no click (largest step %.4f, steady %.4f / %.4f)", worst, sa, sb);
        preset(&pa, 1, 30, 0); preset(&pb, 1, 100, 0); pb.p[PX_B_BST][3] = 75; render(&pa, x, ya, N); render(&pb, x, yb, N);
        sa = sb = 0; for (int i = 44100; i < N; i++) { sa = fmaxf(sa, fabsf(ya[i] - ya[i - 1])); sb = fmaxf(sb, fabsf(yb[i] - yb[i - 1])); }
        px_engine_init(&e, FS); px_engine_set(&e, &pa);
        for (int at = 0; at + 64 <= N; at += 64) { if (at == 44160) px_engine_knobs(&e, &pb); px_engine_process(&e, x + at, yc + at, 64); }
        worst = 0; for (int i = 44100; i < N; i++) worst = fmaxf(worst, fabsf(yc[i] - yc[i - 1]));
        CHECK(worst < 1.5f * fmaxf(sa, sb), "a knob jump mid-note (VOLUME 30 -> 100, GAIN 50 -> 75) glides: no click (largest step %.4f, steady %.4f / %.4f)", worst, sa, sb);
    }
    ep_tests();
    nodrop_tests();
    bbe_tests();
    if (bad) { printf("%d problems\n", bad); return 1; }
    printf("PEDALS ok: 0 problems\n"); return 0;
}
