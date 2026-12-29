/* The real main.c on a pretend module with a pretend cable. Each jack has a known gain, treble loss, noise, clipping
 * and rest position; what the screen says must agree. sim CASE (0 .. 5)
 * SPDX-License-Identifier: MIT */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#define SIM_HOST
#define main_loop fw_main
#include "main.c"
#undef main_loop
#define PI 3.14159265358979323846

/* ---------------------------------------------------------- registers --- */
static struct { uint32_t a, v; } m[512]; static int nm;
static uint32_t *cell(uint32_t a) { for (int i = 0; i < nm; i++) if (m[i].a == a) return &m[i].v; m[nm].a = a; return &m[nm++].v; }
static uint8_t scr[8][132]; static int page_, col, bits, sh, cmds;
static int P(uint32_t port, int n) { return (*cell(port + 0x14) >> n) & 1; }
volatile uint32_t *reg(uint32_t a)
{
    static uint32_t d;
    if (a == ADC1 || a == ADC2) { d = 5; return &d; }
    if (a == LPTIM1) { d = 0x18; return &d; }
    return cell(a);
}
void sim_set(uint32_t a, uint32_t v)
{
    if (a >= 0x58020000u && a < 0x58024000u && (a & 0x3FF) == 0x18) {
        uint32_t *o = cell(a - 4), was = *o; *o = (*o | (v & 0xFFFF)) & ~(v >> 16);
        if (a == 0x58020418u && (*o & ~was & (1u << 13)) && !P(GPIOB, 12)) { sh = (sh << 1 | P(GPIOB, 15)) & 255;
            if (++bits == 8) { bits = 0; if (P(GPIOB, 14)) { if (col < 132) scr[page_][col++] = (uint8_t)sh; }
                else if (++cmds > 28) { if ((sh & 0xF8) == 0xB0) page_ = sh & 7; else if (sh < 16) col = (col & 0xF0) | sh; else if (sh < 32) col = (col & 15) | (sh & 15) << 4; } } }
        return; }
    if (a == RCC) { v &= ~((1u << 2) | (1u << 17) | (1u << 25) | (1u << 27) | (1u << 29)); if (v & 1) v |= 4; if (v & (1u << 16)) v |= 1u << 17; for (int p = 24; p <= 28; p += 2) if (v & (1u << p)) v |= 1u << (p + 1); }
    if (a == RCC + 0x10) v = (v & ~(7u << 3)) | (v & 7) << 3;
    if (a == PWR + 0x18) v |= 1u << 13;
    if (a == ADC1 + 8 || a == ADC2 + 8) v &= ~(1u << 31);
    *cell(a) = v;
}
static void picture(void) { puts("  +"); for (int y = 0; y < 64; y += 2) { printf("  |"); for (int x = 2; x < 130; x += 2) putchar((scr[y / 8][x] >> (y % 8)) & 3 ? '#' : ' '); puts("|"); } }
static int fails; static void ok(const char *w, int c) { printf("%s %s\n", c ? "ok  " : "FAIL", w); fails += !c; }

