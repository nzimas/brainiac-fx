// BRAINIAC FX: MODEL in, up to four effects and a reverb, OUT 1 and OUT 2.
// LEFT steps through the tabs: CANVAS, BALANCE, REVERB. In CANVAS: LEFT held and RIGHT clicked adds an effect, RIGHT draws new
// parameters, RIGHT held draws new connections. docs/manual.html
// The audio input and output are the jack test's, measured on the module; knobs and jacks are read as BRAINIAC does.
// SPDX-License-Identifier: MIT
#include <cstdint>
#include <cstring>
#ifdef SIM_HOST
static uint32_t ticks();
#define PLACED(s)
#else
static inline uint32_t ticks() { return *reinterpret_cast<volatile uint32_t *>(0xE0001004u); }
#define PLACED(s) __attribute__((section(s)))
#endif
#include "chain.h"
#include "../jack_test/board.h"

/* -------------------------------------------------------------- sound --- */
constexpr int Block = 2 * N, Over = 8, Ring = 2 * Block * Over, Taps = 128;           // 64 frames at 88.2 kHz, read 8 times each
#define ADC1 0x40022000u
#define ADC2 0x40022100u
#define ADC3 0x58026000u
#define LPTIM1 0x40002400u
#define EARS (DMA2 + 0x40u)                                          /* DMA2 stream 2 */
static uint32_t dma_out[4 * Block] PLACED(".bss.dma_out") __attribute__((aligned(32)));
static uint16_t dma_in[Ring] PLACED(".bss.dma_in") __attribute__((aligned(32)));
#define ERASE 0xE000EF5Cu
#define CLEAN 0xE000EF68u
#define ERASE_CLEAN 0xE000EF70u
constexpr int Room = 74240;                                          // samples a slot, 1.68 s: as link.ld has it
#ifdef SIM_HOST
#define ADDR(p) 0x24001000u
static void lines(uint32_t, const void *, uint32_t) {}
static int16_t soundA[Room], soundB[Room], soundC[Room], soundD[Room]; static float soundR[Reverb::Room];
#else
#define ADDR(p) (reinterpret_cast<uint32_t>(p))
static void lines(uint32_t how, const void *p, uint32_t n)           /* the data cache, line by line */
{
    __asm__ volatile("dsb");
    for (uint32_t a = ADDR(p); a < ADDR(p) + n; a += 32) WR(how, a);
    __asm__ volatile("dsb");
}
extern "C" { extern int16_t soundA[], soundB[], soundC[], soundD[], soundA_end[]; extern float soundR[], soundR_end[]; void __cxa_pure_virtual() { for (;;) {} } }
#endif
static int16_t *const sounds[Slots] = {soundA, soundB, soundC, soundD};
alignas(8) static unsigned char chainRoom[sizeof(Chain)];            /* (made at power-on: nothing runs before main) */
static Chain &fx() { return *reinterpret_cast<Chain *>(chainRoom); }

static float fir[Taps / 2], hist[Taps + Block * Over], halfBand[12], downPast[46 + Block], upPast[2][23 + N];
static void filters()
{
    float sum = 0;
    for (int k = 0; k < Taps / 2; k++) {                             /* flat to 20 kHz, closed from 68 kHz */
        const float x = float(k) + .5f, c = 2 * 38000.f / (88200.f * Over), a = Pi * x / (Taps / 2);
        fir[k] = std::sin(Pi * c * x) / (Pi * x) * (.42f + .5f * std::cos(a) + .08f * std::cos(2 * a)); sum += 2 * fir[k];
    }
    for (float &f : fir) f /= sum;
    sum = 0;
    for (int k = 0; k < 12; k++) { const float x = float(2 * k + 1), a = Pi * x / 24; halfBand[k] = (k & 1 ? -1.f : 1.f) / (Pi * x) * (.42f + .5f * std::cos(a) + .08f * std::cos(2 * a)); sum += 2 * halfBand[k]; }
    for (float &f : halfBand) f *= .5f / sum;                        /* 88.2 to 44.1 kHz and back */
}
static uint32_t inLow, inHigh;
static void intake(const uint16_t *raw, float *out)                  /* Block x Over readings to N samples */
{
    uint32_t lo = 65535, hi = 0;
    std::memmove(hist, hist + Block * Over, sizeof(float) * Taps); std::memmove(downPast, downPast + Block, sizeof(float) * 46);
    for (int i = 0; i < Block * Over; i++) { const uint32_t r = raw[i]; if (r < lo) lo = r; if (r > hi) hi = r; hist[Taps + i] = (float(r) - 32768.f) * (1 / 32768.f); }
    inLow = lo; inHigh = hi;
    for (int i = 0; i < Block; i++) { const float *c = hist + (i + 1) * Over + Taps / 2; float s = 0; for (int k = 0; k < Taps / 2; k++) s += fir[k] * (c[k] + c[-1 - k]); downPast[46 + i] = s; }
    for (int i = 0; i < N; i++) { const float *c = downPast + 2 * i + 23; float s = .5f * c[0]; for (int k = 0; k < 12; k++) s += halfBand[k] * (c[2 * k + 1] + c[-2 * k - 1]); out[i] = s; }
}
static void outlet(int side, const float *x, uint32_t *to)
{
    float *p = upPast[side]; std::memmove(p, p + N, sizeof(float) * 23); std::memcpy(p + 23, x, sizeof(float) * N);
    for (int i = 0; i < N; i++) {
        const float *c = p + i + 11; float s = 0; for (int k = 0; k < 12; k++) s += halfBand[k] * (c[1 + k] + c[-k]);
        const float two[2] = {c[0], 2 * s};
        for (int j = 0; j < 2; j++) { const int32_t n = int32_t(hold(two[j], -1, 1) * 32767.f + (two[j] < 0 ? -.5f : .5f)); to[2 * (2 * i + j) + side] = (uint32_t(n) & 0xFFFFu) | uint32_t(n) << 16; }
    }
}

