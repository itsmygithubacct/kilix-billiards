/*
 * Kilix Billiards sound bank: every cue is synthesized here, deterministically,
 * from damped sinusoid modes, filtered xorshift noise and simple FM, then
 * peak-normalized and written as 44.1 kHz mono PCM16.  Nothing is sampled or
 * recorded.  The arithmetic uses only IEEE add/multiply/divide and floor (no
 * libm transcendentals), so the bytes are the same on every conforming build;
 * `make check-audio` compares them with the committed WAVs.
 */
#include "kb_audio.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FS ((double)KB_AUDIO_SAMPLE_RATE)
#define PI 3.14159265358979323846
#define TWO_PI 6.28318530717958647692
#define LN2 0.69314718055994530942

/* --- durations and names ----------------------------------------------- */

#define SEC(x) ((uint32_t)((x) * KB_AUDIO_SAMPLE_RATE))
/* Music loops: whole bars, so the loop point falls on a downbeat. */
#define TITLE_BEAT (60.0 / 96.0)
#define MATCH_BEAT (60.0 / 80.0)

static const uint32_t durations[KB_AUDIO_CUE_COUNT] = {
    [KB_AUDIO_CUE_BREAK] = SEC(0.60),
    [KB_AUDIO_CUE_BALL_CONTACT] = SEC(0.12),
    [KB_AUDIO_CUE_CUSHION] = SEC(0.25),
    [KB_AUDIO_CUE_POCKET] = SEC(1.00),
    [KB_AUDIO_CUE_FOUL] = SEC(0.70),
    [KB_AUDIO_CUE_WIN] = SEC(2.00),
    [KB_AUDIO_CUE_CUE_SOFT] = SEC(0.15),
    [KB_AUDIO_CUE_CUE_MEDIUM] = SEC(0.15),
    [KB_AUDIO_CUE_CUE_HARD] = SEC(0.18),
    [KB_AUDIO_CUE_BALL_CONTACT_SOFT] = SEC(0.10),
    [KB_AUDIO_CUE_BALL_CONTACT_MEDIUM] = SEC(0.12),
    [KB_AUDIO_CUE_BALL_CONTACT_HARD] = SEC(0.14),
    [KB_AUDIO_CUE_CUSHION_SOFT] = SEC(0.22),
    [KB_AUDIO_CUE_CUSHION_MEDIUM] = SEC(0.25),
    [KB_AUDIO_CUE_CUSHION_HARD] = SEC(0.30),
    [KB_AUDIO_CUE_SCRATCH] = SEC(1.10),
    [KB_AUDIO_CUE_TURN] = SEC(0.90),
    [KB_AUDIO_CUE_LOSS] = SEC(1.80),
    [KB_AUDIO_CUE_UI_MOVE] = SEC(0.05),
    [KB_AUDIO_CUE_UI_CONFIRM] = SEC(0.25),
    [KB_AUDIO_CUE_AMBIENCE] = SEC(8.0),
    [KB_AUDIO_CUE_MUSIC] = SEC(4.0 * MATCH_BEAT),
    [KB_AUDIO_CUE_UI_BACK] = SEC(0.25),
    [KB_AUDIO_CUE_TITLE_MUSIC] = SEC(32.0 * TITLE_BEAT),
    [KB_AUDIO_CUE_MATCH_MUSIC] = SEC(32.0 * MATCH_BEAT),
    [KB_AUDIO_CUE_ROLL] = SEC(2.0),
    [KB_AUDIO_CUE_RACK] = SEC(0.80),
    [KB_AUDIO_CUE_APPLAUSE] = SEC(3.0),
    [KB_AUDIO_CUE_POWER_TICK] = SEC(0.03),
};

const char *kb_audio_cue_name(kb_audio_cue cue) {
    static const char *const names[KB_AUDIO_CUE_COUNT] = {
        "break","ball-contact","cushion","pocket","foul","win",
        "cue-soft","cue-medium","cue-hard","ball-contact-soft",
        "ball-contact-medium","ball-contact-hard","cushion-soft","cushion-medium","cushion-hard","scratch",
        "turn","loss","ui-move","ui-confirm","ambience","music",
        "ui-back","title-music","match-music","roll","rack","applause","power-tick"
    };
    return cue < KB_AUDIO_CUE_COUNT ? names[cue] : "invalid";
}

size_t kb_audio_cue_samples(kb_audio_cue cue) {
    return cue < KB_AUDIO_CUE_COUNT ? durations[cue] : 0u;
}

bool kb_audio_cue_loops(kb_audio_cue cue) {
    return cue == KB_AUDIO_CUE_AMBIENCE || cue == KB_AUDIO_CUE_MUSIC || cue == KB_AUDIO_CUE_TITLE_MUSIC ||
           cue == KB_AUDIO_CUE_MATCH_MUSIC || cue == KB_AUDIO_CUE_ROLL;
}

/* --- deterministic math -------------------------------------------------- */

static double ksin(double x)
{
    x -= TWO_PI * floor(x / TWO_PI + 0.5);
    if (x > PI * 0.5) x = PI - x;
    else if (x < -PI * 0.5) x = -PI - x;
    double x2 = x * x;
    return x * (1.0 - x2 / 6.0 * (1.0 - x2 / 20.0 * (1.0 - x2 / 42.0 * (1.0 - x2 / 72.0 * (1.0 - x2 / 110.0)))));
}