/* --------------------------------------------------- the pretend jacks --- */
typedef struct { double gain, corner, rest, clip, noise; } jack_t;       /* corner: Hz, 0 = none; clip: +- before the converter, 0 = none; noise: per reading (under 2e-5 the converter's own steps no longer behave as noise) */
typedef struct { jack_t j[JACKS]; const char *what; double top[2], ten[2], clipat[2]; } case_t;
static case_t CASE[] = {
    {{{-0.40, 15000, 0.00, 0, 2e-4}, {0.30, 9000, 0.80, 0, 5e-4}}, "MODEL upside down, soft treble, never clips; LEVEL resting near one end", {0}, {0}, {0}},
    {{{0.90, 0, 0.02, 0.45, 3e-3}, {-0.90, 0, -0.03, 0, 3e-5}}, "MODEL clips before the converter and is noisy; LEVEL as good as it gets", {0}, {0}, {0}},
    {{{-1.60, 4000, 0.00, 0, 1e-3}, {-0.12, 19500, -0.90, 0, 1e-3}}, "MODEL dull and overdriving the converter; LEVEL faint and off centre", {0}, {0}, {0}},
};
static jack_t *J; static int cable = -1, unplug_in = -1, music;         /* cable: the jack OUT 1 is in */
static double low[JACKS], hist[96], up[8][24];
static uint32_t wp; static long made; static int half_at, bad_out, slow;
static double out2_peak, out_peak[2], out_re[2], out_im[2], tune_n;
static double gauss(void)
{
    static uint64_t s = 88172645463325252ull; double t = 0;
    for (int k = 0; k < 4; k++) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; for (int i = 0; i < 4; i++) t += (double)((s >> (16 * i)) & 0xFFFF) / 65536.0 - 0.5; }
    return t * sqrt(12.0 / 16);
}
static void script(void);
static void idle(void)                       /* one block: the half that has played, through the cable, into the ring */
{
    uint32_t *q = half_at ? dma_out + 2 * BLOCK : dma_out;
    if (unplug_in >= 0 && unplug_in-- == 0) cable = -1;
    for (int i = 0; i < BLOCK; i++, made++) {
        double s = (int16_t)q[2 * i] / 32768.0, s2 = (int16_t)q[2 * i + 1] / 32768.0;
        if ((q[2 * i] >> 16) != (q[2 * i] & 0xFFFF)) bad_out++;
        if (fabs(s2) > out2_peak) out2_peak = fabs(s2);
        for (int k = 0; k < 2; k++) { double v = k ? s2 : s; if (fabs(v) > out_peak[k]) out_peak[k] = fabs(v); out_re[k] += v * sin(2 * PI * 440 * made / RATE); out_im[k] += v * cos(2 * PI * 440 * made / RATE); }
        tune_n++;
        memmove(hist, hist + 1, 23 * sizeof hist[0]); hist[23] = s;
        for (int p = 0; p < OVER; p++) {
            double v = 0; for (int k = 0; k < 24; k++) v += up[p][k] * hist[k];
            for (int j = 0; j < JACKS; j++) {
                double x = cable == j ? v * J[j].gain : 0;
                if (music && j == MODEL) x = 0.3 * sin(2 * PI * 440 * (made + p / 8.0) / RATE) + (music > 1 ? 0.9 * sin(2 * PI * 440 * (made + p / 8.0) / RATE) : 0);
                if (J[j].corner > 0) { low[j] += (x - low[j]) * (1 - exp(-2 * PI * J[j].corner / (RATE * OVER))); x = low[j]; }
                if (J[j].clip > 0) x = x > J[j].clip ? J[j].clip : x < -J[j].clip ? -J[j].clip : x;
                x += J[j].rest + J[j].noise * gauss();
                x = floor((x + 1) * 32768 + 0.5); dma_in[j][wp & (RING - 1)] = (uint16_t)(x < 0 ? 0 : x > 65535 ? 65535 : x);
            }
            if (!slow || (made & 1)) wp++;
        }
    }
    uint32_t left = RING - ((wp + 5) & (RING - 1));               /* (the DMA a few readings on by the time the interrupt runs) */
    *cell(ADC_STREAM(0) + 4) = left; *cell(ADC_STREAM(1) + 4) = left;
    *cell(DMA2) = half_at ? 1u << 11 : 1u << 10;
    half_at ^= 1;
    audio_irq();
    script();
}

