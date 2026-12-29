/* BRAINIAC FX, first step: how good are the MODEL and LEVEL jacks as audio inputs?
 * A cable from OUT 1 to MODEL, then to LEVEL: each is measured by itself as soon as the cable is found. RIGHT button:
 * the next result. LEFT: the one before. At the end, MODEL is heard on both outputs. docs/jack-test.md
 * SPDX-License-Identifier: MIT */
#include "board.h"
#include "measure.h"

/* -------------------------------------------------------------- sound --- */
#define ADC1 0x40022000u
#define ADC2 0x40022100u
#define LPTIM1 0x40002400u
#define ADC_STREAM(j) (DMA2 + 0x40u + 0x18u * (uint32_t)(j))               /* DMA2 streams 2 and 3 */
#define RING (2 * BLOCK * OVER)
enum { MODEL, LEVEL, JACKS };                 /* (link.ld puts dma_* where the DMA can reach) */
static uint32_t dma_out[4 * BLOCK] __attribute__((aligned(32)));          /* two halves of BLOCK stereo frames */
static uint16_t dma_in[JACKS][RING] __attribute__((aligned(32)));
#ifdef SIM_HOST
#define ADDR(p) 0x24001000u
static void lines(uint32_t how, const void *p, uint32_t n) { (void)how; (void)p; (void)n; }
#else
#define ADDR(p) ((uint32_t)(p))
static void lines(uint32_t how, const void *p, uint32_t n)                 /* the data cache, line by line */
{
    __asm__ volatile("dsb");
    for (uint32_t a = (uint32_t)p; a < (uint32_t)p + n; a += 32) WR(how, a);
    __asm__ volatile("dsb");
}
#endif
#define CLEAN 0xE000EF68u
#define FORGET 0xE000EF5Cu
#define FORGET_CLEAN 0xE000EF70u

static intake_t took[JACKS];
static uint32_t from[JACKS], begun;
static volatile uint32_t blocks, slips;
static volatile int passing;                /* MODEL to both outputs */
static float pass_gain = 1, pass_amp, pass_dc;
static volatile uint32_t loud;              /* blocks for which "too loud" is still shown */

static void half(uint32_t *to)
{
    float in[JACKS][BLOCK], out[BLOCK], thru[BLOCK];
    for (int j = 0; j < JACKS; j++) {
        uint32_t at = RING - (RD(ADC_STREAM(j) + 4) & 0xFFFFu), lag;
        if (!begun) from[j] = (at - RING / 2 - 32u) & (RING - 1u) & ~15u;   /* the newest whole block, and a little margin */
        lag = (at - from[j]) & (RING - 1u);
        if (lag < RING / 2 || lag > RING - 64u) slips++;                   /* the ADCs do not keep step with the DAC */
        lines(FORGET, dma_in[j] + from[j], from[j] > RING / 2 ? 2 * (RING - from[j]) : RING);
        if (from[j] > RING / 2) {                                          /* round the end of the ring */
            uint16_t raw[RING / 2];
            uint32_t n = RING - from[j];
            lines(FORGET, dma_in[j], RING - 2 * n);
            memcpy(raw, dma_in[j] + from[j], 2 * n);
            memcpy(raw + n, dma_in[j], RING - 2 * n);
            intake(&took[j], raw, in[j]);
        } else
            intake(&took[j], dma_in[j] + from[j], in[j]);
        from[j] = (from[j] + RING / 2) & (RING - 1u);
    }
    begun = 1;
    job_block(in[job.jack], took[job.jack].lo, took[job.jack].hi, out);
    for (int i = 0; i < BLOCK; i++) {
        float x = in[MODEL][i];
        pass_dc += (x - pass_dc) * 0.0004f;                                /* 5 Hz */
        pass_amp += ((passing ? 1.0f : 0.0f) - pass_amp) * 0.0005f;
        thru[i] = (x - pass_dc) * pass_gain;
        if (passing && (thru[i] > 1 || thru[i] < -1)) loud = RATE / BLOCK;
        thru[i] *= pass_amp;
    }
    if (passing && (took[MODEL].lo < 64 || took[MODEL].hi > 65471)) loud = RATE / BLOCK;
    if (loud) loud--;
    for (int i = 0; i < BLOCK; i++) {
        float two[2] = {out[i] + thru[i], thru[i]};                        /* the tones on OUT 1 only */
        for (int k = 0; k < 2; k++) {
            float v = two[k] * 32767.0f;
            int32_t n = (int32_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v < 0 ? v - 0.5f : v + 0.5f);
            to[2 * i + k] = ((uint32_t)n & 0xFFFFu) | (uint32_t)n << 16;
        }
    }
    lines(CLEAN, to, 2 * BLOCK * 4);
}
void audio_irq(void)
{
    uint32_t f = RD(DMA2);
    WR(DMA2 + 0x08, f & 0xFC0u);
    WR(0x58004800u, 0xAAAA);                                  /* the watchdog, if the loader left one on */
    half((f >> 11) & 1 ? dma_out + 2 * BLOCK : dma_out);      /* the half just played */
    blocks++;
}