static double kexp(double x)
{
    int halvings = 0;
    while ((x > 0.5 || x < -0.5) && halvings < 60) {
        x *= 0.5;
        ++halvings;
    }
    double r = 1.0 + x * (1.0 + x / 2.0 * (1.0 + x / 3.0 * (1.0 + x / 4.0 * (1.0 + x / 5.0 * (1.0 + x / 6.0 * (1.0 + x / 7.0))))));
    while (halvings-- > 0) r *= r;
    return r;
}

static double midi_hz(double note) { return 440.0 * kexp(LN2 * (note - 69.0) / 12.0); }

/* One-pole low-pass coefficient for a cutoff in Hz. */
static double lp_coef(double hz) { return 1.0 - kexp(-TWO_PI * hz / FS); }

/* --- the work buffer ------------------------------------------------------ */

typedef struct synth {
    double *b;
    size_t n;
    bool wrap;      /* tails past the end continue at the start (seamless loop) */
    uint32_t rng;
} synth;

static double rnd(synth *s)
{
    uint32_t x = s->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s->rng = x;
    return (double)x / 2147483648.0 - 1.0; /* [-1, 1) */
}

static double rnd01(synth *s) { return (rnd(s) + 1.0) * 0.5; }

static void put(synth *s, double at, size_t k, double v)
{
    double pos = floor(at * FS + 0.5);
    if (pos < 0) return;
    size_t i = (size_t)pos + k;
    if (i >= s->n) {
        if (!s->wrap) return;
        i %= s->n;
    }
    s->b[i] += v;
}

static size_t span(double seconds) { return seconds > 0 ? (size_t)(seconds * FS) : 0u; }

/* A damped sinusoid: amp * e^(-t/decay) * sin(2 pi f t + phase), with an
 * optional linear attack. */
static void mode(synth *s, double at, double hz, double decay, double amp, double attack, double phase)
{
    if (hz <= 0 || hz >= FS * 0.48 || decay <= 0 || amp == 0) return;
    size_t len = span(decay * 7.0);
    double d = kexp(-1.0 / (decay * FS)), env = amp, w = TWO_PI * hz / FS;
    size_t att = span(attack);
    for (size_t k = 0; k < len; ++k) {
        double a = env;
        if (k < att) a *= (double)k / (double)att;
        put(s, at, k, a * ksin(w * (double)k + phase));
        env *= d;
    }
}

/* Decaying noise burst through a one-pole low-pass and high-pass. */
static void burst(synth *s, double at, double decay, double amp, double lp_hz, double hp_hz)
{
    size_t len = span(decay * 6.0);
    double d = kexp(-1.0 / (decay * FS)), env = amp, a = lp_coef(lp_hz), h = lp_coef(hp_hz), y = 0, low = 0;
    for (size_t k = 0; k < len; ++k) {
        y += a * (rnd(s) - y);
        low += h * (y - low);
        put(s, at, k, env * (y - low) * 2.0);
        env *= d;
    }
}

/* --- instruments -------------------------------------------------------- */

/* Two resin balls meeting: a bright, very short clack. */
static void click(synth *s, double at, double intensity, double amp)
{
    double j = 1.0 + rnd(s) * 0.025, bright = 0.45 + 0.55 * intensity;
    mode(s, at, 2650.0 * j, 0.020, amp, 0, rnd(s));
    mode(s, at, 3920.0 * j, 0.013, amp * 0.62 * bright, 0, rnd(s));
    mode(s, at, 5240.0 * j, 0.009, amp * 0.42 * bright, 0, rnd(s));
    mode(s, at, 7410.0 * j, 0.006, amp * 0.28 * bright * bright, 0, rnd(s));
    mode(s, at, 1180.0 * j, 0.006, amp * 0.22, 0, rnd(s));
    burst(s, at, 0.0012, amp * 0.9 * intensity, 12000.0, 1800.0);
}

/* Leather tip on the cue ball: a duller tock with the shaft's low thump,
 * then the ball itself ringing. */
static void strike(synth *s, double at, double intensity)
{
    mode(s, at, 960.0, 0.011, 0.55, 0.0003, 0);
    mode(s, at, 1870.0, 0.007, 0.38, 0.0003, 0.4);
    mode(s, at, 3050.0, 0.004, 0.25 * intensity, 0.0003, 1.1);
    mode(s, at, 150.0, 0.028, 0.50, 0.0008, 0);
    mode(s, at, 310.0, 0.016, 0.22, 0.0008, 0);
    burst(s, at, 0.0025, 0.45 + 0.4 * intensity, 4200.0, 300.0);
    click(s, at + 0.0015, intensity * 0.8, 0.30 + 0.25 * intensity);
}