/* ---------------------------------- what the right answers are --- */
static double loss(const jack_t *j, double hz)       /* dB, of the pretend jack's own low-pass */
{
    if (!(j->corner > 0)) return 0;
    double a = 1 - exp(-2 * PI * j->corner / (RATE * OVER)), w = 2 * PI * hz / (RATE * OVER);
    double re = 1 - (1 - a) * cos(w), im = (1 - a) * sin(w);
    return 20 * log10(a / sqrt(re * re + im * im));
}
static double thd_of(const jack_t *j, double a)      /* a sine of size a against the clip and the ends of the range */
{
    double re[8] = {0}, im[8] = {0}, s = 0;
    for (int i = 0; i < 4000; i++) { double t = 2 * PI * i / 4000, x = a * sin(t); if (j->clip > 0) x = fmax(-j->clip, fmin(j->clip, x)); x = fmax(-1, fmin(1, x + j->rest)); for (int k = 1; k < 8; k++) { re[k] += x * sin(k * t); im[k] += x * cos(k * t); } }
    for (int k = 2; k < 8; k++) s += re[k] * re[k] + im[k] * im[k];
    return sqrt(s) / sqrt(re[1] * re[1] + im[1] * im[1]);
}
static void judge(int j, const result_t *r)
{
    const jack_t *q = &J[j]; char w[100]; double top = 0, g1 = fabs(q->gain) * pow(10, loss(q, 1000) / 20), clip = 0, room, nb;
    for (double f = 1000; f <= 20000; f += 10) if (loss(q, f) - loss(q, 1000) < -3) { top = f; break; }
    double worst = 0; for (int k = 0; k < TRIES; k++) worst = fmax(worst, fabs(r->db[k] - (loss(q, HZ[k]) - loss(q, 1000))));
    for (double a = 0.005; a <= 1; a += 0.0005) if (thd_of(q, a * g1) > 0.01 || a * g1 + 3.5 * q->noise > 1 - fabs(q->rest) - 0.002) { clip = a; break; }
    room = clip > 0 ? clip * g1 : 1 - fabs(q->rest);
    nb = 20 * log10(sqrt(q->noise * q->noise + 1 / 12.0 / 32768 / 32768) * sqrt(20000 * 1.0262 / (RATE * OVER / 2.0)) * sqrt(2) / room);
    printf("  %s: top %.0f (true %.0f), treble off by %.3f dB at worst, clip %.3f (true %.3f) %s, noise %.1f (true %.1f), rest %.3f (true %.3f), gain %.3f (true %.3f)\n",
           NAME[j], r->top, top, worst, r->clip, clip, r->rail ? "converter" : "", r->noise_db, nb, r->rest, 0.5 + q->rest / 2, r->gain, q->gain < 0 ? -g1 : g1);
#define OK(s, c) do { snprintf(w, sizeof w, "%s: %s", NAME[j], s); ok(w, c); } while (0)
    OK("treble within 0.1 dB", worst < 0.1);
    OK("3 dB point within 2 %", top > 0 ? fabs(r->top / top - 1) < 0.02 : !(r->top > 0));
    OK("clipping found where it is", clip > 0 ? fabs(r->clip / clip - 1) < 0.04 : !(r->clip > 0));
    OK("clipping blamed on the right part", !(clip > 0) || r->rail == !(q->clip > 0));
    OK("noise within 0.6 dB", fabs(r->noise_db - nb) < 0.6);
    OK("rest, gain and which way up", fabs(r->rest - 0.5 - q->rest / 2) < 0.002 && fabs(r->gain / (q->gain < 0 ? -g1 : g1) - 1) < 0.01);
}