/* ---------------------------------------------- panel: knobs, jacks --- */
enum { K_FREQ, K_TIMBRE, K_MORPH, K_TIMBRE_AMT, K_MORPH_AMT, C_HARM, C_TIMBRE, C_MORPH, C_LEVEL, RR_N, C_VOCT = RR_N, K_HARM, IN_N };
static const uint8_t RR_CH[RR_N] = {14, 10, 16, 11, 17, 3, 8, 7, 9};
enum { J_TRIG, J_LEVEL, J_TIMBRE, J_FM, J_MORPH, J_N };
static float in[IN_N];                                               /* 0 .. 1 */
static uint8_t jack[J_N], rr, mux, mux_turn, gate_;
enum { Q_MODEL, Q_VOCT, Q_FM, Q_HARM, Q_TIMBRE, Q_MORPH, Q_TRIG, Q_LEVEL, Q_N };
static float cal[Q_N][2] = {{.025f, -1.03f}, {25.71f, -60.f}, {0, -60.f}, {0, -1.f}, {0, -1.6f}, {0, -1.6f}, {.4f, -.6f}, {.49f, -.6f}};
static bool calibrated; static float voltsZero;

static void adc_go(uint32_t a, uint32_t ch) { WR(a + 0x30, ch << 6); WR(a + 0x08, RD(a + 0x08) | 4u); }
static float adc_take(uint32_t a) { for (uint32_t n = 0; n < 4000 && !(RD(a) & 4u); n++) {} return float(RD(a + 0x40) & 0xFFFFu) * (1.f / 65535.f); }
static int adc_on(uint32_t a, uint32_t channels, uint32_t boost, uint32_t how, uint32_t settle)
{
    WR(a + 0x08, 0);                                                 /* out of deep sleep */
    WR(a + 0x08, 1u << 28);                                          /* its regulator */
    pause_(40000);
    WR(a + 0x08, (1u << 28) | (boost << 8) | (1u << 16));
    WR(a + 0x08, RD(a + 0x08) | (1u << 31));
    if (!until(a + 0x08, 1u << 31, 0)) return 0;
    WR(a, 1u);
    WR(a + 0x08, RD(a + 0x08) | 1u);
    if (!until(a, 1u, 1u)) return 0;
    WR(a + 0x1C, channels);                                          /* the pins it may look at */
    WR(a + 0x0C, how); WR(a + 0x10, 0);
    WR(a + 0x14, settle); WR(a + 0x18, settle);
    return 1;
}
static void analog(uint32_t port, uint32_t n) { pin(port, n, 3); WR(port + 0x0C, RD(port + 0x0C) & ~(3u << (2 * n))); }
static void mux_to(uint32_t k)                                       /* jacks sit on the selector's inputs 3 .. 7 */
{
    k += 3; HI(GPIOD, 3);
    for (uint32_t b = 0; b < 3; b++) { if ((k >> b) & 1) HI(GPIOD, b); else LO(GPIOD, b); }
    LO(GPIOD, 3);
}
static int panel_init()                                              /* ADC2 hears MODEL; ADC1 and ADC3 look after the rest */
{
    const uint32_t old = RD(0x5C001000u) >> 16 == 0x1003u, boost = old ? 1 : 2;          /* chip revision Y: later ones halve the ADC clock by themselves */
    uint32_t chans = 1u << 5 | 1u << 19;
    for (uint32_t i = 0; i < 8; i++) analog(GPIOA, i);
    analog(GPIOC, 0); analog(GPIOC, 1); analog(GPIOC, 4); analog(GPIOC, 5); analog(GPIOB, 0); analog(GPIOB, 1);
    for (uint32_t i = 0; i < 4; i++) pin(GPIOD, i, 1);
    WR(0x58000404u, RD(0x58000404u) | (3u << 26));                   /* PC2_C and PC3_C straight to ADC3 */
    for (int i = 0; i < RR_N; i++) chans |= 1u << RR_CH[i];
    WR(RCC + 0x80, RD(RCC + 0x80) | (1u << 5)); WR(RCC + 0x80, RD(RCC + 0x80) & ~(1u << 5));                 /* ADCs fresh */
    WR(RCC + 0x88, RD(RCC + 0x88) | (1u << 24)); WR(RCC + 0x88, RD(RCC + 0x88) & ~(1u << 24));
    WR(0x40022308u, (old ? 2u : 1u) << 18); WR(0x58026308u, (old ? 2u : 1u) << 18);                          /* 90.317 MHz / 4 = 22.58 MHz */
    mux_to(0);
    if (!adc_on(ADC1, chans, boost, 1u << 12, 0x24924924u) || !adc_on(ADC3, 3u, boost, 1u << 12, 0x24924924u)) return 0;     /* 32.5 clocks to settle */
    if (!adc_on(ADC2, 1u << 18, boost, 3u | (18u << 5) | (1u << 10) | (1u << 12), 0x1B6DB6DBu)) return 0;    /* one at each LPTIM1 pulse, to the DMA: 25 clocks of 32 */
    WR(ADC2 + 0x30, 18u << 6);
    for (int i = 0; i < RR_N; i++) { adc_go(ADC1, RR_CH[i]); in[i] = adc_take(ADC1); }
    adc_go(ADC1, 19); in[C_VOCT] = adc_take(ADC1);
    adc_go(ADC3, 0); in[K_HARM] = adc_take(ADC3);
    for (uint32_t i = 0; i < J_N; i++) { mux_to(i); pause_(20000); adc_go(ADC3, 1); jack[i] = adc_take(ADC3) > .875f; }
    mux_to(0); adc_go(ADC1, 5); adc_go(ADC3, 0);
    return 1;
}
static float cv(int q, float x) { return cal[q][0] + cal[q][1] * (2 * x - 1); }
static float amount(float x) { x = 2 * x - 1; return x > -.05f && x < .05f ? 0 : x * (x < 0 ? -x : x); }         /* the small knobs */