/* Ball into the rubber cushion and the wooden rail behind it. */
static void thud(synth *s, double at, double intensity)
{
    double body = 0.5 + 0.5 * intensity;
    mode(s, at, 92.0, 0.040, 0.55, 0.0012, 0);
    mode(s, at, 168.0, 0.028, 0.40, 0.0012, 0.3);
    mode(s, at, 255.0, 0.018, 0.35, 0.0010, 0.7);
    mode(s, at, 430.0, 0.022, 0.50 * body, 0.0006, 0.2);
    mode(s, at, 655.0, 0.015, 0.40 * body, 0.0005, 1.3);
    mode(s, at, 980.0, 0.009, 0.28 * body, 0.0004, 0.9);
    burst(s, at, 0.006, 0.55, 1800.0, 120.0);
    click(s, at, intensity * 0.5, 0.10 * intensity);
}

/* Filtered rumble with a slow wobble: a ball rolling along a gully or cloth. */
static void rumble(synth *s, double at, double len, double amp, double lp_hz, double wobble_hz, double fade_in,
                   double fade_out)
{
    size_t n = span(len), in = span(fade_in), out = span(fade_out);
    double a = lp_coef(lp_hz), y = 0, y2 = 0, w = TWO_PI * wobble_hz / FS;
    for (size_t k = 0; k < n; ++k) {
        y += a * (rnd(s) - y);
        y2 += a * (y - y2);
        double e = amp;
        if (k < in) e *= (double)k / (double)in;
        if (k + out > n) e *= (double)(n - k) / (double)(out ? out : 1);
        put(s, at, k, e * y2 * 6.0 * (0.75 + 0.25 * ksin(w * (double)k)));
    }
}

/* Ball dropping into a pocket, rattling down the return and stopping. */
static void pocket_drop(synth *s, double at, double depth)
{
    mode(s, at, 112.0 * depth, 0.060, 0.95, 0.0015, 0);
    mode(s, at, 205.0 * depth, 0.040, 0.50, 0.0015, 0.5);
    mode(s, at, 720.0, 0.020, 0.50, 0.0004, 0.2);
    mode(s, at, 1120.0, 0.012, 0.25, 0.0004, 0.8);
    burst(s, at, 0.008, 0.55, 2200.0, 120.0);
    click(s, at, 0.35, 0.22);
    rumble(s, at + 0.09, 0.70, 0.55, 600.0, 17.0, 0.08, 0.25);
    double t = at + 0.14;
    while (t < at + 0.72) {
        click(s, t, 0.15 + 0.2 * rnd01(s), 0.05 + 0.06 * rnd01(s));
        t += 0.04 + 0.05 * rnd01(s);
    }
    click(s, at + 0.80, 0.55, 0.42);
    mode(s, at + 0.80, 180.0, 0.03, 0.25, 0.001, 0);
}

static void marimba(synth *s, double at, double note, double amp, double decay)
{
    double f = midi_hz(note);
    mode(s, at, f, decay, amp, 0.0008, 0);
    mode(s, at, f * 3.93, decay * 0.30, amp * 0.30, 0.0005, 0.3);
    mode(s, at, f * 9.2, decay * 0.10, amp * 0.10, 0.0003, 0.6);
    burst(s, at, 0.002, amp * 0.12, 3000.0, 200.0);
}

static void vibes(synth *s, double at, double note, double amp, double decay)
{
    double f = midi_hz(note), w = TWO_PI * f / FS, w4 = w * 4.0, trem = TWO_PI * 5.5 / FS;
    size_t len = span(decay * 6.0), att = span(0.002);
    double d = kexp(-1.0 / (decay * FS)), d4 = kexp(-1.0 / (decay * 0.22 * FS)), e = amp, e4 = amp * 0.28;
    for (size_t k = 0; k < len; ++k) {
        double a = k < att ? (double)k / (double)att : 1.0;
        double v = e * ksin(w * (double)k) + e4 * ksin(w4 * (double)k + 0.5);
        put(s, at, k, a * v * (0.8 + 0.2 * ksin(trem * (double)k)));
        e *= d;
        e4 *= d4;
    }
}

/* Electric piano: two-operator FM whose brightness fades as the note rings. */
static void epiano(synth *s, double at, double note, double amp, double dur)
{
    double f = midi_hz(note), w = TWO_PI * f / FS;
    size_t len = span(dur + 0.12), att = span(0.003), rel = span(0.10), hold = span(dur);
    double dec = kexp(-1.0 / (1.8 * FS)), idx_d = kexp(-1.0 / (0.30 * FS)), e = amp, idx = 1.5;
    for (size_t k = 0; k < len; ++k) {
        double a = e;
        if (k < att) a *= (double)k / (double)att;
        if (k > hold) a *= k - hold < rel ? 1.0 - (double)(k - hold) / (double)rel : 0.0;
        double ph = w * (double)k;
        double v = ksin(ph + (idx + 0.25) * ksin(ph)) + 0.12 * ksin(ph * 7.0) * idx;
        put(s, at, k, a * v);
        e *= dec;
        idx *= idx_d;
    }
}

static void bass(synth *s, double at, double note, double amp, double dur)
{
    double f = midi_hz(note), w = TWO_PI * f / FS;
    size_t len = span(dur + 0.08), att = span(0.004), rel = span(0.07), hold = span(dur);
    double d = kexp(-1.0 / (0.9 * FS)), e = amp;
    for (size_t k = 0; k < len; ++k) {
        double a = e;
        if (k < att) a *= (double)k / (double)att;
        if (k > hold) a *= k - hold < rel ? 1.0 - (double)(k - hold) / (double)rel : 0.0;
        double ph = w * (double)k;
        put(s, at, k, a * (ksin(ph) + 0.35 * ksin(2.0 * ph) + 0.10 * ksin(3.0 * ph)));
        e *= d;
    }
    burst(s, at, 0.004, amp * 0.20, 1200.0, 100.0);
}

