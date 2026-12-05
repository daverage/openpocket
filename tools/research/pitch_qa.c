/* OpenPocket PL-1: the common pitch-quality and performance harness (host only; no firmware, no hardware).
 *
 * Drives the unmodified engine (engine/px_dsp.c) on fixed, deterministic fixtures through every pitch type that matters
 * for the octave / drop-tune / Whammy work and prints one JSON document of metrics. The engine is the reference: this
 * file only reads it (it #includes px_dsp.c, as tests/engine/*.c do). Build against any other engine tree with -I.
 *
 *   cc -O2 -w -fno-builtin -ffp-contract=off -Iengine tools/research/pitch_qa.c firmware/px_math.c -lm -o build/pitch_qa
 *   build/pitch_qa [--loops assets/loops] [--out FILE] [--perf FILE] [--only SUBSTR] [--quick] [--perf-only]
 *
 * Two outputs. FILE (default stdout) is DETERMINISTIC: two runs on the same build are byte-identical, so it can be
 * diffed and gated (tools/research/pitch_qa_compare.py). PERF FILE holds host wall-clock block times: noisy by nature,
 * a proxy only (host ns per 64-frame block, per-block minimum of 7 passes), never a pedal cycle count; --perf-only skips the metrics.
 *
 * Metric names end in the unit: _db, _ms, _pct, _cents, _bytes; "hash" is an FNV-1a of the output floats (bit-exact check).
 * Octave-down types are measured WET ONLY (DRY 0, +1 0) so the down voice is not masked by the dry signal.
 *   up_*               the +1 voice alone (A2, then the 4-note chord): pitch, level, AM (warble)
 *   hi_level_db        an A3 note's octave-down level: RANGE's cut (LOWEST: the rule; POLY OCTAVE 2: a note gate)
 *   dy_<pair>_unw_db   power of the upper note's octave-down relative to the wanted (lowest note's) octave-down (lower = better).
 *                      E2E3 is confounded: the upper note's octave is also the low note's own 2nd harmonic's octave.
 *   dy_<pair>_pres_db  wanted octave-down power in the dyad relative to the same note played alone (0 = preserved)
 *   stag_on_ms         a low note joins a held upper note: time for its octave-down to reach 50 %, measured by a 3-pole
 *                      demodulating meter, 12 Hz (8 Hz for chg_*); its own step response, meter_t50_ms, is part of every figure
 *   chg_new_ms/old_ms  the bass changes under a held chord: the new low note's octave to 50 % / the old one's to 50 %
 * Loops only (octfuzz, bank_organ: the other users of the ERB bank, PL-2 must leave them bit-exact): loop level, peak and hash at the type's default knobs.
 * Shifters (WHAMMY, POLY SHIFTER): pitch error, level, 40 ms-window amplitude modulation, >6 kHz residue (splice clicks),
 * alias (a sine whose shifted frequency passes Nyquist: any energy at the fold-back frequency), off-comb residue of a saw,
 * chord integrity (share of the energy on the shifted partials / the original ones / neither), onset (playing latency).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <time.h>
#include "px_dsp.c"

#define SR 44100
#define BLK 64
#define NMAX (4 * SR)
#define NF 65536
static px_engine E;
static float in_[NMAX], out_[NMAX];

/* ---- metrics store ---------------------------------------------------------------------------------------------- */
typedef struct { char k[56]; double v; int is_hash; uint32_t h; } kv_t;
static kv_t MET[400]; static int nmet;
static void Mf(double v, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void Mf(double v, const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt); vsnprintf(MET[nmet].k, sizeof MET[nmet].k, fmt, ap); va_end(ap);
    MET[nmet].v = v; MET[nmet].is_hash = 0; nmet++;
}
static double db10(double r) { if (!(r > 1e-14)) return -140.0; double d = 10.0 * log10(r); return d > 140 ? 140 : d; }

/* ---- fixtures ---------------------------------------------------------------------------------------------------- */
/* a harmonic note: harmonic h at amp/h (the fundamental scaled by fund), 1 ms ramps, on [from,to) */
static void add_note(float *x, int from, int to, double f, double amp, double fund)
{
    for (int h = 1; h * f < 0.45 * SR && h <= 6; h++) {
        const double a = amp / h * (h == 1 ? fund : 1.0), w = 2.0 * M_PI * f * h / SR, ph = h * 0.7 + f * 0.01;
        for (int i = from; i < to; i++) {
            double g = 1.0; const int r = SR / 1000;
            if (i - from < r) g = (double)(i - from) / r; if (to - i < r) g = (double)(to - i) / r;
            x[i] += (float)(a * g * sin(w * (i - from) + ph));
        }
    }
}
static void add_sine(float *x, int from, int to, double f, double amp)
{
    const double w = 2.0 * M_PI * f / SR;
    for (int i = from; i < to; i++) {
        double g = 1.0; const int r = SR / 1000;
        if (i - from < r) g = (double)(i - from) / r; if (to - i < r) g = (double)(to - i) / r;
        x[i] += (float)(amp * g * sin(w * (i - from)));
    }
}
static void add_saw(float *x, int from, int to, double f, double amp)   /* band-limited to 0.45 sr */
{
    for (int h = 1; h * f < 0.45 * SR; h++) { const double a = amp / h, w = 2.0 * M_PI * f * h / SR; for (int i = from; i < to; i++) x[i] += (float)(a * sin(w * (i - from) + h * 0.3)); }
}
#define SEC(s) ((int)((s) * SR))