/* --------------------------- this module's calibration: read only --- */
#define I2C1 0x40005400u
static int ee_read(uint32_t at, uint8_t *d, uint32_t n)
{
    WR(I2C1 + 0x1C, 0x3F38u);
    WR(I2C1 + 0x04, 0xA0u | (2u << 16) | (1u << 13));                /* two address bytes, no data: nothing is written */
    for (int i = 0; i < 2; i++) { if (!until(I2C1 + 0x18, 2u, 2u)) return 0; WR(I2C1 + 0x28, i ? at & 255 : at >> 8); }
    if (!until(I2C1 + 0x18, 1u << 6, 1u << 6)) return 0;
    WR(I2C1 + 0x04, 0xA0u | (1u << 10) | (n << 16) | (1u << 13) | (1u << 25));
    for (uint32_t i = 0; i < n; i++) { if (!until(I2C1 + 0x18, 4u, 4u)) return 0; d[i] = uint8_t(RD(I2C1 + 0x24)); }
    return until(I2C1 + 0x18, 1u << 5, 1u << 5);
}
static void calibration()
{
    uint8_t mark = 0, raw[80]; float c[Q_N][2];
    WR(GPIOB + 0x20, (RD(GPIOB + 0x20) & 0x00FFFFFFu) | 0x44000000u);                                        /* PB6, PB7: I2C1 */
    WR(GPIOB + 0x04, RD(GPIOB + 0x04) | (3u << 6)); WR(GPIOB + 0x0C, RD(GPIOB + 0x0C) & ~(15u << 12)); WR(GPIOB, (RD(GPIOB) & ~(15u << 12)) | (10u << 12));
    WR(RCC + 0x90, RD(RCC + 0x90) | (1u << 21)); WR(RCC + 0x90, RD(RCC + 0x90) & ~(1u << 21));
    WR(I2C1, 0); WR(I2C1 + 0x10, 0x009034B6u); WR(I2C1, 1u);
    if (!ee_read(0x90, &mark, 1) || mark != 0xBB || !ee_read(0x40, raw, 80)) return;
    for (int i = 0; i < Q_N; i++) {
        std::memcpy(c[i], raw + 10 * i, 8);
        const float o = c[i][0] - cal[i][0], s = c[i][1] / cal[i][1], room = i == Q_VOCT || i == Q_FM ? 12.f : .3f;
        if (!(o > -room && o < room && s > .75f && s < 1.25f)) return;                                       /* not believable: keep the defaults */
    }
    std::memcpy(cal, c, sizeof cal); calibrated = true;
}