/* Brushes and a quiet ride: high-passed noise. */
static void hat(synth *s, double at, double amp, double decay) { burst(s, at, decay, amp, 12000.0, 6000.0); }

static void swish(synth *s, double at, double amp)
{
    size_t len = span(0.16), att = span(0.03);
    double a = lp_coef(9000.0), h = lp_coef(2500.0), y = 0, low = 0;
    for (size_t k = 0; k < len; ++k) {
        y += a * (rnd(s) - y);
        low += h * (y - low);
        double e = k < att ? (double)k / (double)att : 1.0 - (double)(k - att) / (double)(len - att);
        put(s, at, k, amp * e * (y - low) * 2.0);
    }
}

static void clap(synth *s, double at, double amp, double tone)
{
    burst(s, at, 0.004, amp * 0.6, 2400.0 * tone, 700.0);
    burst(s, at + 0.006, 0.004, amp * 0.7, 2600.0 * tone, 700.0);
    burst(s, at + 0.011, 0.014, amp, 2800.0 * tone, 650.0);
}

/* --- cues ---------------------------------------------------------------- */

static void ball_contact(synth *s, double intensity)
{
    click(s, 0.0, intensity, 0.5 + 0.5 * intensity);
}

static void cue_strike(synth *s, double intensity) { strike(s, 0.0, intensity); }

static void break_shot(synth *s)
{
    strike(s, 0.0, 1.0);
    /* the cue ball into the head ball, then the rack crackling apart */
    double t = 0.028;
    click(s, t, 1.0, 1.0);
    for (int i = 0; i < 18; ++i) {
        t += 0.002 + 0.010 * rnd01(s) * (1.0 + (double)i * 0.12);
        click(s, t, 0.5 + 0.5 * rnd01(s), 0.85 * kexp(-(double)i * 0.13));
    }
    burst(s, 0.03, 0.05, 0.10, 3000.0, 400.0);
}

static void rack(synth *s)
{
    double t = 0.0;
    rumble(s, 0.0, 0.5, 0.25, 1800.0, 9.0, 0.05, 0.15);
    for (int i = 0; i < 15; ++i) {
        click(s, t, 0.25 + 0.35 * rnd01(s), 0.25 + 0.2 * rnd01(s));
        t += 0.015 + 0.03 * rnd01(s);
    }
    mode(s, 0.56, 520.0, 0.030, 0.55, 0.0005, 0);
    mode(s, 0.56, 1310.0, 0.012, 0.30, 0.0003, 0.4);
    burst(s, 0.56, 0.004, 0.35, 5000.0, 300.0);
}

static void applause(synth *s)
{
    for (int c = 0; c < 16; ++c) {
        double period = 0.19 + 0.08 * rnd01(s), t = 0.02 + 0.25 * rnd01(s), end = 1.9 + 0.9 * rnd01(s);
        double tone = 0.8 + 0.5 * rnd01(s), amp = 0.5 + 0.5 * rnd01(s);
        while (t < end) {
            double env = t < 0.3 ? t / 0.3 : t > 1.6 ? 1.0 - (t - 1.6) / 1.4 : 1.0;
            if (env > 0) clap(s, t, amp * env * (0.7 + 0.3 * rnd01(s)), tone);
            t += period * (0.9 + 0.2 * rnd01(s));
        }
    }
}

/* Pool-hall room tone: low air, a distant murmur, the odd far-off clack. */
static void ambience(synth *s)
{
    size_t n = s->n, x = span(0.5);
    double *tmp = calloc(n + x, sizeof *tmp);
    if (!tmp) return;
    double a = lp_coef(170.0), y = 0, y2 = 0, m = lp_coef(900.0), mh = lp_coef(260.0), my = 0, ml = 0;
    for (size_t k = 0; k < n + x; ++k) {
        y += a * (rnd(s) - y);
        y2 += a * (y - y2);
        my += m * (rnd(s) - my);
        ml += mh * (my - ml);
        double t = (double)k / FS;
        double am = 0.55 + 0.25 * ksin(TWO_PI * 0.25 * t) + 0.12 * ksin(TWO_PI * 0.625 * t + 1.0) +
                    0.08 * ksin(TWO_PI * 1.375 * t + 2.0);
        tmp[k] = y2 * 9.0 + (my - ml) * 0.9 * am;
    }
    /* crossfade the overlap into the start so the loop is seamless */
    for (size_t k = 0; k < n; ++k) {
        double v = tmp[k];
        if (k < x) {
            double w = (double)k / (double)x;
            v = tmp[k] * w + tmp[n + k] * (1.0 - w);
        }
        s->b[k] += v;
    }
    free(tmp);
    for (size_t k = 0; k < n; ++k) s->b[k] += 0.012 * ksin(TWO_PI * 120.0 * (double)k / FS);
    static const double clacks[] = {1.30, 1.37, 4.72, 6.20, 6.26, 6.31};
    for (size_t i = 0; i < sizeof clacks / sizeof clacks[0]; ++i) {
        mode(s, clacks[i], 2650.0, 0.020, 0.05, 0.0003, 0);
        mode(s, clacks[i], 3920.0, 0.012, 0.02, 0.0003, 0);
    }
}