/* ---- analysis ---------------------------------------------------------------------------------------------------- */
static double sp[NF / 2 + 1], fre[NF], fim[NF];
static void fft(double *re, double *im, int n)
{
    for (int i = 1, j = 0; i < n; i++) { int b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; } }
    for (int len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * M_PI / len, wr = cos(ang), wi = sin(ang);
        for (int i = 0; i < n; i += len) { double cr = 1, ci = 0; for (int k = 0; k < len / 2; k++) {
            const int a = i + k, b = i + k + len / 2; const double xr = re[b] * cr - im[b] * ci, xi = re[b] * ci + im[b] * cr;
            re[b] = re[a] - xr; im[b] = im[a] - xi; re[a] += xr; im[a] += xi;
            const double t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t; } }
    }
}
static void spectrum(const float *x, int start)         /* Hann-windowed power spectrum of x[start .. start+NF) into sp */
{
    for (int i = 0; i < NF; i++) { fre[i] = x[start + i] * (0.5 - 0.5 * cos(2.0 * M_PI * i / NF)); fim[i] = 0; }
    fft(fre, fim, NF);
    for (int k = 0; k <= NF / 2; k++) sp[k] = fre[k] * fre[k] + fim[k] * fim[k];
}
static double bandp(double f, double rel)               /* power within f +- max(rel f, 3 bins) */
{
    const double bw = (double)SR / NF; double hw = rel * f; if (hw < 3 * bw) hw = 3 * bw;
    int a = (int)ceil((f - hw) / bw), b = (int)floor((f + hw) / bw); if (a < 1) a = 1; if (b > NF / 2) b = NF / 2;
    double s = 0; for (int k = a; k <= b; k++) s += sp[k]; return s;
}
static double totalp(double lo, double hi)
{
    const double bw = (double)SR / NF; int a = (int)(lo / bw), b = (int)(hi / bw); if (a < 1) a = 1; if (b > NF / 2) b = NF / 2;
    double s = 0; for (int k = a; k <= b; k++) s += sp[k]; return s;
}
static double peak_cents(double f_exp)                  /* parabolic peak of sp within +-12 % of f_exp, in cents from f_exp */
{
    const double bw = (double)SR / NF; int a = (int)(f_exp * 0.88 / bw), b = (int)(f_exp * 1.12 / bw), bk = a;
    for (int k = a; k <= b; k++) if (sp[k] > sp[bk]) bk = k;
    const double y0 = sqrt(sp[bk - 1]), y1 = sqrt(sp[bk]), y2 = sqrt(sp[bk + 1]), d = (y0 - 2 * y1 + y2);
    const double off = d != 0 ? 0.5 * (y0 - y2) / d : 0.0, fpk = (bk + off) * bw;
    return 1200.0 * log2(fpk / f_exp);
}
static double rms(const float *x, int a, int b) { double s = 0; for (int i = a; i < b; i++) s += (double)x[i] * x[i]; return sqrt(s / (b - a)); }
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static double am_pct(const float *x, int a, int b)      /* 40 ms RMS envelope, 4 ms hop: (p95 - p5) / (p95 + p5) */
{
    static double v[2000]; int n = 0; const int W = SR * 40 / 1000, H = SR * 4 / 1000;
    for (int s = a; s + W <= b && n < 2000; s += H) v[n++] = rms(x, s, s + W);
    qsort(v, n, sizeof *v, cmpd);
    const double lo = v[(int)(n * 0.05)], hi = v[(int)(n * 0.95)];
    return hi + lo > 1e-12 ? 100.0 * (hi - lo) / (hi + lo) : 0.0;
}
/* time (ms) after sample `ev` for a trailing 10 ms RMS to first reach frac x steady (steady = RMS over [sa, sb)) */
static double t_rise(const float *x, int ev, int sa, int sb, double frac, int limit)
{
    const double st = rms(x, sa, sb); const int W = SR / 100; double acc = 0;
    for (int i = ev - W; i < ev; i++) acc += (double)x[i] * x[i];
    for (int i = ev; i < limit; i++) {
        acc += (double)x[i] * x[i] - (double)x[i - W] * x[i - W];
        if (sqrt(acc / W) >= frac * st) return 1000.0 * (i - ev) / SR;
    }
    return 9999.0;
}
static double t_release(const float *x, int off, int sa, int sb, int end)   /* ms from `off` to the last time the 10 ms RMS exceeds -30 dB of steady */
{
    const double st = rms(x, sa, sb) * 0.0316; const int W = SR / 100; double acc = 0; int last = off;
    for (int i = off - W; i < off; i++) acc += (double)x[i] * x[i];
    for (int i = off; i < end; i++) { acc += (double)x[i] * x[i] - (double)x[i - W] * x[i - W]; if (sqrt(acc / W) >= st) last = i; }
    return 1000.0 * (last - off) / SR;
}
/* a coherent meter: demodulate at f, three one-poles at fc; env[i] = amplitude */
static void meter(const float *x, int n, double f, double fc, float *env)
{
    double s[3][2] = {{0, 0}, {0, 0}, {0, 0}}; const double k = 1.0 - exp(-2.0 * M_PI * fc / SR), w = 2.0 * M_PI * f / SR;
    for (int i = 0; i < n; i++) {
        double c = x[i] * cos(w * i), q = x[i] * sin(w * i);
        for (int p = 0; p < 3; p++) { s[p][0] += k * (c - s[p][0]); c = s[p][0]; s[p][1] += k * (q - s[p][1]); q = s[p][1]; }
        env[i] = (float)(2.0 * sqrt(c * c + q * q));
    }
}
static float menv[NMAX];
static double mean_f(const float *x, int a, int b) { double s = 0; for (int i = a; i < b; i++) s += x[i]; return s / (b - a); }
static double t_cross_up(const float *e, int ev, double level, int limit) { for (int i = ev; i < limit; i++) if (e[i] >= level) return 1000.0 * (i - ev) / SR; return 9999.0; }
static double t_cross_dn(const float *e, int ev, double level, int limit) { for (int i = ev; i < limit; i++) if (e[i] <= level) return 1000.0 * (i - ev) / SR; return 9999.0; }