static int adc_on(uint32_t a, uint32_t ch, uint32_t boost)
{
    WR(a + 0x08, 0);                        /* out of deep sleep */
    WR(a + 0x08, 1u << 28);                 /* its regulator */
    pause_(40000);
    WR(a + 0x08, (1u << 28) | (boost << 8) | (1u << 16));
    WR(a + 0x08, RD(a + 0x08) | (1u << 31));
    if (!until(a + 0x08, 1u << 31, 0)) return 0;
    WR(a, 1u);
    WR(a + 0x08, RD(a + 0x08) | 1u);
    if (!until(a, 1u, 1u)) return 0;
    WR(a + 0x1C, 1u << ch);                 /* the pin it may look at */
    WR(a + 0x0C, 3u | (18u << 5) | (1u << 10) | (1u << 12));    /* 16 bits to the DMA, for ever; one at each LPTIM1 pulse; newest wins */
    WR(a + 0x10, 0);
    WR(a + 0x14, 0x1B6DB6DBu);              /* 16.5 clocks to settle: 25 in all of the 32 there are */
    WR(a + 0x18, 0x1B6DB6DBu);
    WR(a + 0x30, ch << 6);
    return 1;
}
static void analog(uint32_t port, uint32_t n) { pin(port, n, 3); WR(port + 0x0C, RD(port + 0x0C) & ~(3u << (2 * n))); }
static int ears(void)
{
    uint32_t old = RD(0x5C001000u) >> 16 == 0x1003u;          /* chip revision Y: later ones halve the ADC clock by themselves */
    analog(GPIOA, 4); analog(GPIOB, 0);
    WR(RCC + 0x80, RD(RCC + 0x80) | (1u << 5)); WR(RCC + 0x80, RD(RCC + 0x80) & ~(1u << 5));     /* ADCs fresh */
    WR(0x40022308u, (old ? 2u : 1u) << 18);                   /* 90.317 MHz / 4 = 22.58 MHz */
    if (!adc_on(ADC1, 18, old ? 1 : 2) || !adc_on(ADC2, 9, old ? 1 : 2)) return 0;
    lines(FORGET_CLEAN, dma_in, sizeof dma_in);
    for (int j = 0; j < JACKS; j++) {
        uint32_t s = ADC_STREAM(j);
        WR(0x40020828u + 4u * (uint32_t)j, 9u + (uint32_t)j); /* requests: ADC1, ADC2 */
        WR(s + 4, RING);
        WR(s + 8, (j ? ADC2 : ADC1) + 0x40);
        WR(s + 12, ADDR(dma_in[j]));
        WR(s + 20, 0);
        WR(s, (1u << 8) | (1u << 10) | (1u << 11) | (1u << 13) | (3u << 16));
        WR(s, RD(s) | 1u);
    }
    WR(ADC1 + 0x08, RD(ADC1 + 0x08) | 4u);                    /* both wait for the timer */
    WR(ADC2 + 0x08, RD(ADC2 + 0x08) | 4u);
    WR(RCC + 0x90, RD(RCC + 0x90) | (1u << 9)); WR(RCC + 0x90, RD(RCC + 0x90) & ~(1u << 9));
    WR(LPTIM1 + 0x0C, 0);
    WR(LPTIM1 + 0x10, 1u);
    WR(LPTIM1 + 0x18, 127);                                   /* 90.317 MHz / 128 = 705.6 kHz = 8 x 88.2 kHz */
    if (!until(LPTIM1, 1u << 4, 1u << 4)) return 0;
    WR(LPTIM1 + 0x14, 63);
    if (!until(LPTIM1, 1u << 3, 1u << 3)) return 0;
    WR(LPTIM1 + 0x10, 1u | 4u);
    return 1;
}
static void audio(void)
{
    WR(RCC + 0x90, RD(RCC + 0x90) | (1u << 15)); WR(RCC + 0x90, RD(RCC + 0x90) & ~(1u << 15));
    af6(GPIOC, 7); af6(GPIOC, 10); af6(GPIOC, 12); af6(GPIOA, 15);
    lines(CLEAN, dma_out, sizeof dma_out);
    WR(0x40020824u, 62);
    WR(DMA2 + 0x2C, 4 * BLOCK);
    WR(DMA2 + 0x30, SPI3 + 0x20);
    WR(DMA2 + 0x34, ADDR(dma_out));
    WR(DMA2 + 0x3C, 0);
    WR(DMA2 + 0x28, (3u << 3) | (1u << 6) | (1u << 8) | (1u << 10) | (2u << 11) | (2u << 13) | (2u << 16));
    WR(SPI3 + 0x50, 1u | (2u << 1) | (1u << 4) | (2u << 8) | (1u << 10) | (1u << 14) | (2u << 16) | (1u << 25));
    WR(SPI3 + 0x08, RD(SPI3 + 0x08) & ~(15u << 5));
    WR(SPI3 + 0x0C, RD(SPI3 + 0x0C) | (1u << 31));
    WR(0xE000E104u, 1u << 25);                                /* interrupt 57 */
#ifndef SIM_HOST
    __asm__ volatile("cpsie i");
#endif
    WR(DMA2 + 0x28, RD(DMA2 + 0x28) | 1u);
    WR(SPI3 + 0x08, RD(SPI3 + 0x08) | (1u << 15));
    WR(SPI3, RD(SPI3) | 1u);
    WR(SPI3, RD(SPI3) | (1u << 9));
}