static void roll(synth *s)
{
    size_t n = s->n, x = span(0.4);
    double *tmp = calloc(n + x, sizeof *tmp);
    if (!tmp) return;
    double a = lp_coef(230.0), b = lp_coef(650.0), y = 0, y2 = 0, z = 0;
    for (size_t k = 0; k < n + x; ++k) {
        double r = rnd(s);
        y += a * (r - y);
        y2 += a * (y - y2);
        z += b * (r - z);
        double t = (double)k / FS;
        tmp[k] = (y2 * 8.0 + z * 0.8) * (0.8 + 0.2 * ksin(TWO_PI * 11.0 * t));
    }
    for (size_t k = 0; k < n; ++k) {
        double v = tmp[k];
        if (k < x) {
            double w = (double)k / (double)x;
            v = tmp[k] * w + tmp[n + k] * (1.0 - w);
        }
        s->b[k] += v;
    }
    free(tmp);
}

/* --- music ---------------------------------------------------------------- */

typedef struct chord { double bass; double notes[4]; } chord;

/* A relaxed swing loop in F: electric piano comping, walking bass, brushes
 * and a vibraphone tune. */
static void title_music(synth *s)
{
    static const chord bars[8] = {
        {41, {53, 57, 60, 64}}, /* Fmaj7 */
        {38, {53, 57, 60, 62}}, /* Dm7 */
        {43, {53, 58, 62, 65}}, /* Gm7 */
        {36, {52, 55, 58, 62}}, /* C9 */
        {41, {53, 57, 60, 64}}, /* Fmaj7 */
        {38, {54, 57, 60, 62}}, /* D7 */
        {43, {53, 58, 62, 64}}, /* Gm7 / C */
        {41, {53, 57, 62, 67}}, /* F6/9 */
    };
    static const double tune[][4] = { /* bar, beat, note, beats */
        {0, 0, 72, 1.0}, {0, 1.67, 69, 0.33}, {0, 2, 72, 1.5},
        {1, 0.67, 74, 0.33}, {1, 1, 77, 1.0}, {1, 2, 74, 0.67}, {1, 2.67, 72, 1.3},
        {2, 0, 70, 1.5}, {2, 2, 74, 0.67}, {2, 2.67, 77, 1.3},
        {3, 0, 76, 2.0}, {3, 3, 70, 1.0},
        {4, 0, 69, 1.0}, {4, 1, 72, 0.67}, {4, 1.67, 77, 1.3}, {4, 3, 76, 1.0},
        {5, 0, 74, 1.0}, {5, 1, 78, 1.5}, {5, 2.67, 74, 0.33}, {5, 3, 72, 1.0},
        {6, 0, 70, 1.0}, {6, 1, 74, 1.0}, {6, 2, 76, 1.0}, {6, 3, 79, 1.0},
        {7, 0, 77, 3.0},
    };
    const double beat = TITLE_BEAT, bar = 4.0 * beat;
    for (int b = 0; b < 8; ++b) {
        const chord *c = &bars[b];
        double t0 = (double)b * bar;
        /* comping: on 1, the swung "and" of 2, and 4 */
        static const double hits[][2] = {{0.0, 1.2}, {1.67, 0.9}, {3.0, 0.5}};
        for (int h = 0; h < 3; ++h)
            for (int i = 0; i < 4; ++i)
                epiano(s, t0 + hits[h][0] * beat + 0.006 * i, c->notes[i], h == 0 ? 0.16 : 0.12, hits[h][1] * beat);
        /* walking bass: root, third, fifth, a step into the next root */
        static const double walk[8][4] = {{41, 45, 48, 39}, {38, 41, 45, 42}, {43, 46, 38, 37}, {36, 40, 43, 40},
                                          {41, 45, 48, 39}, {38, 42, 45, 42}, {43, 46, 36, 40}, {41, 45, 48, 40}};
        for (int q = 0; q < 4; ++q) bass(s, t0 + q * beat, walk[b][q], 0.22, beat * 0.9);
        /* brushes: swish on 1 and 3, hat on 2 and 4, a soft swung ride */
        swish(s, t0, 0.10);
        swish(s, t0 + 2 * beat, 0.10);
        hat(s, t0 + beat, 0.12, 0.03);
        hat(s, t0 + 3 * beat, 0.12, 0.03);
        static const double ride[] = {0, 1, 1.67, 2, 3, 3.67};
        for (size_t r = 0; r < sizeof ride / sizeof ride[0]; ++r) hat(s, t0 + ride[r] * beat, 0.05, 0.08);
    }
    for (size_t i = 0; i < sizeof tune / sizeof tune[0]; ++i)
        vibes(s, tune[i][0] * bar + tune[i][1] * beat, tune[i][2], 0.20, 0.35 + 0.35 * tune[i][3] * beat);
}