/* ---- engine driver ----------------------------------------------------------------------------------------------- */
typedef struct { const char *name; int type; int fam; double ratio; uint8_t qm[5]; int blk; } cfg_t;   /* fam 0: octave-down (wet only qm), 1: shifter, 2: loops only (a bank user of another block: ORGAN, OCT FUZZ; its default knobs) */
static void set_preset(const cfg_t *c, const uint8_t *q)
{
    px_preset_t p; px_preset_base(&p); memset(p.on, 0, sizeof p.on); p.valve_on = 0;
    p.on[c->blk] = 1; p.type[c->blk] = (uint8_t)c->type; memcpy(p.p[c->blk], q, 5);
    px_engine_init(&E, (float)SR); px_engine_set(&E, &p);
}
static void render(const cfg_t *c, const uint8_t *q, const float *x, float *y, int n)
{
    set_preset(c, q);
    for (int a = 0; a < n; a += BLK) px_engine_process(&E, x + a, y + a, n - a < BLK ? n - a : BLK);
}
static void note_in(int n) { memset(in_, 0, sizeof(float) * n); }

/* ---- per-family tests -------------------------------------------------------------------------------------------- */
static const struct { const char *nm; double lo, hi, fund; } DY[] = {
    {"E2B2", 82.41, 123.47, 1.0}, {"E2B2w", 82.41, 123.47, 0.25}, {"E2E3", 82.41, 164.81, 1.0},
    {"D2A2w", 73.42, 110.00, 0.25}, {"A1E2w", 55.00, 82.41, 0.25}, {"E2G2", 82.41, 98.00, 1.0} };
#define NDY ((int)(sizeof DY / sizeof DY[0]))
static const double CH[4] = {82.41, 123.47, 164.81, 207.65};   /* E2 B2 E3 G#3 */
static double meter_t50_12, meter_t50_8;   /* the meter's own step response (ms) at fc 12 and 8 Hz */