/* ------------------------------------------- what the knobs turn --- */
enum { Canvas, Balance, Rev, Tabs };                                 /* what the knobs turn: the chain; each effect's dry/wet; the reverb */
static volatile uint8_t tab;
static const uint8_t PLACE[Knobs] = {2, 1, 0, 3};                    /* FREQ, HARMONICS, TIMBRE, MORPH: how manyth from the left on the panel */
static float at_[Knobs];                                             /* where each knob was when it last counted */
static volatile int turned = -1; static volatile uint32_t turns;     /* for the screen: which one from the left was turned last */
static float knobNow(int k) { return hold((k == FREQ ? in[K_FREQ] : k == HARM ? in[K_HARM] : k == TIMB ? in[K_TIMBRE] : in[K_MORPH]) * 1.02f - .01f, 0, 1); }
static void knobs()
{
    for (int k = 0; k < Knobs; k++) {                                /* no jumps: a value moves only as its knob does, and meets it at either end */
        const float now = knobNow(k), was = at_[k], d = now - was; Chain &c = fx(); const int s = PLACE[k], where = tab;
        if (d < .006f && d > -.006f && !((now <= 0 || now >= 1) && d != 0)) continue;
        at_[k] = now;
        turned = s; turns = turns + 1;
        if (where == Balance) { if (s >= c.used) continue; }
        float &v = where == Balance ? c.slot[s].mix : where == Rev ? c.rv[s] : c.knob[k];
        if (now >= 1) v = 1; else if (now <= 0) v = 0;
        else if (d > 0) v += (1 - v) * d / (1 - was); else v += v * d / was;
        v = hold(v, 0, 1);
    }
}
static uint32_t sinceTrig = 1u << 30, trigs;
static void trigger()                                                /* a clock at TRIG: a beat each, or each second or fourth, as fits */
{
    float beat = float(sinceTrig); Chain &c = fx();
    if (sinceTrig > uint32_t(2.5f * Rate)) { trigs = 0; c.clock.epoch++; }                                   /* it starts: fall in with it */
    else if (sinceTrig > 1500) {
        while (beat < .34f * Rate) beat *= 2;
        while (beat > 1.0f * Rate) beat *= .5f;
        const float d = beat - c.clock.spb; if (std::fabs(d) > .02f * beat) c.clock.spb = beat; else c.clock.spb += .2f * d;
        if (++trigs % 64 == 0) c.clock.epoch++;
    }
    sinceTrig = 0;
}
static float knob_(float now, float x) { return now + (x - now) * .25f; }
static void panel_read()                                             /* what was measured since the last block */
{
    float x = adc_take(ADC1); const float t = cv(Q_TRIG, x);
    if (sinceTrig < 1u << 30) sinceTrig += N;
    if (t > .3f) { if (!gate_ && jack[J_TRIG]) trigger(); gate_ = 1; } else if (t < .1f) gate_ = 0;
    adc_go(ADC1, RR_CH[rr]);
    x = adc_take(ADC3);
    if (mux_turn) { jack[mux] = x > .875f; mux = uint8_t((mux + 1) % J_N); mux_to(mux); adc_go(ADC3, 0); }
    else { in[K_HARM] = knob_(in[K_HARM], x); adc_go(ADC3, 1); }
    mux_turn ^= 1;
}
static void panel_apply()
{
    float x = adc_take(ADC1); Chain &c = fx();
    in[rr] = knob_(in[rr], x); rr = uint8_t((rr + 1) % RR_N);
    adc_go(ADC1, 19); x = adc_take(ADC1);
    in[C_VOCT] = x - in[C_VOCT] > .004f || in[C_VOCT] - x > .004f ? x : in[C_VOCT] + (x - in[C_VOCT]) * .06f;
    adc_go(ADC1, 5);
    knobs();
    x = 2 * cv(Q_HARM, in[C_HARM]); c.cv[HARM] = x > -.03f && x < .03f ? 0 : x;                              /* (nothing says if it is plugged) */
    c.cv[TIMB] = jack[J_TIMBRE] ? 2 * amount(in[K_TIMBRE_AMT]) * cv(Q_TIMBRE, in[C_TIMBRE]) : 0;
    c.cv[MORP] = jack[J_MORPH] ? 2 * amount(in[K_MORPH_AMT]) * cv(Q_MORPH, in[C_MORPH]) : 0;
    x = cv(Q_VOCT, in[C_VOCT]) - voltsZero; c.clock.volts = x > -.2f && x < .2f ? 0 : hold(x, -48, 72);
    c.wet = jack[J_LEVEL] ? hold(cv(Q_LEVEL, in[C_LEVEL]), 0, 1) : 1;
}

/* ------------------------------------------------------ the interrupt --- */
constexpr uint32_t BlockClocks = 290249;                             /* 32 samples at 44.1 kHz, of 400 MHz */
constexpr float Quiet = 1 / 1.62f;                                   /* MODEL reads 1.62 x what an output like ours sends */
static uint32_t from, begun; static volatile uint32_t blocks, slips, busy; static uint32_t busyPeak; static float dcIn;
static uint8_t eased;
static void guard(uint32_t t)                                        /* buttons and screen live on what is left over */
{
    static uint32_t since; Chain &c = fx();
    busy = busy + (t >> 4) - (busy >> 4); if (t > busyPeak) busyPeak = t;
    if (c.held || c.want) { since = 0; return; }
    if (!c.used) eased = 0;
    if (++since < 40 || busy < BlockClocks / 100 * 86) return;
    since = 0;
    if (!eased) { eased = 1; for (int i = 0; i < c.used; i++) c.slot[i].fx->ease(); return; }
    int worst = -1; for (int i = 0; i < c.used; i++) if (!(c.skip >> i & 1) && (worst < 0 || c.slot[i].cost > c.slot[worst].cost)) worst = i;
    if (worst >= 0) c.skip = c.skip | 1 << worst;
}
static void half(uint32_t *to)
{
    float x[N], l[N], r[N]; uint32_t at = Ring - (RD(EARS + 4) & 0xFFFFu);
    if (!begun) { from = (at - Ring / 2 - 32u) & (Ring - 1u) & ~15u; begun = 1; }
    const uint32_t lag = (at - from) & (Ring - 1u); if (lag < Ring / 2 || lag > Ring - 64u) slips = slips + 1;
    static uint16_t raw[Ring / 2];
    const uint32_t n = std::min<uint32_t>(Ring / 2, Ring - from);
    lines(ERASE, dma_in + from, 2 * n); std::memcpy(raw, dma_in + from, 2 * n);
    if (n < Ring / 2) { lines(ERASE, dma_in, Ring - 2 * n); std::memcpy(raw + n, dma_in, Ring - 2 * n); }
    from = (from + Ring / 2) & (Ring - 1u);
    intake(raw, x);
    for (float &v : x) { dcIn += (v - dcIn) * .0008f; v = (v - dcIn) * Quiet; }
    fx().block(x, l, r);
    outlet(0, l, to); outlet(1, r, to);
    lines(CLEAN, to, 2 * Block * 4);
}
extern "C" void audio_irq()
{
    const uint32_t t = ticks(), f = RD(DMA2);
    WR(DMA2 + 0x08, f & 0xFC0u);
    WR(0x58004800u, 0xAAAA);                                         /* the watchdog, if the loader left one on */
    panel_read();
    half((f >> 11) & 1 ? dma_out + 2 * Block : dma_out);             /* the half just played */
    panel_apply();
    guard(ticks() - t);
    blocks = blocks + 1;
}
static int ears()
{
    lines(ERASE_CLEAN, dma_in, sizeof dma_in);
    WR(0x40020828u, 10u);                                            /* request: ADC2 */
    WR(EARS + 4, Ring); WR(EARS + 8, ADC2 + 0x40); WR(EARS + 12, ADDR(dma_in)); WR(EARS + 20, 0);
    WR(EARS, (1u << 8) | (1u << 10) | (1u << 11) | (1u << 13) | (3u << 16)); WR(EARS, RD(EARS) | 1u);
    WR(ADC2 + 0x08, RD(ADC2 + 0x08) | 4u);                           /* it waits for the timer */
    WR(RCC + 0x90, RD(RCC + 0x90) | (1u << 9)); WR(RCC + 0x90, RD(RCC + 0x90) & ~(1u << 9));
    WR(LPTIM1 + 0x0C, 0); WR(LPTIM1 + 0x10, 1u); WR(LPTIM1 + 0x18, 127);                                     /* 90.317 MHz / 128 = 705.6 kHz */
    if (!until(LPTIM1, 1u << 4, 1u << 4)) return 0;
    WR(LPTIM1 + 0x14, 63);
    if (!until(LPTIM1, 1u << 3, 1u << 3)) return 0;
    WR(LPTIM1 + 0x10, 1u | 4u);
    return 1;
}
static void audio()
{
    WR(RCC + 0x90, RD(RCC + 0x90) | (1u << 15)); WR(RCC + 0x90, RD(RCC + 0x90) & ~(1u << 15));
    af6(GPIOC, 7); af6(GPIOC, 10); af6(GPIOC, 12); af6(GPIOA, 15);
    lines(CLEAN, dma_out, sizeof dma_out);
    WR(0x40020824u, 62);
    WR(DMA2 + 0x2C, 4 * Block); WR(DMA2 + 0x30, SPI3 + 0x20); WR(DMA2 + 0x34, ADDR(dma_out)); WR(DMA2 + 0x3C, 0);
    WR(DMA2 + 0x28, (3u << 3) | (1u << 6) | (1u << 8) | (1u << 10) | (2u << 11) | (2u << 13) | (2u << 16));
    WR(SPI3 + 0x50, 1u | (2u << 1) | (1u << 4) | (2u << 8) | (1u << 10) | (1u << 14) | (2u << 16) | (1u << 25));
    WR(SPI3 + 0x08, RD(SPI3 + 0x08) & ~(15u << 5)); WR(SPI3 + 0x0C, RD(SPI3 + 0x0C) | (1u << 31));
    WR(0xE000E104u, 1u << 25);                                       /* interrupt 57 */
#ifndef SIM_HOST
    __asm__ volatile("cpsie i");
#endif
    WR(DMA2 + 0x28, RD(DMA2 + 0x28) | 1u); WR(SPI3 + 0x08, RD(SPI3 + 0x08) | (1u << 15)); WR(SPI3, RD(SPI3) | 1u); WR(SPI3, RD(SPI3) | (1u << 9));
}