/* A calmer loop in E-flat for play: sustained piano, half-note bass, a hat. */
static void match_music(synth *s, int bar_count)
{
    static const chord bars[8] = {
        {39, {51, 55, 58, 62}}, /* Ebmaj7 */
        {36, {51, 55, 58, 62}}, /* Cm9 */
        {44, {48, 51, 55, 56}}, /* Abmaj7 */
        {46, {51, 53, 56, 58}}, /* Bb7sus */
        {39, {51, 55, 58, 62}}, /* Ebmaj7 */
        {43, {50, 53, 55, 58}}, /* Gm7 */
        {44, {48, 51, 55, 58}}, /* Abmaj9 */
        {46, {50, 53, 56, 58}}, /* Bb7 */
    };
    const double beat = MATCH_BEAT, bar = 4.0 * beat;
    for (int b = 0; b < bar_count; ++b) {
        const chord *c = &bars[b];
        double t0 = (double)b * bar;
        for (int i = 0; i < 4; ++i) epiano(s, t0 + 0.012 * i, c->notes[i], 0.13, bar * 0.95);
        for (int i = 1; i < 4; ++i) epiano(s, t0 + 2.67 * beat + 0.01 * i, c->notes[i] + 12, 0.035, beat);
        bass(s, t0, c->bass, 0.20, beat * 1.8);
        bass(s, t0 + 2 * beat, c->bass + 7, 0.16, beat * 1.6);
        hat(s, t0 + beat, 0.07, 0.03);
        hat(s, t0 + 3 * beat, 0.07, 0.03);
        swish(s, t0, 0.05);
        if (b % 2 == 1) vibes(s, t0 + 1.67 * beat, c->notes[3] + 12, 0.08, 0.8);
    }
}

/* --- driver -------------------------------------------------------------- */

static double target_peak(kb_audio_cue cue)
{
    switch (cue) {
    case KB_AUDIO_CUE_UI_MOVE: case KB_AUDIO_CUE_POWER_TICK: return 0.40;
    case KB_AUDIO_CUE_UI_CONFIRM: case KB_AUDIO_CUE_UI_BACK: return 0.60;
    case KB_AUDIO_CUE_TURN: case KB_AUDIO_CUE_FOUL: case KB_AUDIO_CUE_LOSS: case KB_AUDIO_CUE_WIN: return 0.75;
    case KB_AUDIO_CUE_AMBIENCE: return 0.35;
    case KB_AUDIO_CUE_MUSIC: case KB_AUDIO_CUE_TITLE_MUSIC: case KB_AUDIO_CUE_MATCH_MUSIC: return 0.70;
    case KB_AUDIO_CUE_ROLL: return 0.70;
    case KB_AUDIO_CUE_APPLAUSE: return 0.70;
    case KB_AUDIO_CUE_CUE_SOFT: case KB_AUDIO_CUE_BALL_CONTACT_SOFT: case KB_AUDIO_CUE_CUSHION_SOFT: return 0.55;
    case KB_AUDIO_CUE_CUE_MEDIUM: case KB_AUDIO_CUE_BALL_CONTACT_MEDIUM: case KB_AUDIO_CUE_CUSHION_MEDIUM:
    case KB_AUDIO_CUE_BALL_CONTACT: case KB_AUDIO_CUE_CUSHION: return 0.75;
    default: return 0.89;
    }
}

static bool render(kb_audio_cue cue, synth *s)
{
    switch (cue) {
    case KB_AUDIO_CUE_BREAK: break_shot(s); break;
    case KB_AUDIO_CUE_CUE_SOFT: cue_strike(s, 0.3); break;
    case KB_AUDIO_CUE_CUE_MEDIUM: cue_strike(s, 0.6); break;
    case KB_AUDIO_CUE_CUE_HARD: cue_strike(s, 1.0); break;
    case KB_AUDIO_CUE_BALL_CONTACT_SOFT: ball_contact(s, 0.3); break;
    case KB_AUDIO_CUE_BALL_CONTACT: case KB_AUDIO_CUE_BALL_CONTACT_MEDIUM: ball_contact(s, 0.65); break;
    case KB_AUDIO_CUE_BALL_CONTACT_HARD: ball_contact(s, 1.0); break;
    case KB_AUDIO_CUE_CUSHION_SOFT: thud(s, 0.0, 0.3); break;
    case KB_AUDIO_CUE_CUSHION: case KB_AUDIO_CUE_CUSHION_MEDIUM: thud(s, 0.0, 0.6); break;
    case KB_AUDIO_CUE_CUSHION_HARD: thud(s, 0.0, 1.0); break;
    case KB_AUDIO_CUE_POCKET: pocket_drop(s, 0.0, 1.0); break;
    case KB_AUDIO_CUE_SCRATCH:
        pocket_drop(s, 0.0, 0.85);
        marimba(s, 0.42, 52, 0.45, 0.30);
        marimba(s, 0.58, 48, 0.50, 0.40);
        break;
    case KB_AUDIO_CUE_FOUL:
        marimba(s, 0.0, 64, 0.8, 0.30);
        marimba(s, 0.16, 60, 0.9, 0.40);
        break;
    case KB_AUDIO_CUE_TURN:
        vibes(s, 0.0, 79, 0.5, 0.35);
        vibes(s, 0.11, 84, 0.6, 0.45);
        break;
    case KB_AUDIO_CUE_WIN: {
        static const double arp[] = {72, 76, 79, 84};
        for (int i = 0; i < 4; ++i) vibes(s, 0.12 * i, arp[i], 0.6, 0.5);
        static const double chordn[] = {72, 76, 79, 83};
        for (int i = 0; i < 4; ++i) vibes(s, 0.52 + 0.01 * i, chordn[i], 0.35, 0.8);
        break;
    }
    case KB_AUDIO_CUE_LOSS:
        vibes(s, 0.0, 67, 0.6, 0.45);
        vibes(s, 0.30, 63, 0.6, 0.45);
        vibes(s, 0.60, 60, 0.6, 0.7);
        marimba(s, 0.60, 48, 0.5, 0.5);
        break;
    case KB_AUDIO_CUE_UI_MOVE:
        mode(s, 0.0, 1850.0, 0.008, 1.0, 0.0003, 0);
        mode(s, 0.0, 4100.0, 0.003, 0.3, 0.0002, 0);
        break;
    case KB_AUDIO_CUE_UI_CONFIRM:
        marimba(s, 0.0, 84, 0.8, 0.10);
        marimba(s, 0.07, 91, 0.8, 0.14);
        break;
    case KB_AUDIO_CUE_UI_BACK:
        marimba(s, 0.0, 79, 0.8, 0.10);
        marimba(s, 0.07, 72, 0.8, 0.14);
        break;
    case KB_AUDIO_CUE_POWER_TICK:
        mode(s, 0.0, 3200.0, 0.003, 1.0, 0.0002, 0);
        break;
    case KB_AUDIO_CUE_AMBIENCE: ambience(s); break;
    case KB_AUDIO_CUE_ROLL: roll(s); break;
    case KB_AUDIO_CUE_RACK: rack(s); break;
    case KB_AUDIO_CUE_APPLAUSE: applause(s); break;
    case KB_AUDIO_CUE_MUSIC: match_music(s, 1); break;
    case KB_AUDIO_CUE_TITLE_MUSIC: title_music(s); break;
    case KB_AUDIO_CUE_MATCH_MUSIC: match_music(s, 8); break;
    default: return false;
    }
    return true;
}