static void test_octdown(const cfg_t *c, int quick)
{
    const int N = SEC(3.0);
    /* single low E: pitch, level, AM, onset, release */
    note_in(N); add_note(in_, SEC(0.3), SEC(2.0), 82.41, 0.12, 1.0);
    render(c, c->qm, in_, out_, N);
    spectrum(out_, SEC(0.8)); Mf(peak_cents(41.205), "pitch_err_cents");
    Mf(20 * log10(rms(out_, SEC(1.0), SEC(1.9)) / rms(in_, SEC(1.0), SEC(1.9)) + 1e-12), "level_db");
    Mf(am_pct(out_, SEC(1.0), SEC(1.9)), "am_pct");
    Mf(t_rise(out_, SEC(0.3), SEC(1.0), SEC(1.9), 0.5, SEC(1.2)), "onset_ms");
    Mf(t_release(out_, SEC(2.0), SEC(1.0), SEC(1.9), N), "release_ms");
    /* a note above the RANGE cut (A3): the octave-down's level, so RANGE's cut shows */
    note_in(N); add_note(in_, SEC(0.3), SEC(2.0), 220.0, 0.12, 1.0); render(c, c->qm, in_, out_, N);
    Mf(20 * log10(rms(out_, SEC(1.0), SEC(1.9)) / rms(in_, SEC(1.0), SEC(1.9)) + 1e-12), "hi_level_db");
    /* the +1 voice alone (POG / POLY OCTAVE 2 warble on chords is judged here): A2 pitch and level, and the 4-note chord's level and AM */
    { const uint8_t qu[5] = {0, 0, 100, 0, 0};
      note_in(N); add_note(in_, SEC(0.3), SEC(2.0), 110.0, 0.12, 1.0); render(c, qu, in_, out_, N);
      spectrum(out_, SEC(0.8)); Mf(peak_cents(220.0), "up_pitch_err_cents");
      Mf(20 * log10(rms(out_, SEC(1.0), SEC(1.9)) / rms(in_, SEC(1.0), SEC(1.9)) + 1e-12), "up_level_db");
      note_in(N); for (int k = 0; k < 4; k++) add_note(in_, SEC(0.2), N - 1, CH[k], 0.06, 1.0);
      render(c, qu, in_, out_, N);
      Mf(20 * log10(rms(out_, SEC(1.2), SEC(2.9)) / rms(in_, SEC(1.2), SEC(2.9)) + 1e-12), "up_chord_level_db"); Mf(am_pct(out_, SEC(1.2), SEC(2.9)), "up_chord_am_pct"); }
    /* dyads */
    static double alone[NDY];
    for (int d = 0; d < (quick ? 2 : NDY); d++) {
        note_in(N); add_note(in_, SEC(0.2), N - 1, DY[d].lo, 0.12, DY[d].fund);
        render(c, c->qm, in_, out_, N); spectrum(out_, SEC(1.0));
        alone[d] = bandp(DY[d].lo / 2, 0.025);
        note_in(N); add_note(in_, SEC(0.2), N - 1, DY[d].lo, 0.12, DY[d].fund); add_note(in_, SEC(0.2), N - 1, DY[d].hi, 0.12, 1.0);
        render(c, c->qm, in_, out_, N); spectrum(out_, SEC(1.0));
        const double pw = bandp(DY[d].lo / 2, 0.025), pu = bandp(DY[d].hi / 2, 0.025);
        Mf(db10(pu / (pw + 1e-30)), "dy_%s_unw_db", DY[d].nm);
        Mf(db10(pw / (alone[d] + 1e-30)), "dy_%s_pres_db", DY[d].nm);
    }
    /* staggered onset: B2 held from 0.2 s, E2 joins at 1.3 s */
    note_in(N); add_note(in_, SEC(0.2), N - 1, 123.47, 0.12, 1.0); add_note(in_, SEC(1.3), N - 1, 82.41, 0.12, 1.0);
    render(c, c->qm, in_, out_, N); meter(out_, N, 41.205, 12.0, menv);
    { const double fin = mean_f(menv, SEC(2.6), SEC(2.95)); Mf(t_cross_up(menv, SEC(1.3), 0.5 * fin, SEC(2.6)), "stag_on_ms"); }
    /* the bass changes under a held chord: E3 + G#3 held; low E2 (0.3-1.5 s) then A2 (1.5-3.0 s) */
    note_in(N); add_note(in_, SEC(0.2), N - 1, 164.81, 0.12, 1.0); add_note(in_, SEC(0.2), N - 1, 207.65, 0.12, 1.0);
    add_note(in_, SEC(0.3), SEC(1.5), 82.41, 0.12, 1.0); add_note(in_, SEC(1.5), N - 1, 110.00, 0.12, 1.0);
    render(c, c->qm, in_, out_, N);
    meter(out_, N, 55.0, 8.0, menv); { const double fin = mean_f(menv, SEC(2.6), SEC(2.95)); Mf(t_cross_up(menv, SEC(1.5), 0.5 * fin, SEC(2.6)), "chg_new_ms"); }
    meter(out_, N, 41.205, 8.0, menv); { const double pre = mean_f(menv, SEC(1.2), SEC(1.45)); Mf(t_cross_dn(menv, SEC(1.5), 0.5 * pre, SEC(2.6)), "chg_old_ms"); }
    /* 4-note chord level and AM; hum (60 Hz, 0.02) and silence */
    note_in(N); for (int k = 0; k < 4; k++) add_note(in_, SEC(0.2), N - 1, CH[k], 0.06, 1.0);
    render(c, c->qm, in_, out_, N);
    Mf(20 * log10(rms(out_, SEC(1.2), SEC(2.9)) / rms(in_, SEC(1.2), SEC(2.9)) + 1e-12), "chord_level_db"); Mf(am_pct(out_, SEC(1.2), SEC(2.9)), "chord_am_pct");
    note_in(N); add_sine(in_, SEC(0.1), N - 1, 60.0, 0.02); render(c, c->qm, in_, out_, N);
    Mf(20 * log10(rms(out_, SEC(1.5), SEC(2.9)) / rms(in_, SEC(1.5), SEC(2.9)) + 1e-12), "hum_db");
    note_in(N); render(c, c->qm, in_, out_, N); { float pk = 0; for (int i = 0; i < N; i++) if (fabsf(out_[i]) > pk) pk = fabsf(out_[i]); Mf(20 * log10(pk + 1e-12), "silence_peak_db"); }
}