/* ------------------------------------------------- screen and buttons --- */
#ifdef SIM_HOST
static void idle(void);                     /* one block of sound */
static void told(const char *a, const char *b);
#else
static void idle(void) { WR(0x58004800u, 0xAAAA); }
static void told(const char *a, const char *b) { (void)a; (void)b; }
#endif
static void row(const char *s, int y0)      /* letters 28 rows high; up to 5 of them at full width */
{
    int n = 0, x, y, k, c, w;
    while (s[n]) n++;
    w = n <= 5 ? 4 : n <= 7 ? 3 : 2;
    x = (128 - (n * 6 * w - w)) / 2;
    for (; *s; s++, x += 6 * w) {
        for (k = 0; LET[k] && LET[k] != *s; k++) {}
        if (!LET[k]) continue;
        for (c = 0; c < 5 * w; c++)
            for (y = 0; y < 28; y++)
                if (((F[k][c / w] >> (y / 4)) & 1) && x + c >= 0 && x + c < 128)
                    fb[((y0 + y) >> 3) * 128 + x + c] |= (uint8_t)(1u << ((y0 + y) & 7));
    }
}
static void say(const char *a, const char *b)
{
    memset(fb, 0, sizeof fb);
    row(a, 1); row(b, 35);
    flush();
    told(a, b);
}
static void stop(const char *s) { say(s, ""); for (;;) idle(); }
static void job_wait(void) { while (job.go != 2) idle(); }
static void pass_time(uint32_t n) { for (uint32_t t = blocks; blocks - t < n;) idle(); }     /* a block: 0.73 ms */
static int button(void)                     /* 1: right, -1: left, once per press */
{
    static uint32_t was = 3u;
    uint32_t now = (RD(GPIOD + 0x10) >> 9) & 3u, down = was & ~now;
    was = now;
    return down & 1u ? 1 : down & 2u ? -1 : 0;
}

static char *put(char *p, int n) { if (n > 9) p = put(p, n / 10); *p++ = (char)('0' + n % 10); *p = 0; return p; }
static int whole(float x) { return (int)(x < 0 ? x - 0.5f : x + 0.5f); }
static void number(char *p, float x, const char *unit)
{
    int n = whole(x);
    if (n < 0) { *p++ = '-'; n = -n; }
    p = put(p, n);
    while ((*p++ = *unit++)) {}
}
static void tenths(char *p, float x)
{
    int n = whole(x * 10);
    if (n < 0) { *p++ = '-'; n = -n; }
    p = put(p, n / 10); *p++ = '.'; put(p, n % 10);
}
static void hundredths(char *p, float x)
{
    int n = whole(x * 100);
    if (n < 0) { *p++ = '-'; n = -n; }
    p = put(p, n / 100); *p++ = '.'; *p++ = (char)('0' + n / 10 % 10); put(p, n % 10);
}

/* --------------------------------------------------------------- steps --- */
static const char *const NAME[JACKS] = {"MODEL", "LEVEL"};
static result_t result[JACKS];
static uint8_t have[JACKS];