bool kb_audio_synthesize(kb_audio_cue cue, uint8_t volume, int16_t *out, size_t cap, size_t *written)
{
    size_t count = kb_audio_cue_samples(cue);
    if (written) *written = 0;
    if (!out || !written || volume > 100u || count == 0u || cap < count) return false;
    synth s = {calloc(count, sizeof(double)), count, kb_audio_cue_loops(cue), 0x9e3779b9u ^ ((uint32_t)cue * 2654435761u)};
    if (!s.b) return false;
    if (!render(cue, &s)) {
        free(s.b);
        return false;
    }
    /* one-shots fade out over their last 10 ms so nothing is cut mid-ring */
    if (!s.wrap) {
        size_t fade = span(0.010) < count ? span(0.010) : count;
        for (size_t k = 0; k < fade; ++k) s.b[count - 1u - k] *= (double)k / (double)fade;
    }
    double peak = 0;
    for (size_t k = 0; k < count; ++k) {
        double v = s.b[k] < 0 ? -s.b[k] : s.b[k];
        if (v > peak) peak = v;
    }
    double gain = peak > 0 ? target_peak(cue) / peak * (double)volume / 100.0 * 32767.0 : 0.0;
    for (size_t k = 0; k < count; ++k) {
        double v = floor(s.b[k] * gain + 0.5);
        if (v > 32767.0) v = 32767.0;
        if (v < -32768.0) v = -32768.0;
        out[k] = (int16_t)v;
    }
    free(s.b);
    *written = count;
    return true;
}

/* --- runtime mapping ------------------------------------------------------ */

kb_audio_cue kb_audio_impact_cue(kb_audio_impact_family family, uint32_t impulse)
{
    /* soft/medium thresholds in milli N*s, measured on v2 play: half of all
     * ball contacts are below 133, nine in ten below 610 */
    static const uint32_t soft[KB_AUDIO_IMPACT_FAMILY_COUNT] = {260u, 80u, 120u};
    static const uint32_t hard[KB_AUDIO_IMPACT_FAMILY_COUNT] = {560u, 450u, 480u};
    static const kb_audio_cue cues[KB_AUDIO_IMPACT_FAMILY_COUNT][3] = {
        {KB_AUDIO_CUE_CUE_SOFT, KB_AUDIO_CUE_CUE_MEDIUM, KB_AUDIO_CUE_CUE_HARD},
        {KB_AUDIO_CUE_BALL_CONTACT_SOFT, KB_AUDIO_CUE_BALL_CONTACT_MEDIUM, KB_AUDIO_CUE_BALL_CONTACT_HARD},
        {KB_AUDIO_CUE_CUSHION_SOFT, KB_AUDIO_CUE_CUSHION_MEDIUM, KB_AUDIO_CUE_CUSHION_HARD}};
    if (family >= KB_AUDIO_IMPACT_FAMILY_COUNT) return KB_AUDIO_CUE_COUNT;
    unsigned level = impulse < soft[family] ? 0u : impulse < hard[family] ? 1u : 2u;
    return cues[family][level];
}