static int near_any(double f, const double *pl, int np, double rel)
{ for (int i = 0; i < np; i++) { double tol = rel * pl[i]; if (tol < 2.0) tol = 2.0; if (fabs(f - pl[i]) < tol) return 1; } return 0; }
static void test_shift(const cfg_t *c)
{
    const int N = SEC(3.0); const double r = c->ratio;
    /* 220 Hz sine */
    note_in(N); add_sine(in_, SEC(0.3), SEC(2.0), 220.0, 0.2);
    render(c, c->qm, in_, out_, N);
    spectrum(out_, SEC(0.8)); Mf(peak_cents(220.0 * r), "pitch_err_cents");
    { const double hf = totalp(6000, 21000), tot = totalp(20, 21000); Mf(db10(hf / (tot + 1e-30)), "hf_db"); }
    Mf(20 * log10(rms(out_, SEC(1.0), SEC(1.9)) / rms(in_, SEC(1.0), SEC(1.9)) + 1e-12), "level_db");
    Mf(am_pct(out_, SEC(1.0), SEC(1.9)), "am_pct");
    Mf(t_rise(out_, SEC(0.3), SEC(1.0), SEC(1.9), 0.5, SEC(1.2)), "onset_ms");
    Mf(t_release(out_, SEC(2.0), SEC(1.0), SEC(1.9), N), "release_ms");
    /* low E sine: pitch and playing latency in the low register */
    note_in(N); add_sine(in_, SEC(0.3), SEC(2.0), 82.41, 0.2); render(c, c->qm, in_, out_, N);
    spectrum(out_, SEC(0.8)); Mf(peak_cents(82.41 * r), "low_pitch_err_cents");
    Mf(t_rise(out_, SEC(0.3), SEC(1.0), SEC(1.9), 0.5, SEC(1.4)), "low_onset_ms");
    /* chord integrity: E2 B2 E3 G#3 */
    note_in(N); for (int k = 0; k < 4; k++) add_note(in_, SEC(0.2), N - 1, CH[k], 0.06, 1.0);
    render(c, c->qm, in_, out_, N); spectrum(out_, SEC(1.0));
    { double sh[24], og[24]; int n = 0; for (int k = 0; k < 4; k++) for (int h = 1; h <= 6; h++) { sh[n] = CH[k] * h * r; og[n] = CH[k] * h; n++; }
      double on = 0, orig = 0, spur = 0; const double bw = (double)SR / NF;
      for (int k = (int)(30 / bw); k < (int)(5000 / bw); k++) { const double f = k * bw;
          if (near_any(f, sh, n, 0.015)) on += sp[k]; else if (near_any(f, og, n, 0.015)) orig += sp[k]; else spur += sp[k]; }
      const double t = on + orig + spur + 1e-30; Mf(100 * on / t, "chord_on_pct"); Mf(100 * orig / t, "chord_orig_pct"); Mf(100 * spur / t, "chord_spur_pct"); }
    Mf(20 * log10(rms(out_, SEC(1.2), SEC(2.9)) / rms(in_, SEC(1.2), SEC(2.9)) + 1e-12), "chord_level_db"); Mf(am_pct(out_, SEC(1.2), SEC(2.9)), "chord_am_pct");
    /* saw C5: the power that is not on the shifted harmonic comb (splices, aliasing) */
    note_in(N); add_saw(in_, SEC(0.2), N - 1, 523.25, 0.08); render(c, c->qm, in_, out_, N); spectrum(out_, SEC(1.0));
    { const double bw = (double)SR / NF, S = 523.25 * r; double on = 0, off = 0;
      for (int k = (int)(100 / bw); k < (int)(21000 / bw); k++) { const double f = k * bw, m = f / S, d = fabs(m - floor(m + 0.5)) * S; if (d < 0.03 * S) on += sp[k]; else off += sp[k]; }
      Mf(db10(off / (on + 1e-30)), "offcomb_db"); }
    /* alias: a sine whose shifted frequency is 1.2 x Nyquist folds back to sr - that */
    if (r > 1.0) {
        const double fin = 1.2 * 0.5 * SR / r, fa = SR - fin * r;
        note_in(N); add_sine(in_, SEC(0.2), N - 1, fin, 0.2); render(c, c->qm, in_, out_, N);
        spectrum(in_, SEC(1.0)); const double pin = totalp(fin * 0.9, fin * 1.1); spectrum(out_, SEC(1.0));
        Mf(db10(bandp(fa, 0.015) / (pin + 1e-30)), "alias_db");
    }
}