/* ------------------------------------------------------------- screen --- */
#ifdef SIM_HOST
static void idle();                                                  /* one block of sound */
static void told(const char *a, const char *b);
#else
static void idle() { WR(0x58004800u, 0xAAAA); }
static void told(const char *, const char *) {}
#endif
static void row(const char *s, int y0)                               /* letters 28 rows high; up to 5 of them at full width */
{
    int n = 0, k; while (s[n]) n++;
    const int w = n <= 5 ? 4 : n <= 7 ? 3 : 2; int x = (128 - (n * 6 * w - w)) / 2;
    for (; *s; s++, x += 6 * w) {
        for (k = 0; LET[k] && LET[k] != *s; k++) {}
        if (!LET[k]) continue;
        for (int c = 0; c < 5 * w; c++) for (int y = 0; y < 28; y++)
            if (((F[k][c / w] >> (y / 4)) & 1) && x + c >= 0 && x + c < 128) fb[((y0 + y) >> 3) * 128 + x + c] |= uint8_t(1u << ((y0 + y) & 7));
    }
}
static char was[2][12];                                              /* what it says now */
static void refresh()                                                /* only the rows that changed: the screen is moved on while the sound runs */
{
    static uint8_t sent[1024]; static bool any;
    for (int p = 0; p < 8; p++) {
        if (any && !std::memcmp(sent + 128 * p, fb + 128 * p, 128)) continue;
        send(0, uint8_t(0xB0 + p)); send(0, 0x10); send(0, 0x02);
        for (int k = 0; k < 128; k++) send(1, sent[128 * p + k] = fb[128 * p + k]);
    }
    any = true;
}
static void say(const char *a, const char *b)                        /* only when it says something new */
{
    if (!std::strncmp(was[0], a, 11) && !std::strncmp(was[1], b, 11)) return;
    std::strncpy(was[0], a, 11); std::strncpy(was[1], b, 11);
    std::memset(fb, 0, sizeof fb);
    if (*b) { row(a, 1); row(b, 35); } else row(a, 18);
    refresh(); told(a, b);
}