uint16_t kb_audio_impulse_gain(uint32_t impulse)
{
    /* 160 + 840 * ln(1 + i/20) / ln(61), reaching 1000 at 1200 */
    if (impulse >= 1200u) return 1000u;
    double g = 160.0 + 840.0 * log(1.0 + (double)impulse / 20.0) / log(61.0);
    if (g > 1000.0) g = 1000.0;
    return (uint16_t)(g + 0.5);
}

int16_t kb_audio_world_pan(int32_t x, int32_t half_width)
{
    if (half_width <= 0) return 0;
    int64_t pan = (int64_t)x * 1000 / half_width;
    if (pan > 1000) pan = 1000;
    if (pan < -1000) pan = -1000;
    return (int16_t)pan;
}

void kb_audio_frame_reset(kb_audio_frame *frame)
{
    if (frame) *frame = (kb_audio_frame){0};
}

static void frame_count_add(uint32_t *value)
{
    if (*value < UINT32_MAX) ++*value;
}

bool kb_audio_frame_add_cue(kb_audio_frame *frame, kb_audio_cue cue, uint16_t gain, int16_t pan)
{
    if (!frame || cue >= KB_AUDIO_CUE_COUNT || gain > 1000u || pan < -1000 || pan > 1000) return false;
    frame_count_add(&frame->submitted);
    for (uint8_t i = 0; i < frame->count; ++i)
        if (frame->events[i].family == 0 && frame->events[i].cue == cue) {
            frame_count_add(&frame->coalesced);
            if (gain > frame->events[i].gain_milli) {
                frame->events[i].gain_milli = gain;
                frame->events[i].pan_milli = pan;
            }
            return true;
        }
    if (frame->count >= KB_AUDIO_FRAME_CAPACITY) {
        frame->overflowed = true;
        frame_count_add(&frame->dropped);
        return false;
    }
    frame->events[frame->count++] = (kb_audio_event){cue, gain, pan, 0, 0};
    return true;
}

/* Keeps the KB_AUDIO_FAMILY_EVENTS strongest impacts of each family in a
 * frame: a weaker one is merged into the frame's softest of its family. */
bool kb_audio_frame_add_impact(kb_audio_frame *frame, kb_audio_impact_family family, uint32_t impulse, int32_t x,
                               int32_t half_width)
{
    kb_audio_cue cue = kb_audio_impact_cue(family, impulse);
    if (!frame || cue >= KB_AUDIO_CUE_COUNT) return false;
    frame_count_add(&frame->submitted);
    kb_audio_event ev = {cue, kb_audio_impulse_gain(impulse), kb_audio_world_pan(x, half_width), impulse,
                         (uint8_t)(family + 1u)};
    unsigned same = 0;
    int weakest = -1;
    for (uint8_t i = 0; i < frame->count; ++i) {
        if (frame->events[i].family != ev.family) continue;
        ++same;
        if (weakest < 0 || frame->events[i].impulse_milli < frame->events[weakest].impulse_milli) weakest = i;
    }
    if (same >= KB_AUDIO_FAMILY_EVENTS && weakest >= 0) {
        frame_count_add(&frame->coalesced);
        if (impulse > frame->events[weakest].impulse_milli) frame->events[weakest] = ev;
        return true;
    }
    if (frame->count >= KB_AUDIO_FRAME_CAPACITY) {
        frame->overflowed = true;
        frame_count_add(&frame->dropped);
        return false;
    }
    frame->events[frame->count++] = ev;
    return true;
}

static bool put_u16(FILE *f, uint16_t v)
{
    unsigned char b[2] = {(unsigned char)v, (unsigned char)(v >> 8)};
    return fwrite(b, 1u, sizeof(b), f) == sizeof(b);
}

static bool put_u32(FILE *f, uint32_t v)
{
    unsigned char b[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24)};
    return fwrite(b, 1u, sizeof(b), f) == sizeof(b);
}

bool kb_audio_write_wav(const char *path, kb_audio_cue cue, uint8_t volume)
{
    size_t count = kb_audio_cue_samples(cue), written = 0, i;
    int16_t *pcm;
    FILE *f;
    bool ok = false;
    if (!path || count == 0u || count > KB_AUDIO_MAX_SAMPLES) return false;
    pcm = malloc(count * sizeof(*pcm));
    if (!pcm || !kb_audio_synthesize(cue, volume, pcm, count, &written)) {
        free(pcm);
        return false;
    }
    f = fopen(path, "wb");
    if (!f) {
        free(pcm);
        return false;
    }
    ok = fwrite("RIFF", 1u, 4u, f) == 4u && put_u32(f, 36u + (uint32_t)count * 2u) &&
         fwrite("WAVEfmt ", 1u, 8u, f) == 8u && put_u32(f, 16u) && put_u16(f, 1u) && put_u16(f, 1u) &&
         put_u32(f, KB_AUDIO_SAMPLE_RATE) && put_u32(f, KB_AUDIO_SAMPLE_RATE * 2u) && put_u16(f, 2u) &&
         put_u16(f, 16u) && fwrite("data", 1u, 4u, f) == 4u && put_u32(f, (uint32_t)count * 2u);
    for (i = 0; ok && i < count; ++i) ok = put_u16(f, (uint16_t)pcm[i]);
    if (fclose(f) != 0) ok = false;
    free(pcm);
    if (!ok) remove(path);
    return ok;
}