/* ---- loops ------------------------------------------------------------------------------------------------------- */
static float *load_wav(const char *fn, int *n)
{
    FILE *f = fopen(fn, "rb"); if (!f) return 0; uint8_t h[12]; if (fread(h, 1, 12, f) != 12) { fclose(f); return 0; }
    uint16_t ch = 1, bits = 16; uint32_t ds = 0;
    for (;;) { uint8_t c[8]; if (fread(c, 1, 8, f) != 8) break; uint32_t cs = c[4] | c[5] << 8 | c[6] << 16 | (uint32_t)c[7] << 24;
        if (!memcmp(c, "fmt ", 4)) { uint8_t b[16]; if (fread(b, 1, 16, f) != 16) break; ch = b[2] | b[3] << 8; bits = b[14] | b[15] << 8; fseek(f, (long)cs - 16, SEEK_CUR); }
        else if (!memcmp(c, "data", 4)) { ds = cs; break; } else fseek(f, (long)((cs + 1) & ~1u), SEEK_CUR); }
    if (bits != 16 || !ds) { fclose(f); return 0; }
    const int fr = (int)(ds / (2 * ch)); int16_t *raw = malloc(ds); if (fread(raw, 1, ds, f) != ds) { fclose(f); free(raw); return 0; } fclose(f);
    float *x = malloc(sizeof(float) * fr); for (int i = 0; i < fr; i++) { float a = 0; for (int k = 0; k < ch; k++) a += raw[i * ch + k] / 32768.0f; x[i] = a / ch; }
    free(raw); *n = fr; return x;
}
static uint32_t fnv(const float *y, int n) { uint32_t h = 2166136261u; for (int i = 0; i < n; i++) { uint32_t u; memcpy(&u, &y[i], 4); for (int b = 0; b < 4; b++) { h ^= (u >> (8 * b)) & 255; h *= 16777619u; } } return h; }
static const char *LOOPS[5] = {"arpeggio", "chords", "chug", "lead", "riff"};
static float *LW[5]; static int LN[5]; static float *lout;
static double now_ns(void)
{
#ifdef __APPLE__
    return (double)clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
#else
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e9 + t.tv_nsec;
#endif
}
static int dcmp(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }

typedef struct { double mean, p99, max; } perf_t;
/* The work per block is deterministic (same input, same state after set_preset), so the time of block i is the minimum over the passes:
 * scheduler and cache noise only ever add. mean / p99 / max are then taken over those per-block minima. */
#define PERF_PASSES 7
#define PERF_MAXBLK 200000
static perf_t perf_run(const cfg_t *c, const uint8_t *q)
{
    static double tmin[PERF_MAXBLK], ts[PERF_MAXBLK]; int nt = 0;
    for (int pass = 0; pass < PERF_PASSES; pass++) {
        int k = 0;
        for (int li = 1; li <= 4; li += 3) {   /* chords, riff */
            if (!LW[li]) continue; set_preset(c, q);
            for (int a = 0; a + BLK <= LN[li] && k < PERF_MAXBLK; a += BLK, k++) {
                const double t0 = now_ns(); px_engine_process(&E, LW[li] + a, lout + a, BLK); const double dt = now_ns() - t0;
                if (pass == 0 || dt < tmin[k]) tmin[k] = dt;
            }
        }
        nt = k;
    }
    perf_t r = {0, 0, 0}; if (!nt) return r;
    double s = 0, mx = 0; for (int i = 0; i < nt; i++) { s += tmin[i]; if (tmin[i] > mx) mx = tmin[i]; ts[i] = tmin[i]; }
    qsort(ts, nt, sizeof *ts, dcmp); r.mean = s / nt; r.p99 = ts[(int)(nt * 0.99)]; r.max = mx;
    return r;
}

