/* Measuring: a sine goes out and is compared with what comes back, over whole numbers of waves.
 * Nothing here knows about the chip. SPDX-License-Identifier: MIT */
#pragma once
#include <math.h>
#include <string.h>
#define RATE 88200
#define BLOCK 64                             /* frames at 88.2 kHz */
#define OVER 8                               /* the jacks are read 8 times per frame: 705.6 kHz */
#define TAPS 128
#define WAVE 8820                            /* one turn: every multiple of 10 Hz is exact */
#define HARM 7
static float wave[WAVE], fir[TAPS / 2];

static void measure_init(void)
{
    double sum = 0;
    for (int i = 0; i < WAVE; i++) wave[i] = sinf(6.28318531f * (float)i / WAVE);
    for (int k = 0; k < TAPS / 2; k++) {     /* flat to 20 kHz, closed from 68 kHz: nothing folds into what is heard */
        double x = k + 0.5, c = 2 * 38000.0 / (RATE * OVER), a = 3.14159265358979 * x / (TAPS / 2);
        fir[k] = (float)(sin(3.14159265358979 * c * x) / (3.14159265358979 * x) * (0.42 + 0.5 * cos(a) + 0.08 * cos(2 * a)));
        sum += 2 * fir[k];
    }
    for (int k = 0; k < TAPS / 2; k++) fir[k] /= (float)sum;
}

typedef struct { float h[TAPS + BLOCK * OVER]; uint32_t lo, hi; } intake_t;
static void intake(intake_t *q, const uint16_t *raw, float *out)          /* BLOCK x OVER readings to BLOCK samples, -1 .. 1 */
{
    uint32_t lo = 65535, hi = 0;
    memmove(q->h, q->h + BLOCK * OVER, TAPS * sizeof q->h[0]);
    for (int i = 0; i < BLOCK * OVER; i++) {
        uint32_t r = raw[i];
        if (r < lo) lo = r;
        if (r > hi) hi = r;
        q->h[TAPS + i] = ((float)r - 32768.0f) * (1.0f / 32768.0f);
    }
    q->lo = lo; q->hi = hi;
    for (int i = 0; i < BLOCK; i++) {
        const float *c = q->h + (i + 1) * OVER + TAPS / 2;
        float s = 0;
        for (int k = 0; k < TAPS / 2; k++) s += fir[k] * (c[k] + c[-1 - k]);
        out[i] = s;
    }
}

/* One job at a time: play a tone, let it settle, then listen for "count" frames (a multiple of WAVE). */
typedef struct {
    volatile uint32_t go;                   /* 1: working, 2: done */
    int jack, step, harms;                  /* step: frequency / 10; harms: how many harmonics to look at */
    uint32_t settle, count;
    float amp;
    double re[HARM], im[HARM], sum, sum2;
    uint32_t lo, hi;                        /* the lowest and highest single reading */
    float z[2][2];
} job_t;
static job_t job;
static uint32_t turn;                       /* where the tone is */
static float tone_amp;

static float band(job_t *j, float x)        /* 4th-order Butterworth low-pass at 20 kHz */
{
    static const float C[2][3] = {{0.2232133f, -0.1520541f, 0.0449074f}, {0.3099067f, -0.2111101f, 0.4507367f}};      /* b0, a1, a2 */
    for (int k = 0; k < 2; k++) {
        float y = C[k][0] * x + j->z[k][0];
        j->z[k][0] = 2 * C[k][0] * x - C[k][1] * y + j->z[k][1];
        j->z[k][1] = C[k][0] * x - C[k][2] * y;
        x = y;
    }
    return x;
}
static void job_block(const float *in, uint32_t lo, uint32_t hi, float *out)     /* what came in; what goes out */
{
    job_t *j = &job;
    int live = j->go == 1;
    float to = j->amp;                      /* (it plays on after the job, until hush()) */
    if (live && !j->settle && lo < j->lo) j->lo = lo;
    if (live && !j->settle && hi > j->hi) j->hi = hi;
    for (int i = 0; i < BLOCK; i++) {
        tone_amp += tone_amp < to ? 0.002f : -0.002f;                    /* no clicks: full level takes 6 ms */
        if (tone_amp - to < 0.0021f && to - tone_amp < 0.0021f) tone_amp = to;
        out[i] = tone_amp * wave[turn];
        if (live) {
            float x = in[i], b = band(j, x);
            if (j->settle) j->settle--;
            else if (j->count) {
                uint32_t a = turn;
                j->sum += b; j->sum2 += (double)b * b;
                for (int k = 0; k < j->harms; k++) {
                    j->re[k] += (double)(x * wave[a]);
                    j->im[k] += (double)(x * wave[a + WAVE / 4 < WAVE ? a + WAVE / 4 : a + WAVE / 4 - WAVE]);
                    a += turn; if (a >= WAVE) a -= WAVE;
                }
                j->count--;
            }
        }
        turn += (uint32_t)j->step; if (turn >= WAVE) turn -= WAVE;
    }
    if (live && !j->settle && !j->count) j->go = 2;
}