/* ------------------------------------------- what the user does --- */
static int waits, presses, which; static char A[32], B[32];
static void press(int left) { *cell(GPIOD + 0x10) = 0xFFFF & ~(left ? 1u << 10 : 1u << 9); waits = 60; presses++; }
static void done(void) { printf("%d failures\n", fails + bad_out); exit(fails + bad_out > 0); }
static void told(const char *a, const char *b)
{
    printf("[%6.1f s] %s / %s\n", made / (double)RATE, a, b); strcpy(A, a); strcpy(B, b);
    if (which == 0) picture();
    waits = 300;
    out2_peak = 0;
}
static int is(const char *a, const char *b) { return !strcmp(A, a) && (!b || !strcmp(B, b)); }
static void clear(void) { memset(out_re, 0, sizeof out_re); memset(out_im, 0, sizeof out_im); memset(out_peak, 0, sizeof out_peak); tune_n = 0; }
static int is_page(void) { return is("TOP", 0) || is("10K", 0) || is("NOISE", 0) || is("CLIP", 0) || is("REST", 0) || is("GAIN", 0); }
static void script(void)                    /* called after every block */
{
    static int s; static const char *order[] = {"TOP", "10K", "NOISE", "CLIP", "REST", "GAIN"}; static int at, stage; static float g0;
    if (made > 150L * RATE) { ok("finished in time", 0); done(); }
    if (waits) { if (--waits == 240 || waits == 0) *cell(GPIOD + 0x10) = 0xFFFF; return; }
    if (which == 3) {                       /* the cable: none for a while, then pulled out half way */
        if (s == 0 && is("OUT 1", "MODEL")) { waits = 4000; s = 1; return; }
        if (s == 1) { ok("no cable: it waits, quiet on OUT 1", is("OUT 1", "MODEL") && out_peak[0] < 0.03); cable = MODEL; s = 2; return; }
        if (s == 2 && is("MODEL", "TEST")) { unplug_in = 7000; s = 3; return; }
        if (s == 3 && is("CABLE", "OUT")) { ok("cable out during the test: noticed", 1); s = 4; return; }
        if (s == 4 && is("OUT 1", "MODEL")) { cable = LEVEL; waits = 3000; s = 5; return; }
        if (s == 5) { ok("in the other jack: still waiting", is("OUT 1", "MODEL")); press(0); s = 6; return; }
        if (s == 6 && is("LEVEL", "TEST")) { ok("right button: on to LEVEL", 1); done(); }
        if (is("TOP", 0)) { ok("no result from a loose cable", 0); done(); }
        return;
    }
    if (which == 4) return;                 /* (ends by itself: ERR8) */
    if (is("OUT 1", 0) && stage < 2) { cable = is("OUT 1", "MODEL") ? MODEL : LEVEL; at = 0; return; }
    if (is_page() && !at && stage && !is("TOP", 0)) return;      /* the last page, its button just pressed */
    if (is_page()) {
        int j = stage;
        if (!at) judge(j, &result[j]);
        if (strcmp(A, order[at])) { ok("pages in order", 0); done(); }
        if (at == 2 && s == 0 && j == 0) { press(1); at = 1; s = 1; return; }       /* once back with the left button */
        if (++at == PAGES) { stage++; at = 0; if (stage == 2) { cable = which == 1 ? MODEL : -1; g0 = result[MODEL].gain; } }
        press(0); return;
    }
    if (is("CABLE", "OUT") && stage == 2) { ok("cable still in MODEL: no sound passed", !passing); cable = -1; stage = 3; return; }
    if (is("HEAR", "MODEL") && stage < 4) { if (which == 1) ok("cable in MODEL was noticed", stage == 3); J[MODEL] = (jack_t){1, 0, 0.1, 0, 1e-4}; music = 1; waits = 1500; stage = 4; return; }
    if (stage == 4) { clear(); waits = 2070; stage = 5; return; }
    if (stage == 5) {
        double want = 0.3 * 0.9 / fmax(0.225, fabs(g0)); int good = 1;
        for (int k = 0; k < 2; k++) { double a = 2 / tune_n * hypot(out_re[k], out_im[k]); printf("  OUT %d: 440 Hz at %.4f (should be %.4f), peak %.4f\n", k + 1, a, want, out_peak[k]); good &= fabs(a / want - 1) < 0.02 && out_peak[k] < want * 1.03; }
        ok("MODEL on both outputs, right loudness, no offset", good); music = 2; stage = 6; return; }
    if (stage == 6 && is("TOO", "LOUD")) { ok("too loud is said", 1); music = 1; stage = 7; return; }
    if (stage == 7 && is("HEAR", "MODEL")) { press(1); music = 0; stage = 8; return; }
    if (stage == 8 && is("OUT 1", "MODEL")) { ok("left button: from the start", 1); done(); }
}
int main(int argc, char **argv)
{
    which = argc > 1 ? atoi(argv[1]) : 0;
    setvbuf(stdout, 0, _IOLBF, 0);
    J = CASE[which > 2 ? 0 : which].j;
    slow = which == 4;
    for (int p = 0; p < 8; p++) {            /* 88.2 to 705.6 kHz */
        double s = 0;
        for (int k = 0; k < 24; k++) { double x = 11 + p / 8.0 - k, w = fabs(x) < 12 ? 0.42 + 0.5 * cos(PI * x / 12) + 0.08 * cos(2 * PI * x / 12) : 0; s += up[p][k] = (fabs(x) < 1e-9 ? 1 : sin(PI * x) / (PI * x)) * w; }
        for (int k = 0; k < 24; k++) up[p][k] /= s;
    }
    *cell(RCC) = (1u << 24) | (1u << 25) | (1u << 16) | (1u << 17); *cell(RCC + 0x10) = 3 | 3 << 3; *cell(RCC + 0x2C) = 0x01FF0010; *cell(GPIOD + 0x10) = 0xFFFF;
    *cell(0x5C001000u) = 0x20030450u;
    if (which == 5) {                        /* the numbers written to the chip */
        clocks(); int good = ears(); audio();
        uint32_t ck = *cell(RCC + 0x28), d1 = *cell(RCC + 0x30), d2 = *cell(RCC + 0x38), i2 = *cell(SPI3 + 0x50);
        double cpu = 8.0 / ((ck >> 4) & 63) * ((d1 & 511) + 1) / (((d1 >> 9) & 127) + 1), p2 = 8e6 / ((ck >> 12) & 63) * ((d2 & 511) + 1 + (*cell(RCC + 0x3C) >> 3) / 8192.0) / (((d2 >> 9) & 127) + 1);
        double fs = p2 / 256 / (2 * ((i2 >> 16) & 255) + ((i2 >> 24) & 1)), trig = p2 / (*cell(LPTIM1 + 0x18) + 1), adc = p2 / 4;
        printf("  CPU %.0f MHz, DAC %.2f Hz, readings %.2f Hz, ADC clock %.3f MHz, %.1f clocks a reading of %.1f\n", cpu, fs, trig, adc / 1e6, 16.5 + 8.5, adc / trig);
        ok("400 MHz, 88.2 kHz, readings exactly 8 a frame", good && cpu == 400 && fabs(fs - 88200) < 1 && fabs(trig / fs - 8) < 1e-9);
        ok("ADCs and timer from PLL2", ((*cell(RCC + 0x58) >> 16) & 3) == 0 && ((*cell(RCC + 0x54) >> 28) & 7) == 1);
        ok("ADC clock right on newer chips", ((*cell(0x40022308u) >> 18) & 15) == 1);
        ok("MODEL: input 18 on ADC1; LEVEL: input 9 on ADC2; 16.5 clocks", *cell(ADC1 + 0x30) == 18u << 6 && *cell(ADC2 + 0x30) == 9u << 6 && ((*cell(ADC1 + 0x18) >> 24) & 7) == 3 && ((*cell(ADC2 + 0x14) >> 27) & 7) == 3);
        *cell(0x5C001000u) = 0x10030450u; ears(); ok(".. and on the oldest", ((*cell(0x40022308u) >> 18) & 15) == 2);
        done();
    }
    if (which < 3) printf("%s\n", CASE[which].what);
    if (which == 4) { puts("the ADCs at half speed"); if (!freopen("build/slow.txt", "w", stdout)) return 1; }
    fw_main(0);
    return 1;
}