/* ---- configs ----------------------------------------------------------------------------------------------------- */
static uint8_t knob_for(int st) { return (uint8_t)((st + 12) * 100 / 24 + ((st + 12) * 100 % 24 ? 1 : 0)); }
static cfg_t CFG[40]; static int ncfg;
static void addc(const char *nm, int type, int fam, double ratio, int q0, int q1, int q2, int q3, int q4)
{ cfg_t *c = &CFG[ncfg++]; c->name = nm; c->type = type; c->fam = fam; c->ratio = ratio; c->qm[0] = q0; c->qm[1] = q1; c->qm[2] = q2; c->qm[3] = q3; c->qm[4] = q4; c->blk = PX_B_PITCH; }
static void addb(const char *nm, int blk, int type)   /* a bank user outside the PITCH block: only the loops are run (levels, peaks, hashes) at its default knobs */
{ addc(nm, type, 2, 1.0, 0, 0, 0, 0, 0); CFG[ncfg - 1].blk = blk; }
static void build_cfgs(void)
{   /* octave-down: DRY 0, -1 100, +1 0, RANGE r (POG: OCT +2 0, CHARACTER 0) */
    /* type 4 is POLY OCTAVE 2 (v105: the 36-band POG layout, RANGE = a note gate that keeps a chord whole while its lowest note is under the cut); type 9 is its retired alias */
    addc("poly2_hq",          PX_PIT_POLYOCT_HQ, 0, 0.5, 0, 100, 0, 0, 0);
    addc("poly2_hq_r25",      PX_PIT_POLYOCT_HQ, 0, 0.5, 0, 100, 0, 25, 0);
    addc("poly2_hq_r75",      PX_PIT_POLYOCT_HQ, 0, 0.5, 0, 100, 0, 75, 0);
    /* LOWEST OCTAVE HQ: the 26-band layout with the cumulative lower-band rule (RANGE 0 = FULL, 1 = the lowest note alone) */
    addc("lowest_hq",         PX_PIT_LOWEST_HQ,  0, 0.5, 0, 100, 0, 0, 0);
    addc("lowest_hq_r1",      PX_PIT_LOWEST_HQ,  0, 0.5, 0, 100, 0, 1, 0);
    addc("lowest_hq_r25",     PX_PIT_LOWEST_HQ,  0, 0.5, 0, 100, 0, 25, 0);
    addc("pog_hq",            PX_PIT_POG_HQ,     0, 0.5, 0, 100, 0, 0, 0);
    /* the other users of the ERB bank (PL-2 must leave them bit-exact): POLY OCT FUZZ (DRIVE block) and BANK ORGAN (SYNTH block) */
    addb("octfuzz", PX_B_DRIVE, PX_DRV_OCTFUZZ);
    addb("bank_organ", PX_B_SYN, PX_SYN_ORGAN);
    /* WHAMMY: SHIFT knob = 100 (st/48 + 0.5), MIX 100, GLIDE 0 */
    addc("whammy_p12",        PX_PIT_WHAMMY,     1, 2.0, 75, 100, 0, 0, 0);
    addc("whammy_m12",        PX_PIT_WHAMMY,     1, 0.5, 25, 100, 0, 0, 0);
    addc("whammy_p24",        PX_PIT_WHAMMY,     1, 4.0, 100, 100, 0, 0, 0);
    /* POLY SHIFTER (drop tuning / capo): SHIFT, FINE 50 (= 0), MIX 100, WINDOW 100 (the default) */
    static const int ST[] = {-1, -2, -3, -5, -7, -12, 4, 7, 12};
    static char nm[9][20];
    for (int i = 0; i < 9; i++) { snprintf(nm[i], sizeof nm[i], "polyshift_%c%d", ST[i] < 0 ? 'm' : 'p', ST[i] < 0 ? -ST[i] : ST[i]); addc(nm[i], PX_PIT_POLYSHIFT, 1, pow(2.0, ST[i] / 12.0), knob_for(ST[i]), 50, 100, 100, 0); }
}