static int looped(int jack, int times)      /* is our own quiet tone coming back, steady, that many times in a row? */
{
    float re = 0, im = 0;
    for (int k = 0; k < times; k++) {
        heard_t h = listen(jack, 1000, 0.02f, 1, k ? 0 : TENTH, TENTH);
        float r = h.level * cosf(h.phase), i = h.level * sinf(h.phase);
        if (h.level < 0.0008f) return 0;
        if (k && (r - re) * (r - re) + (i - im) * (i - im) > 0.01f * h.level * h.level) return 0;
        re = r; im = i;
    }
    return 1;
}
static void test(int jack)
{
    for (;;) {
        say("OUT 1", NAME[jack]);
        while (!looped(jack, 6)) if (button() > 0) { hush(); return; }    /* (right button: without this one) */
        say(NAME[jack], "TEST");
        have[jack] = (uint8_t)measure(jack, &result[jack]);
        hush();
        if (slips) stop("ERR8");
        if (have[jack]) return;
        say("CABLE", "OUT");
        pass_time(2000);
    }
}
enum { PAGES = 6 };
static void page(const result_t *r, int k)
{
    char t[16];
    static const char *const WHAT[PAGES] = {"TOP", "10K", "NOISE", "CLIP", "REST", "GAIN"};
    if (k == 0) { if (r->top > 0) number(t, r->top / 1000, "K"); else strcpy(t, "20K+"); }
    else if (k == 1) tenths(t, r->db[AT_10K]);
    else if (k == 2) number(t, r->noise_db, "");
    else if (k == 3) { if (r->clip > 0) number(t, 100 * r->clip, "%"); else strcpy(t, "NONE"); }
    else if (k == 4) number(t, 100 * r->rest, "%");
    else hundredths(t, r->gain);
    say(WHAT[k], t);
}
static void pages(int jack)
{
    int k = 0;
    if (!have[jack]) return;
    page(&result[jack], 0);
    for (;;) {
        int b = button();
        if (b > 0 && ++k == PAGES) return;
        if (b < 0) k = k ? k - 1 : 0;
        if (b) page(&result[jack], k);
        pass_time(14);
    }
}
static void hear(void)                      /* until the left button */
{
    int shown = -1;
    float g = have[MODEL] ? result[MODEL].gain : 1;
    pass_gain = 0.9f / (g > 0 ? g < 0.225f ? 0.225f : g : g > -0.225f ? -0.225f : g);        /* as loud as it went in, the right way up */
    while (looped(MODEL, 3)) {              /* OUT 1 into MODEL now would howl */
        if (shown != 9) say("CABLE", "OUT");
        shown = 9;
    }
    hush();
    passing = 1;
    for (;;) {
        int now = loud > 0;
        if (now != shown) { if (now) say("TOO", "LOUD"); else say("HEAR", "MODEL"); }
        shown = now;
        if (button() < 0) break;
        pass_time(14);
    }
    passing = 0;
    pass_time(200);
}

static void rest(uint32_t ms) { for (uint32_t i = 0; i < ms; i++) { pause_(100000); WR(0x58004800u, 0xAAAA); } }
void main_loop(int once)
{
    static const char *const ERR[] = {"", "ERR1", "ERR2", "ERR3", "ERR4", "ERR5"};
    int bad = clocks();
    (void)once;
    WR(RCC + 0xE0, RD(RCC + 0xE0) | 0x1Fu);
    (void)RD(RCC + 0xE0);
    HI(GPIOB, 12); LO(GPIOB, 13); HI(GPIOD, 8); HI(GPIOE, 4); HI(GPIOE, 11); LO(GPIOE, 12);
    pin(GPIOB, 12, 1); pin(GPIOB, 13, 1); pin(GPIOB, 14, 1); pin(GPIOB, 15, 1); pin(GPIOD, 8, 1);
    pin(GPIOE, 4, 1); pin(GPIOE, 6, 1); pin(GPIOE, 11, 1); pin(GPIOE, 12, 1);
    pin(GPIOD, 9, 0); pin(GPIOD, 10, 0);
    rest(2); LO(GPIOD, 8); rest(10); HI(GPIOD, 8); rest(10);
    for (uint32_t i = 0; i < sizeof INIT; i++) send(0, INIT[i]);
    if (bad) stop(ERR[bad]);
    say("JACK", "TEST");
    lights(0xF00000u);
    measure_init();
    WR(RCC + 0x80, RD(RCC + 0x80) | (1u << 1)); WR(RCC + 0x80, RD(RCC + 0x80) & ~(1u << 1));     /* DMA2 fresh */
    if (!ears()) stop("ERR6");
    audio();
    pass_time(1400);
    if (slips) stop("ERR8");                                  /* ADCs and DAC out of step: no result could be trusted */
    for (;;) {
        have[MODEL] = have[LEVEL] = 0;
        for (int j = 0; j < JACKS; j++) { test(j); pages(j); }
        hear();
    }
}