/* The net: effects 1 to 4 top left, top right, bottom left, bottom right; IN at the left edge, OUT at the right. */
static const char *const SHORT[Kinds] = {"CUT", "SHUF", "STUT", "SCRB", "SPLC", "DIST", "BENT", "CRSH", "TEAR", "GRND", "FLIP", "MNST", "ECHO"};
static const uint8_t AT[Points][2] = {{6, 32}, {26, 12}, {101, 12}, {26, 51}, {101, 51}, {121, 32}};       /* middles; IN and OUT: the tips of their arrows */
constexpr int BoxW = 50, BoxH = 21;
static void dot(int x, int y, bool on)
{
    if (x < 0 || x > 127 || y < 0 || y > 63) return;
    uint8_t &b = fb[(y >> 3) * 128 + x]; const uint8_t m = uint8_t(1u << (y & 7)); b = uint8_t(on ? b | m : b & ~m);
}
static void area(int x, int y, int w, int h, bool on) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) dot(x + i, y + j, on); }
static void vessel(int a, int b, float t)                            /* it sways a little; drops run along it the way the sound goes */
{
    float ends[2][2];                                                /* from the edge of one box to the edge of the other: all of it can be seen */
    for (int e = 0; e < 2; e++) {
        const int me = e ? b : a, you = e ? a : b; const float mx = AT[me][0], my = AT[me][1], gx = AT[you][0] - mx, gy = AT[you][1] - my;
        ends[e][0] = mx; ends[e][1] = my; if (me == In || me == Out) continue;
        const bool edge = you == In || you == Out, close = edge && std::fabs(gx) < 40;
        ends[e][0] += close ? (gx < 0 ? -9.f : 9.f) : edge ? (gx < 0 ? -18.f : 18.f) : std::fabs(gx) < 5 ? 0 : gx < 0 ? -BoxW / 2 - 2.f : BoxW / 2 + 2.f;
        ends[e][1] += std::fabs(gy) < 5 ? 0 : gy < 0 ? -BoxH / 2 - 3.f : BoxH / 2 + 3.f;
    }
    const float ax = ends[0][0], ay = ends[0][1], bx = ends[1][0], by = ends[1][1], dx = bx - ax, dy = by - ay, len = std::sqrt(dx * dx + dy * dy), ph = float(a * 7 + b * 13) * .37f;
    const float sway = std::sin(1.3f * t + ph) * (a == In || b == Out ? 1.5f : std::min(4.f, len * .14f)), cx = (ax + bx) / 2 - dy / len * sway, cy = (ay + by) / 2 + dx / len * sway;
    auto spot = [&](float u, int size) {
        const float x = (1 - u) * (1 - u) * ax + 2 * (1 - u) * u * cx + u * u * bx, y = (1 - u) * (1 - u) * ay + 2 * (1 - u) * u * cy + u * u * by;
        const int r = size / 2; for (int j = 0; j < size; j++) for (int i = 0; i < size; i++) if (size < 4 || !((i == 0 || i == size - 1) && (j == 0 || j == size - 1))) dot(int(x + .5f) - r + i, int(y + .5f) - r + j, true);
    };
    const int n = int(len * 1.2f) + 1; for (int i = 0; i <= n; i++) spot(float(i) / float(n), 2);
    const int drops = len > 40 ? 2 : 1; for (int i = 0; i < drops; i++) { float u = 22 * t / len + float(i) / float(drops) + ph; u -= std::floor(u); spot(u, 5); }
}
static void letters(const char *w, int x, int y, int pitch, int wide, int high, bool on)
{
    for (; *w; w++, x += pitch) { int k = 0; while (LET[k] && LET[k] != *w) k++; if (LET[k]) for (int i = 0; i < wide; i++) for (int j = 0; j < high; j++) if (F[k][i * 5 / wide] >> (j * 7 / high) & 1) dot(x + i, y + j, on); }
}
static void dashes(int x, int y, int w, int h)                       /* an empty place */
{
    for (int i = 0; i < w; i++) if (i % 8 < 5) for (int t = 0; t < 2; t++) { dot(x + i, y + t, true); dot(x + i, y + h - 1 - t, true); }
    for (int j = 0; j < h; j++) if (j % 8 < 5) for (int t = 0; t < 2; t++) { dot(x + t, y + j, true); dot(x + w - 1 - t, y + j, true); }
}
static void picture_of(const char *a, const char *b)                 /* sent; and what it is, for the simulation */
{
    refresh();
    if (std::strcmp(was[0], a) || std::strcmp(was[1], b)) { std::strcpy(was[0], a); std::strncpy(was[1], b, 11); told(a, b); }
}
/* BALANCE and REVERB: four bars, in the order of the knobs */
static void bars(const char *name, const char *const *label, const float *v, int n)
{
    std::memset(fb, 0, sizeof fb);
    for (int i = 0; i < 4; i++) {
        const int x = 32 * i + 2;
        if (i >= n) { dashes(x, 0, 28, 46); continue; }
        area(x, 0, 28, 46, true); const int up = int(hold(v[i], 0, 1) * 42 + .5f); area(x + 2, 2, 24, 42 - up, false);
        const int l = int(std::strlen(label[i])), pitch = l > 4 ? 6 : 7; letters(label[i], 32 * i + (32 - (l * pitch - 1)) / 2, 49, pitch, pitch - 1, 15, true);
    }
    picture_of("BARS", name);
}
static void net(const char *word)                                    /* word: for a moment, across the middle */
{
    Chain &c = fx(); const float t = float(blocks % 5512500u) * (32 / 44100.f);
    std::memset(fb, 0, sizeof fb);
    for (int v = 1; v < Points; v++) for (int u = 0; u < Points; u++) if (c.from[v] >> u & 1) vessel(u, v, t);
    for (int e : {In, Out}) for (int i = 0; i < 6; i++) { const int x = e == In ? 0 : 122; area(x + i, 32 - 5 + i, 1, 11 - 2 * i, true); }                 /* arrows: in, out */
    for (int s = 0; s < c.used; s++) {
        const int x = AT[1 + s][0] - BoxW / 2, y = AT[1 + s][1] - BoxH / 2, g = std::clamp(int(c.slot[s].level * 8), 0, 1); const bool off = c.skip >> s & 1;
        area(x - 2, y - 2, BoxW + 4, BoxH + 4, false); area(x - g, y - g, BoxW + 2 * g, BoxH + 2 * g, true);                                             /* it swells with its sound */
        if (off) area(x + 1, y + 1, BoxW - 2, BoxH - 2, false);                                                                                       /* left out: hollow */
        const char *w = SHORT[c.slot[s].kind]; letters(w, x + (BoxW - (12 * int(std::strlen(w)) - 2)) / 2, y + 2, 12, 10, 17, off);
    }
    for (int s = c.used; s < Slots; s++) {                           /* the places still empty; a + blinks where the next one goes */
        const int x = AT[1 + s][0], y = AT[1 + s][1]; dashes(x - BoxW / 2, y - BoxH / 2, BoxW, BoxH);
        if (s == c.used && blocks % 1100 < 750) { area(x - 7, y - 1, 15, 3, true); area(x - 1, y - 7, 3, 15, true); }
    }
    if (*word) { const int w = 12 * int(std::strlen(word)) - 2; area(64 - w / 2 - 4, 24, w + 8, 16, false); letters(word, 64 - w / 2, 25, 12, 10, 14, true); }
    picture_of("NET", word);
}
static void stop(const char *s) { say(s, ""); for (;;) idle(); }
static void pass_time(uint32_t n) { for (uint32_t t = blocks; blocks - t < n;) idle(); }                      /* a block: 0.73 ms */
static void percent(char *p, float x) { int n = std::clamp(int(x * 100 + .5f), 0, 999); if (n > 99) *p++ = char('0' + n / 100); if (n > 9) *p++ = char('0' + n / 10 % 10); *p++ = char('0' + n % 10); *p++ = '%'; *p = 0; }
static bool pressed(int right) { return !((RD(GPIOD + 0x10) >> (right ? 9 : 10)) & 1); }
static void row_of_lights()                                          /* under the screen, from the left: the light of the tab one is in */
{
    static int shown = -1; if (tab == shown) return;
    shown = tab;
    lights(1u << (2 * shown) | 0xF00000u);                           /* two bits a light; the top four: both button rings */
}
static uint32_t dice;
static uint32_t roll()                                               /* a number nobody chose: the converters' noise and the clock at a press */
{
    dice = (dice ^ ticks() ^ blocks) * 2654435761u + 0x9E3779B9u;
    for (float f : in) { uint32_t b; std::memcpy(&b, &f, 4); dice = (dice ^ b ^ dice >> 15) * 2246822519u; }
    return dice ^ dice >> 13;
}
enum { More, Anew, Joined };
static void change(int how)                                          /* the chain fades to the plain sound, is changed, and fades back */
{
    Chain &c = fx(); if (how == More ? false : c.used < (how == Joined ? 2 : 1)) return;
    c.want = true; while (!c.held) idle();
    c.seed ^= roll(); if (how == More) { c.add(); eased = 0; } else if (how == Anew) c.redraw(); else c.rewire();
    if (eased && how != Joined) for (int i = 0; i < c.used; i++) c.slot[i].fx->ease();
    c.want = false; c.held = false;
}

