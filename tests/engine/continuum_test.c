/* DRIVE CONTINUUM (engine/px_continuum.h): the catalogue, finite and bounded output, the level matched over GAIN on the bundled loops, the
 * harmonics growing with GAIN, no click while GAIN sweeps, the host's time per second of audio.
 * --fit prints CN_COMP (the loudness correction over GAIN 0..100) measured with the table set to 0; --report the curves. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#define CN_FIT
#include "px_dsp.c"
static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)
#define FS 44100.0f
#define GUITAR 0.15f                                   /* the pedal's level for the loops (tools/sim/px-engine.js GUITAR_LEVEL) */
static float *loop[8]; static int loop_n[8], nloops;
static void load(const char *path)
{
    FILE *f = fopen(path, "rb"); if (!f) return;
    unsigned char h[12]; if (fread(h, 1, 12, f) != 12) { fclose(f); return; }
    unsigned char ck[8]; short ch = 1, bits = 16;
    while (fread(ck, 1, 8, f) == 8) {
        const unsigned len = ck[4] | ck[5] << 8 | ck[6] << 16 | (unsigned)ck[7] << 24;
        if (!memcmp(ck, "fmt ", 4)) { unsigned char fm[40]; if (fread(fm, 1, len < 40 ? len : 40, f)) {} if (len > 40) fseek(f, len - 40, SEEK_CUR); ch = (short)(fm[2] | fm[3] << 8); bits = (short)(fm[14] | fm[15] << 8); }
        else if (!memcmp(ck, "data", 4)) {
            if (bits != 16) break;
            const int n = (int)(len / 2 / (unsigned)ch);
            short *raw = malloc(len); if (fread(raw, 1, len, f)) {}
            float *s = malloc(sizeof(float) * (size_t)n);
            for (int i = 0; i < n; i++) s[i] = raw[i * ch] / 32768.0f * GUITAR;
            free(raw); loop[nloops] = s; loop_n[nloops++] = n; break;
        } else fseek(f, len + (len & 1), SEEK_CUR);
    }
    fclose(f);
}
static void preset(px_preset_t *p, int on, int g, int b, int m, int t, int l)
{
    px_preset_base(p); for (int k = 0; k < PX_NBLK; k++) p->on[k] = 0;
    p->on[PX_B_DRIVE] = (uint8_t)on; p->type[PX_B_DRIVE] = PX_DRV_CONTINUUM;
    uint8_t *q = p->p[PX_B_DRIVE]; q[0] = (uint8_t)g; q[1] = (uint8_t)b; q[2] = (uint8_t)m; q[3] = (uint8_t)t; q[4] = (uint8_t)l;
}
static px_engine eng;
static void render(const px_preset_t *p, const float *in, float *out, int n)
{
    px_engine_init(&eng, FS); px_engine_set(&eng, p);
    for (int at = 0; at + 64 <= n; at += 64) px_engine_process(&eng, in + at, out + at, 64);
}
/* RMS after a 2nd-order 100 Hz high-pass (a rough stand-in for K-weighting), in dB, past the first half second */
static double loud(const float *s, int n)
{
    double z1 = 0, z2 = 0, acc = 0; const double w = 2 * 3.141592653589793 * 100 / FS, c = cos(w), al = sin(w) / (2 * 0.707);
    const double b0 = (1 + c) / 2 / (1 + al), b1 = -(1 + c) / (1 + al), a1 = -2 * c / (1 + al), a2 = (1 - al) / (1 + al);
    int cnt = 0;
    for (int i = 0; i < n; i++) {
        const double x = s[i], y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b0 * x - a2 * y;
        if (i > 22050) { acc += y * y; cnt++; }
    }
    return 10 * log10(acc / cnt + 1e-20);
}
static double mean_loud(const px_preset_t *p)
{
    double sum = 0;
    for (int k = 0; k < nloops; k++) { float *o = malloc(sizeof(float) * (size_t)loop_n[k]); render(p, loop[k], o, loop_n[k]); sum += loud(o, loop_n[k]); free(o); }
    return sum / nloops;
}
static float mag(const float *s, int n, float hz)
{
    double re = 0, im = 0; for (int i = 0; i < n; i++) { const double w = 6.283185307179586 * hz * i / FS; re += s[i] * cos(w); im += s[i] * sin(w); }
    return (float)(sqrt(re * re + im * im) * 2.0 / n);
}
enum { N = 44100 * 2 };
static float x[N], y[N];
static double thd_at(int g)
{
    px_preset_t p; preset(&p, 1, g, 50, 50, 50, 50);
    for (int i = 0; i < N; i++) x[i] = GUITAR * sinf(6.2831853f * 220.0f * (float)i / FS);
    render(&p, x, y, N);
    const float *s = y + N / 2; const int n = N / 2;
    double h1 = mag(s, n, 220), e = 0;
    for (int hh = 2; hh <= 15; hh++) { const double m = mag(s, n, 220.0f * hh); e += m * m; }
    return sqrt(e) / (h1 + 1e-12);
}
int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "--fit-gain")) {   /* ln(preamp gain) per GAIN step so that THD rises evenly: 3 % at 0 to 100 % at 100, on a log scale */
        printf("CN_UG {");
        for (int g = 0; g <= 100; g += 10) {
            const double target = 0.03 * pow(1.0 / 0.03, g / 100.0);
            double lo = -4.0, hi = 3.0;
            for (int it = 0; it < 22; it++) { const double mid = 0.5 * (lo + hi); cn_fit_ug = (float)exp(mid); if (thd_at(g) < target) lo = mid; else hi = mid; }
            cn_fit_ug = (float)exp(0.5 * (lo + hi));
            fprintf(stderr, "GAIN %d: target %.3f got %.3f ln %.3f\n", g, target, thd_at(g), 0.5 * (lo + hi));
            printf("%.3ff%s", 0.5 * (lo + hi), g < 100 ? ", " : "};\n");
        }
        return 0;
    }
    const int fit = argc > 1 && !strcmp(argv[1], "--fit"), report = fit || (argc > 1 && !strcmp(argv[1], "--report"));
    const char *names[] = {"arpeggio", "chords", "chug", "lead", "riff"};
    for (int k = 0; k < 5; k++) { char path[128]; snprintf(path, sizeof path, "assets/loops/%s.wav", names[k]); load(path); }
    px_preset_t p;
    CHECK(!strcmp(px_type_name(PX_B_DRIVE, PX_DRV_CONTINUUM), "CONTINUUM") && px_nparams(PX_B_DRIVE, PX_DRV_CONTINUUM) == 5 && !px_type_retired(PX_B_DRIVE, PX_DRV_CONTINUUM), "catalogue");
    CHECK(!strcmp(px_param_name(PX_B_DRIVE, PX_DRV_CONTINUUM, 0), "GAIN") && !strcmp(px_param_name(PX_B_DRIVE, PX_DRV_CONTINUUM, 4), "LEVEL"), "controls");
    CHECK(nloops == 5, "the five loops (assets/loops)");
    /* the level over GAIN: within 1.5 dB of the block off at LEVEL 50 */
    preset(&p, 0, 50, 50, 50, 50, 50);
    const double off = mean_loud(&p);
    double dev[11];
    for (int g = 0; g <= 100; g += 10) {
        preset(&p, 1, g, 50, 50, 50, 50);
        dev[g / 10] = mean_loud(&p) - off;
        if (!fit) CHECK(fabs(dev[g / 10]) < 1.5, "GAIN %d: %+.2f dB against the block off", g, dev[g / 10]);
    }
    if (fit) { printf("CN_COMP {"); for (int i = 0; i <= 10; i++) printf("%.2ff%s", -dev[i], i < 10 ? ", " : "};\n"); }
    /* harmonics over GAIN: a 220 Hz sine at the guitar's level */
    double prev_thd = -1;
    for (int g = 0; g <= 100; g += 10) {
        preset(&p, 1, g, 50, 50, 50, 50);
        for (int i = 0; i < N; i++) x[i] = GUITAR * sinf(6.2831853f * 220.0f * (float)i / FS);
        render(&p, x, y, N);
        const float *s = y + N / 2; const int n = N / 2;
        double h1 = mag(s, n, 220), ev = 0, od = 0, pk = 0, rms = 0;
        for (int hh = 2; hh <= 15; hh++) { const double m = mag(s, n, 220.0f * hh); if (hh & 1) od += m * m; else ev += m * m; }
        for (int i = 0; i < n; i++) { pk = fmax(pk, fabs(s[i])); rms += (double)s[i] * s[i]; }
        rms = sqrt(rms / n);
        const double thd = sqrt(ev + od) / (h1 + 1e-12);
        if (report) printf("GAIN %3d: level %+6.2f dB  THD %6.1f %%  even/odd %5.2f  crest %.2f\n", g, dev[g / 10], 100 * thd, sqrt(ev / (od + 1e-20)), pk / (rms + 1e-12));
        CHECK(isfinite(thd) && pk < 1.0, "GAIN %d bounded", g);
        if (g >= 20) CHECK(thd > prev_thd * (g > 70 ? 0.75 : 0.9), "GAIN %d: the distortion grows (%.3f after %.3f)", g, thd, prev_thd);
        prev_thd = thd;
    }
    CHECK(prev_thd > 0.25, "GAIN 100 saturates");
    /* GAIN swept 0..100 over 2 s on a sustained chord: no click (no sample-to-sample step far above the signal's own) */
    {
        preset(&p, 1, 0, 50, 50, 50, 50);
        for (int i = 0; i < N; i++) x[i] = GUITAR * 0.5f * (sinf(6.2831853f * 110.0f * i / FS) + sinf(6.2831853f * 164.8f * i / FS));
        px_engine_init(&eng, FS); px_engine_set(&eng, &p);
        double maxstep = 0, maxpk = 0;
        for (int at = 0; at + 64 <= N; at += 64) {
            p.p[PX_B_DRIVE][0] = (uint8_t)(100 * at / N); px_engine_set(&eng, &p);
            px_engine_process(&eng, x + at, y + at, 64);
        }
        for (int i = 4410; i < N; i++) { maxstep = fmax(maxstep, fabs(y[i] - y[i - 1])); maxpk = fmax(maxpk, fabs(y[i])); }
        if (report) printf("sweep: largest step %.4f, peak %.4f\n", maxstep, maxpk);
        CHECK(maxstep < 0.6 * maxpk + 1e-6, "GAIN sweep: no click (step %.4f, peak %.4f)", maxstep, maxpk);
    }
    /* silence in, silence out (no DC, no idle tone) */
    {
        preset(&p, 1, 100, 100, 100, 100, 100);
        memset(x, 0, sizeof x); render(&p, x, y, N);
        double pk = 0; for (int i = N / 2; i < N; i++) pk = fmax(pk, fabs(y[i]));
        CHECK(pk < 1e-4, "silent at full settings (%.2g)", pk);
    }
    /* fizz and aliasing at GAIN 60..100: a 1325 Hz sine (about E6, on the 25 Hz grid) — energy off the harmonics below 5 kHz, and the share above 5 kHz */
    if (report) for (int g = 60; g <= 100; g += 20) {
        preset(&p, 1, g, 50, 50, 50, 50);
        for (int i = 0; i < N; i++) x[i] = GUITAR * sinf(6.2831853f * 1325.0f * (float)i / FS);
        render(&p, x, y, N);
        static float wv[22050]; const int n = 22050;
        for (int i = 0; i < n; i++) wv[i] = y[N / 2 + i] * (0.5f - 0.5f * cosf(6.2831853f * (float)i / (float)n));   /* Hann: no leakage from the harmonics */
        const float *s = wv;
        double harm = 0, alias = 0, high = 0, all = 0;
        for (int hz = 50; hz < 20000; hz += 25) {
            const double m = mag(s, n, (float)hz), e = m * m;
            const double r = hz / 1325.0, near = fabs(r - floor(r + 0.5)) * 1325.0;
            all += e; if (hz > 5000) high += e;
            if (near < 5) harm += e; else if (hz < 5000) alias += e;
        }
        printf("GAIN %3d E6: alias below 5 kHz %6.1f dB, above 5 kHz %6.1f dB of all\n", g, 10 * log10(alias / all), 10 * log10(high / all));
    }
    /* time per second of audio on this host (the other DRIVE types for scale) */
    if (report) {
        for (int t = 0; t < PX_DRV_COUNT; t++) {
            preset(&p, 1, 70, 50, 50, 50, 50); p.type[PX_B_DRIVE] = (uint8_t)t;
            for (int i = 0; i < N; i++) x[i] = GUITAR * sinf(6.2831853f * 220.0f * (float)i / FS);
            const clock_t c0 = clock(); for (int r = 0; r < 10; r++) render(&p, x, y, N);
            printf("%-15s %.2f ms per second of audio\n", px_type_name(PX_B_DRIVE, t), 1000.0 * (double)(clock() - c0) / CLOCKS_PER_SEC / 20.0);
        }
    }
    printf("continuum_test: %s\n", bad ? "FAIL" : "ok");
    return bad != 0;
}