int main(int argc, char **argv)
{
    const char *loops = "assets/loops", *outf = 0, *perff = 0, *only = 0; int quick = 0, perf_only = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--loops") && i + 1 < argc) loops = argv[++i]; else if (!strcmp(argv[i], "--out") && i + 1 < argc) outf = argv[++i];
        else if (!strcmp(argv[i], "--perf") && i + 1 < argc) perff = argv[++i]; else if (!strcmp(argv[i], "--only") && i + 1 < argc) only = argv[++i];
        else if (!strcmp(argv[i], "--quick")) quick = 1; else if (!strcmp(argv[i], "--perf-only")) perf_only = 1; else { fprintf(stderr, "usage: pitch_qa [--loops DIR] [--out FILE] [--perf FILE] [--only SUBSTR] [--quick] [--perf-only]\n"); return 2; }
    }
    for (int i = 0; i < 5; i++) { char fn[512]; snprintf(fn, sizeof fn, "%s/%s.wav", loops, LOOPS[i]); LW[i] = load_wav(fn, &LN[i]); }
    lout = malloc(sizeof(float) * 1000000); int maxn = 0; for (int i = 0; i < 5; i++) if (LW[i] && LN[i] > maxn) maxn = LN[i];
    if (maxn > 1000000) { free(lout); lout = malloc(sizeof(float) * maxn); }
    build_cfgs();
    /* the meter's own step response (a 41.2 Hz sine from 0.2 s) */
    note_in(NMAX); add_sine(in_, SEC(0.2), NMAX - 1, 41.205, 0.12); meter(in_, NMAX, 41.205, 12.0, menv); meter_t50_12 = t_cross_up(menv, SEC(0.2), 0.5 * 0.12, SEC(2.0));
    meter(in_, NMAX, 41.205, 8.0, menv); meter_t50_8 = t_cross_up(menv, SEC(0.2), 0.5 * 0.12, SEC(2.0));
    FILE *jf = perf_only ? fopen("/dev/null", "w") : outf ? fopen(outf, "w") : stdout; FILE *pf = perff ? fopen(perff, "w") : 0;
    if (!jf) { fprintf(stderr, "cannot write %s\n", outf); return 1; }
    fprintf(jf, "{\n \"harness\": \"pitch_qa\", \"version\": 1,\n \"build\": {\"px_runs\": %d, \"sr\": %d, \"block\": %d, \"max_block\": %d, \"compiler\": \"%s\"},\n", PX_RUNS, SR, BLK, PX_MAX_BLOCK, __VERSION__);
    fprintf(jf, " \"ram\": {\"engine_bytes\": %zu, \"erb_state_bytes\": %zu, \"erb_tables_bytes\": %zu, \"ps_ring_bytes\": %zu},\n",
            sizeof(px_engine), sizeof(px_erb_octave), sizeof(erb_band) + sizeof(erb_oband) + sizeof(erb_pband), (size_t)PX_PS_N * sizeof(float));
    fprintf(jf, " \"meter_t50_ms\": {\"fc12\": %.3f, \"fc8\": %.3f},\n \"configs\": [\n", meter_t50_12, meter_t50_8);
    if (pf) fprintf(pf, "{\n \"note\": \"host wall-clock ns per %d-frame block, per-block minimum of %d passes over the chords and riff loops; a proxy, not pedal cycles\",\n \"block_budget_ns\": %.0f,\n \"configs\": {\n", BLK, PERF_PASSES, 1e9 * BLK / SR);
    int first = 1, pfirst = 1;
    for (int ci = 0; ci < ncfg; ci++) {
        const cfg_t *c = &CFG[ci]; if (only && !strstr(c->name, only)) continue;
        nmet = 0; if (!perf_only && c->fam != 2) { if (c->fam == 0) test_octdown(c, quick); else test_shift(c); }
        /* the loops, at the type's musical default knobs (octave types) or the measurement knobs (shifters) */
        uint8_t qd[5]; memcpy(qd, c->qm, 5);
        if (c->fam == 0) { px_type_defaults(PX_B_PITCH, c->type, qd); if (c->qm[3]) qd[3] = c->qm[3]; }
        else if (c->fam == 2) px_type_defaults(c->blk, c->type, qd);
        for (int li = 0; li < 5 && !perf_only; li++) if (LW[li]) {
            render(c, qd, LW[li], lout, LN[li]);
            double pk = 0; for (int i = 0; i < LN[li]; i++) { const double a = fabs(lout[i]); if (!(a == a) || a > 1e9) { pk = 1e9; break; } if (a > pk) pk = a; }
            const int a0 = LN[li] / 4, b0 = LN[li];   /* the level over the last three quarters */
            Mf(20 * log10(rms(lout, a0, b0) / (rms(LW[li], a0, b0) + 1e-12) + 1e-12), "loop_%s_level_db", LOOPS[li]);
            Mf(20 * log10(pk + 1e-12), "loop_%s_peak_db", LOOPS[li]);
            Mf(0, "loop_%s_hash", LOOPS[li]); MET[nmet - 1].is_hash = 1; MET[nmet - 1].h = fnv(lout, LN[li]);
        }
        fprintf(jf, "%s  {\"name\": \"%s\", \"type\": %d, \"family\": \"%s\", \"ratio\": %.5f, \"knobs\": [%d,%d,%d,%d,%d], \"metrics\": {", first ? "" : ",\n", c->name, c->type, c->fam == 2 ? "loops_only" : c->fam ? "shifter" : "octave_down", c->ratio, c->qm[0], c->qm[1], c->qm[2], c->qm[3], c->qm[4]);
        first = 0;
        for (int i = 0; i < nmet; i++) {
            if (MET[i].is_hash) fprintf(jf, "%s\"%s\": \"%08x\"", i ? ", " : "", MET[i].k, MET[i].h);
            else if (MET[i].v != MET[i].v) fprintf(jf, "%s\"%s\": null", i ? ", " : "", MET[i].k);
            else fprintf(jf, "%s\"%s\": %.3f", i ? ", " : "", MET[i].k, MET[i].v);
        }
        fprintf(jf, "}}");
        if (pf && LW[1] && LW[4]) { const perf_t p = perf_run(c, qd); fprintf(pf, "%s  \"%s\": {\"mean_ns\": %.0f, \"p99_ns\": %.0f, \"max_ns\": %.0f}", pfirst ? "" : ",\n", c->name, p.mean, p.p99, p.max); pfirst = 0; }
        fflush(jf);
    }
    fprintf(jf, "\n ]\n}\n"); if (pf) { fprintf(pf, "\n }\n}\n"); fclose(pf); }
    if (outf) fclose(jf);
    return 0;
}