/* The load test: RIGHT held as the module starts. How much of the processor each effect takes, at its worst. */
static void load_test()
{
    static float share[Kinds + 1]; Chain &c = fx(); char t[8]; uint32_t s = 1;
    say("LOAD", "TEST");
    for (int k = 0; k <= Kinds; k++) for (int j = 0; j < 12; j++) {
        c.init(sounds, Room, soundR, uint32_t(k * 100 + j)); if (k < Kinds) c.put(k); else c.rv[0] = 1;
        uint32_t sum = 0;
        for (int b = 0; b < 220; b++) { float x[N], l[N], r[N]; for (float &v : x) v = unit(s) - .5f; const uint32_t a = ticks(); c.block(x, l, r); if (b >= 20) sum += ticks() - a; WR(0x58004800u, 0xAAAA); }
        share[k] = std::max(share[k], float(sum) / 200 / float(BlockClocks));
    }
    while (pressed(1)) pause_(100000);
    for (int k = 0; k <= Kinds; k++) { percent(t, share[k]); say(k < Kinds ? kinds[k].name : "REVERB", t); pause_(20000000); while (!pressed(1)) WR(0x58004800u, 0xAAAA); while (pressed(1)) WR(0x58004800u, 0xAAAA); }
}

static void rest(uint32_t ms) { for (uint32_t i = 0; i < ms; i++) { pause_(100000); WR(0x58004800u, 0xAAAA); } }
enum { None, New, Added, Joins, Heavy, Arrived };
static void screen(int note)
{
    static uint32_t seen, shown, until_, drawn; static int news, left; Chain &c = fx(); char t[8] = {0}; const int k = turned;
    if (c.skip != left) { left = c.skip; if (left) note = Heavy; }
    if (note) { until_ = (blocks + (note == Heavy ? 2800 : note == Joins ? 1 : note == Arrived ? 1000 : 1400)) | 1; news = note; }
    if (note == Arrived || turns != seen) { seen = turns; shown = note == Arrived ? blocks : blocks + 2000; }
    const bool soon = int32_t(until_ - blocks) > 0, turning = k >= 0 && int32_t(shown - blocks) > 0;
    const bool title = soon && news == Arrived, due = blocks - drawn >= 70 || note;                          /* 20 pictures a second */
    static const char *const what[] = {"MIX", "DECAY", "DAMP", "SIZE"};
    if (tab == Rev) {
        if (turning) { percent(t, c.rv[k]); say(what[k], t); }
        else if (title) say("REVERB", "");
        else if (due) { drawn = blocks; bars("REVERB", what, c.rv, 4); }
    } else if (tab == Balance) {
        if (turning && k >= c.used) { t[0] = char('1' + k); say(t, "EMPTY"); }
        else if (turning) { percent(t, c.slot[k].mix); say(kinds[c.slot[k].kind].name, t); }
        else if (title) say("BALANCE", "");
        else if (due) { drawn = blocks; const char *w[4]; float v[4]; for (int i = 0; i < c.used; i++) { w[i] = SHORT[c.slot[i].kind]; v[i] = c.slot[i].mix; } bars("BALANCE", w, v, c.used); }
    } else if (due) {                                                /* the canvas, always */
        drawn = blocks;
        net(!soon ? "" : news == Added ? (c.used ? kinds[c.slot[c.used - 1].kind].name : "") : news == New ? "NEW" : news == Heavy ? "HEAVY" : "");
    }
}
#ifdef SIM_HOST
void main_loop()
#else
extern "C" void main_loop()
#endif
{
    static const char *const ERR[] = {"", "ERR1", "ERR2", "ERR3", "ERR4", "ERR5"};
    const int bad = clocks();
    WR(RCC + 0xE0, RD(RCC + 0xE0) | 0x1Fu | (1u << 24)); (void)RD(RCC + 0xE0);                               /* ports, ADC3 */
    HI(GPIOB, 12); LO(GPIOB, 13); HI(GPIOD, 8); HI(GPIOE, 4); HI(GPIOE, 11); LO(GPIOE, 12);
    pin(GPIOB, 12, 1); pin(GPIOB, 13, 1); pin(GPIOB, 14, 1); pin(GPIOB, 15, 1); pin(GPIOD, 8, 1);
    pin(GPIOE, 4, 1); pin(GPIOE, 6, 1); pin(GPIOE, 11, 1); pin(GPIOE, 12, 1); pin(GPIOD, 9, 0); pin(GPIOD, 10, 0);
    rest(2); LO(GPIOD, 8); rest(10); HI(GPIOD, 8); rest(10);
    for (uint8_t b : INIT) send(0, b);
    if (bad) stop(ERR[bad]);
    WR(0xE000EDFCu, RD(0xE000EDFCu) | (1u << 24)); WR(0xE0001FB0u, 0xC5ACCE55u); WR(0xE0001000u, RD(0xE0001000u) | 1u);      /* the cycle counter */
    say("BRAINIAC", "FX");
    lights(0xF00000u);
    WR(RCC + 0xDC, RD(RCC + 0xDC) | (7u << 29)); (void)RD(RCC + 0xDC);                                       /* the second memory */
    WR(RCC + 0x54, RD(RCC + 0x54) & ~(3u << 12)); WR(RCC + 0xE8, RD(RCC + 0xE8) | (1u << 21)); (void)RD(RCC + 0xE8);        /* I2C1 */
#ifndef SIM_HOST
    for (uint32_t a = ADDR(soundA); a < ADDR(soundR_end); a += 4) WR(a, 0);                                  /* whole words: its check bits are not set yet */
    for (uint32_t a = ADDR(soundB); a < ADDR(soundD) + 2 * Room; a += 4) WR(a, 0);
#endif
    filters();
    calibration();
    WR(RCC + 0x80, RD(RCC + 0x80) | (1u << 1)); WR(RCC + 0x80, RD(RCC + 0x80) & ~(1u << 1));                 /* DMA2 fresh */
    if (!panel_init()) stop("ERR6");
    if (!calibrated) voltsZero = cv(Q_VOCT, in[C_VOCT]);             /* not known: what is there now is no transposition */
    ::new (chainRoom) Chain;
    if (pressed(1)) load_test();
    fx().init(sounds, Room, soundR, roll());
    for (int k = 0; k < Knobs; k++) fx().knob[k] = at_[k] = knobNow(k);
    if (!ears()) stop("ERR7");
    audio();
    pass_time(1400);
    if (slips) stop("ERR8");                                         /* the ADC and the DAC out of step */
    bool l = false, r = false, lBefore = false, rBefore = false, lDone = false, rDone = false;               /* Done: this press has done its work */
    uint32_t lSince = 0, rSince = 0;
    for (;;) {
        const bool lNow = pressed(0), rNow = pressed(1), l0 = l, r0 = r; int note = None;
        if (lNow == lBefore) l = lNow;                               /* (twice the same: not the contact's own chatter) */
        if (rNow == rBefore) r = rNow;
        lBefore = lNow; rBefore = rNow;
        bool more = false;
        if (l && !l0) { lSince = blocks; lDone = false; if (r) { lDone = true; more = !rDone && blocks - rSince < 200; rDone = true; } }       /* both almost at once: the same */
        if (r && !r0) { rSince = blocks; rDone = false; if (l) { more = !(lDone && !l0); lDone = rDone = true; } }                          /* LEFT held, RIGHT clicked: as often as one likes */
        if (tab == Canvas) {
            if (more) { change(More); note = Added; }
            else if (r && !rDone && blocks - rSince >= 825) { rDone = true; if (fx().used > 1) { change(Joined); note = Joins; } }           /* RIGHT held, 0.6 s */
            else if (!r && r0 && !rDone && fx().used) { change(Anew); note = New; }
        }
        if (!l && l0 && !lDone && blocks - lSince < 825) { tab = uint8_t((tab + 1) % Tabs); turned = -1; note = Arrived; }
        fx().wash(); row_of_lights();
        screen(note);
        pass_time(14);
    }
}