static void hush(void) { job.amp = 0; }
static void job_wait(void);                  /* the main program's: until job.go is 2 */
typedef struct { float level, phase, thd, dc, rms; uint32_t lo, hi; } heard_t;
static heard_t listen(int jack, int hz, float amp, int harms, uint32_t settle, uint32_t count)
{
    heard_t h = {0};
    double n = count, s = 0;
    job.go = 0;
    __asm__ volatile("" ::: "memory");
    memset(job.re, 0, sizeof job.re); memset(job.im, 0, sizeof job.im); memset(job.z, 0, sizeof job.z);
    job.sum = job.sum2 = 0; job.lo = 65535; job.hi = 0;
    job.jack = jack; job.step = hz / 10; job.harms = harms; job.amp = amp; job.settle = settle; job.count = count;
    __asm__ volatile("" ::: "memory");
    job.go = 1;
    job_wait();
    if (harms) {
        h.level = (float)(2 / n * sqrt(job.re[0] * job.re[0] + job.im[0] * job.im[0]));
        h.phase = atan2f((float)job.im[0], (float)job.re[0]);
        for (int k = 1; k < harms; k++) s += job.re[k] * job.re[k] + job.im[k] * job.im[k];
        h.thd = h.level > 0 ? (float)(2 / n * sqrt(s)) / h.level : 1;
    }
    h.dc = (float)(job.sum / n);
    s = job.sum2 / n - (job.sum / n) * (job.sum / n);
    h.rms = s > 0 ? (float)sqrt(s) : 0;
    h.lo = job.lo; h.hi = job.hi;
    return h;
}

#define TENTH (RATE / 10)
#define TRIES 12
static const int HZ[TRIES] = {1000, 2000, 4000, 6000, 8000, 10000, 12000, 14000, 16000, 18000, 19000, 20000};
enum { AT_10K = 5 };
typedef struct {
    float db[TRIES];                        /* against 1 kHz */
    float top;                              /* Hz: 3 dB down; 0 = still within 3 dB at 20 kHz */
    float noise_db;                         /* noise up to 20 kHz against the loudest clean sine */
    float clip;                             /* output level, 0 .. 1, where distortion passes 1 %; 0 = it never does */
    int rail;                               /* .. because the converter's range ended */
    float rest;                             /* where the jack sits in silence: 0 .. 1, 0.5 = the middle */
    float gain;                             /* in / out, both as parts of full scale; negative = upside down */
} result_t;
static float decibel(float x) { return 20.0f * log10f(x > 1e-9f ? x : 1e-9f); }
static int railed(heard_t h) { return h.lo < 64 || h.hi > 65471; }
static int rough(heard_t h) { return h.thd > 0.01f || railed(h); }

static int measure(int jack, result_t *r)   /* 0: the cable came out */
{
    heard_t h, h2;
    float noise, lo = 0, hi = 0, amp, ref = 0, room, lag, ph;
    memset(r, 0, sizeof *r);
    h = listen(jack, 1000, 0, 0, 3 * TENTH, 10 * TENTH);                 /* silence */
    noise = h.rms;
    r->rest = 0.5f + 0.5f * h.dc;
    for (int k = 0; k <= 10; k++) {                                      /* louder and louder */
        float a = k ? 0.1f * (float)k : 0.05f;
        h = listen(jack, 1000, a, HARM, TENTH, 2 * TENTH);
        if (h.level < 0.02f * a) return 0;
        if (rough(h)) { hi = a; r->rail = railed(h); break; }
        lo = a;
    }
    if (hi > 0) {
        if (!(lo > 0)) lo = 0.005f;
        for (int k = 0; k < 6; k++) {
            float a = 0.5f * (lo + hi);
            h = listen(jack, 1000, a, HARM, TENTH, 2 * TENTH);
            if (rough(h)) { hi = a; r->rail = railed(h); } else lo = a;
        }
        r->clip = 0.5f * (lo + hi);
    }
    amp = 0.5f * lo;                                                     /* well inside what is clean */
    for (int k = 0; k < TRIES; k++) {
        h = listen(jack, HZ[k], amp, 1, TENTH, 2 * TENTH);
        if (!k) ref = h.level;
        r->db[k] = decibel(h.level / ref);
        if (k && !(r->top > 0) && r->db[k] < -3.0f)
            r->top = (float)HZ[k - 1] + (float)(HZ[k] - HZ[k - 1]) * (-3.0f - r->db[k - 1]) / (r->db[k] - r->db[k - 1]);
    }
    h = listen(jack, 1000, amp, 1, TENTH, 2 * TENTH);                    /* still there? and which way up */
    h2 = listen(jack, 1050, amp, 1, TENTH, 2 * TENTH);
    if (h.level < 0.02f * amp || h.level < 0.8f * ref || h.level > 1.25f * ref) return 0;
    lag = h2.phase - h.phase;                                            /* turn per 50 Hz: the delay */
    while (lag > 0) lag -= 6.28318531f;
    while (lag <= -6.28318531f) lag += 6.28318531f;
    ph = h.phase - lag * 20.0f;                                          /* .. taken away */
    r->gain = h.level / amp * (cosf(ph) < 0 ? -1.0f : 1.0f);
    room = 2 * (r->rest < 0.5f ? r->rest : 1 - r->rest);
    if (r->clip > 0) room = r->clip * h.level / amp;
    r->noise_db = decibel(noise * 1.41421356f / room);
    return 1;
}
