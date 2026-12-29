// The real main.cpp on a pretend module: buttons, knobs, jacks, screen, sound. sim [seed]
// SPDX-License-Identifier: MIT
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#define SIM_HOST
#include "main.cpp"
static std::map<uint32_t, uint32_t> cells; static uint32_t clockNow, heavy; static uint32_t ticks() { return clockNow += heavy; }     // heavy: clocks between two looks
static uint32_t &cell(uint32_t a) { return cells[a]; }
static uint32_t lit; static int fails, i2cAt = -1, i2cWrites; static void ok(const char *w, bool c) { printf("%s %s\n", c ? "ok  " : "FAIL", w); fails += !c; }

/* -------------------------------------------------------- the panel --- */
static float kn[Knobs] = {.5f, .5f, .5f, .5f}, voct = 0, levelJack = -1; static bool trigIn, trigHigh; static uint8_t ee[256];
static float un(int q, float v) { return ((v - cal[q][0]) / cal[q][1] + 1) / 2; }      // what the converter reads for a value
static uint32_t reading(uint32_t a)
{
    const uint32_t ch = cell(a + 0x30) >> 6 & 31; float v = .5f;
    if (a == ADC3) { if (ch == 0) v = kn[HARM]; else { const uint32_t at = (cell(GPIOD + 0x14) & 7) - 3; v = (at == J_TRIG && trigIn) || (at == J_LEVEL && levelJack >= 0) ? 1 : 0; } }
    else switch (ch) { case 14: v = kn[FREQ]; break; case 10: v = kn[TIMB]; break; case 16: v = kn[MORP]; break; case 19: v = un(Q_VOCT, voct); break; case 9: v = un(Q_LEVEL, std::max(0.f, levelJack)); break; case 5: v = un(Q_TRIG, trigHigh ? .8f : 0); break; default: v = .5f; }
    return uint32_t(hold(v, 0, 1) * 65535 + .5f);
}
volatile uint32_t *reg(uint32_t a)
{
    static uint32_t d;
    if (a == ADC1 + 0x40 || a == ADC3 + 0x40) { d = reading(a - 0x40); return &d; }
    if (a == ADC1 || a == ADC2 || a == ADC3) { d = 5; return &d; }
    if (a == LPTIM1) { d = 0x18; return &d; }
    if (a == I2C1 + 0x18) { d = 0x66; return &d; }
    if (a == I2C1 + 0x24) { d = ee[i2cAt++ & 255]; return &d; }
    return &cell(a);
}
void sim_set(uint32_t a, uint32_t v)
{
    if (a == GPIOE + 0x18) {                                         // the lights: a bit at each clock, shown when the latch goes up
        static bool data; static uint32_t in; const uint32_t up = v & 0xFFFF, down = v >> 16;
        if (up >> 6 & 1) data = true;
        if (down >> 6 & 1) data = false;
        if (up >> 12 & 1) in = in << 1 | data;
        if (up >> 4 & 1) lit = in & 0xFFFFFF;
    }
    if (a >= 0x58020000u && a < 0x58024000u && (a & 0x3FF) == 0x18) { uint32_t &o = cell(a - 4); o = (o | (v & 0xFFFF)) & ~(v >> 16); return; }
    if (a == RCC) { v &= ~((1u << 2) | (1u << 17) | (1u << 25) | (1u << 27) | (1u << 29)); if (v & 1) v |= 4; if (v & (1u << 16)) v |= 1u << 17; for (int p = 24; p <= 28; p += 2) if (v & (1u << p)) v |= 1u << (p + 1); }
    if (a == RCC + 0x10) v = (v & ~(7u << 3)) | (v & 7) << 3;
    if (a == PWR + 0x18) v |= 1u << 13;
    if (a == ADC1 + 8 || a == ADC2 + 8 || a == ADC3 + 8) v &= ~(1u << 31);
    if (a == I2C1 + 0x28) i2cAt = int((uint32_t(i2cAt) << 8 | v) & 0xFFFF);
    if (a == I2C1 + 0x04 && !(v & (1u << 10)) && (v >> 16 & 255) != 2) ++i2cWrites;
    cell(a) = v;
}

/* --------------------------------------------------------- the sound --- */
static char A[16], B[16]; static void told(const char *a, const char *b) { strcpy(A, a); strcpy(B, b); if (getenv("SHOW")) printf("     [%7.2f s] %s %s\n", blocks * 64 / 88200., a, b); }
static bool is(const char *a, const char *b = nullptr) { return !strcmp(A, a) && (!b || !strcmp(B, b)); }
static double made, amp = .3, peak[2], sum2[2], re_, im_, jump, lastOut, width; static long heard; static uint32_t wp; static int halfAt; static uint32_t noise = 3;
static double play() { return amp * std::sin(2 * M_PI * 440 * made / 88200); }
static void script();
static void idle()
{
    uint32_t *q = halfAt ? dma_out + 2 * Block : dma_out;
    for (int i = 0; i < Block; ++i, made += 1) {
        const double s[2] = {int16_t(q[2 * i]) / 32768., int16_t(q[2 * i + 1]) / 32768.};
        for (int k = 0; k < 2; ++k) { peak[k] = std::max(peak[k], std::fabs(s[k])); sum2[k] += s[k] * s[k]; }
        width += (s[0] - s[1]) * (s[0] - s[1]); re_ += s[0] * std::sin(2 * M_PI * 440 * made / 88200); im_ += s[0] * std::cos(2 * M_PI * 440 * made / 88200); ++heard; jump = std::max(jump, std::fabs(s[0] - lastOut)); lastOut = s[0];
        for (int p = 0; p < Over; ++p) { const double x = 1.62 * play() + .01 + .0006 * (2 * unit(noise) - 1); dma_in[wp++ & (Ring - 1)] = uint16_t(std::min(65535., std::max(0., std::floor((x + 1) * 32768 + .5)))); }
    }
    cell(EARS + 4) = Ring - ((wp + 5) & (Ring - 1)); cell(DMA2) = halfAt ? 1u << 11 : 1u << 10; halfAt ^= 1;
    clockNow = 0; audio_irq();
    script();
}
static void clear() { heard = 0; re_ = im_ = jump = width = 0; for (int k = 0; k < 2; ++k) peak[k] = sum2[k] = 0; }
static double level(int k) { return std::sqrt(sum2[k] / double(heard)); }

/* --------------------------------------------- what the user does --- */
static int step, wait_ = 1500, sub; static void buttons(bool l, bool r) { cell(GPIOD + 0x10) = 0xFFFF & ~((l ? 1u << 10 : 0u) | (r ? 1u << 9 : 0u)); }
static int press_[8][3], pressN, pressAt; static void add(bool l, bool r, int n) { press_[pressN][0] = l; press_[pressN][1] = r; press_[pressN++][2] = n; }
static void tap(bool l, bool r, int n = 100) { pressN = pressAt = 0; add(l, r, n); add(0, 0, 200); }
static void more(int clicks) { pressN = pressAt = 0; add(1, 0, 150); while (clicks--) { add(1, 1, 100); add(1, 0, 100); } add(0, 0, 200); }        // LEFT held, RIGHT clicked
static int kindsNow[4], adds; static float before[4], mixWas[4]; static uint32_t trigAt; static uint8_t net0[Points];
static bool lamp() { return (lit & 0xFFFFF) == 1u << (2 * tab); }                     // the light of this tab, and no other
static void picture() { static int n; if (!getenv("PIC")) return; char f[80]; snprintf(f, sizeof f, "build/pic%02d.pgm", n++); FILE *o = fopen(f, "wb"); fprintf(o, "P5 128 64 255\n"); for (int y = 0; y < 64; ++y) for (int x = 0; x < 128; ++x) fputc(fb[(y >> 3) * 128 + x] >> (y & 7) & 1 ? 255 : 0, o); fclose(o); }
static void script()
{
    Chain &c = fx();
    if (trigIn) { trigAt = (trigAt + 1) % 689; trigHigh = trigAt < 6; }               // 120 beats a minute: 689 blocks
    if (pressAt < pressN) { buttons(press_[pressAt][0], press_[pressAt][1]); if (--press_[pressAt][2] <= 0) ++pressAt; return; }
    if (wait_-- > 0) return;
    char t[120];
    switch (step++) {
        case 0: picture(); ok("starts with an empty canvas, first tab lit", is("NET", "") && lamp() && !c.used && calibrated && !i2cWrites); clear(); wait_ = 2000; break;
        case 1: { const double a = 2 / double(heard) * std::hypot(re_, im_); snprintf(t, sizeof t, "plain sound on both, as loud as it went in (%.4f of %.4f)", a, amp); ok(t, std::fabs(a / amp - 1) < .01 && std::fabs(level(0) - level(1)) < 1e-6 && width == 0); tap(0, 1); break; }
        case 2: ok("RIGHT with nothing there: still empty", is("NET", "") && !c.used); more(1); break;
        case 3: snprintf(t, sizeof t, "LEFT held, RIGHT clicked: %s %s", A, B); ok(t, tab == Canvas && c.used == ++adds && is("NET", kinds[c.slot[c.used - 1].kind].name) && lamp()); picture(); if (adds < 2) { step = 3; more(1); } else more(2); break;
        case 4: ok("RIGHT clicked twice while LEFT is held: two more, all at 50 %", c.slot[0].mix == .5f && c.slot[1].mix == .5f && c.slot[2].mix == .5f && c.slot[3].mix == .5f && tab == Canvas && c.used == 4 && is("NET", kinds[c.slot[3].kind].name) && lamp()); std::copy(c.from, c.from + Points, net0); for (int i = 0; i < 4; ++i) kindsNow[i] = c.slot[i].kind; before[0] = c.slot[0].base[0] + c.slot[1].base[0] + c.slot[2].base[0]; tap(0, 1); break;
        case 5: { bool same = c.used == 4; for (int i = 0; i < 4; ++i) same &= c.slot[i].kind == kindsNow[i]; ok("RIGHT: same effects and connections, new parameters, NEW", same && is("NET", "NEW") && std::equal(net0, net0 + Points, c.from) && before[0] != c.slot[0].base[0] + c.slot[1].base[0] + c.slot[2].base[0]); wait_ = 2000; break; }
        case 6: ok(".. then the net", is("NET")); picture(); before[0] = c.slot[0].base[0]; buttons(0, 1); wait_ = 700; break;
        case 7: ok("RIGHT held: not at once", std::equal(net0, net0 + Points, c.from)); wait_ = 300; break;
        case 8: ok("RIGHT held 0.6 s: other connections, all else as it was", !std::equal(net0, net0 + Points, c.from) && c.used == 4 && is("NET") && c.slot[0].base[0] == before[0]); picture(); std::copy(c.from, c.from + Points, net0); buttons(0, 0); wait_ = 300; break;
        case 9: ok("RIGHT let go: nothing more", std::equal(net0, net0 + Points, c.from) && c.slot[0].base[0] == before[0] && is("NET")); picture(); if (++sub < 9) { step = 90; tap(0, 1, 1000); } else { sub = 0; buttons(1, 0); wait_ = 1200; } break;
        case 90: step = 9; std::copy(c.from, c.from + Points, net0); break;
        case 10: buttons(0, 0); wait_ = 200; break;
        case 11: ok("LEFT held long and let go: still in CANVAS", tab == Canvas && is("NET")); before[1] = c.knob[TIMB]; tap(1, 0); step = 22; break;
        // REVERB
        case 12: ok("LEFT: REVERB, its light, chain as it was", is("REVERB") && lamp() && tab == Rev && c.used == 4 && c.slot[0].base[0] == before[0]); kn[TIMB] = .65f; wait_ = 300; break;
        case 13: snprintf(t, sizeof t, "leftmost knob (TIMBRE) half way up: %s %s", A, B); ok(t, is("MIX") && std::fabs(c.rv[0] - .5f) < .03f && c.knob[TIMB] == before[1]); kn[HARM] = .2f; wait_ = 300; break;
        case 14: snprintf(t, sizeof t, "HARMONICS down: %s %s", A, B); ok(t, is("DECAY") && c.rv[1] < .35f * .5f && c.rv[1] > 0); kn[FREQ] = .9f; wait_ = 300; break;
        case 15: ok("FREQ: DAMP", is("DAMP")); kn[MORP] = 1; wait_ = 300; break;
        case 16: ok("MORPH at its end: SIZE 100%", is("SIZE", "100%")); clear(); wait_ = 1500; break;
        case 17: ok("the reverb sounds, wide", width > 0); wait_ = 1500; break;
        case 18: ok(".. then the four bars", is("BARS", "REVERB")); picture(); amp = 0; tap(0, 1); break;
        case 19: ok("RIGHT in REVERB: nothing", c.slot[0].base[0] == before[0] && tab == Rev); more(1); break;
        case 20: ok("LEFT held, RIGHT clicked in REVERB: nothing", c.used == 4 && c.slot[0].kind == kindsNow[0] && tab == Rev); tap(0, 1, 1000); break;
        case 21: ok("RIGHT held in REVERB: nothing", std::equal(net0, net0 + Points, c.from)); tap(1, 0); step = 28; break;
        // BALANCE
        case 22: ok("LEFT: BALANCE, its light", is("BALANCE") && tab == Balance && lamp()); picture(); before[2] = c.rv[0]; kn[TIMB] = .3f; wait_ = 300; break;
        case 23: snprintf(t, sizeof t, "leftmost knob (TIMBRE) down: effect 1, %s %s", A, B); ok(t, is(kinds[kindsNow[0]].name) && B[strlen(B) - 1] == '%' && c.slot[0].mix != .5f && c.slot[1].mix == .5f && c.slot[2].mix == .5f && c.slot[3].mix == .5f && c.slot[0].mix < .7f && c.rv[0] == before[2]); kn[HARM] = .6f; wait_ = 300; break;
        case 24: snprintf(t, sizeof t, "second (HARMONICS): effect 2, %s %s", A, B); ok(t, is(kinds[kindsNow[1]].name) && c.slot[1].mix != .5f && c.slot[2].mix == .5f); kn[FREQ] = .1f; wait_ = 300; break;
        case 25: snprintf(t, sizeof t, "third (FREQ): effect 3, %s %s", A, B); ok(t, is(kinds[kindsNow[2]].name) && c.slot[2].mix != .5f && c.slot[3].mix == .5f); kn[MORP] = 0; wait_ = 300; break;
        case 26: snprintf(t, sizeof t, "rightmost (MORPH) at its end: effect 4, %s %s", A, B); ok(t, is(kinds[kindsNow[3]].name, "0%") && c.slot[3].mix == 0 && c.slot[3].mixNow == 0); wait_ = 2200; break;
        case 27: ok(".. then the four bars", is("BARS", "BALANCE")); picture(); for (int i = 0; i < 4; ++i) mixWas[i] = c.slot[i].mix; tap(1, 0); step = 12; break;
        // back in CANVAS
        case 28: ok("LEFT: CANVAS, its knobs where they were", is("NET", "") && lamp() && tab == Canvas && c.knob[TIMB] > 0 && c.used == 4); before[0] = c.knob[TIMB]; before[2] = c.rv[0]; wait_ = 1200; break;
        case 29: ok(".. then the net", is("NET") && c.knob[TIMB] == before[0]); kn[TIMB] = .8f; wait_ = 200; break;
        case 30: ok("now TIMBRE moves the chain, not the balance or the MIX", c.knob[TIMB] > before[0] && c.slot[0].mix == mixWas[0] && c.rv[0] == before[2] && is("NET")); tap(0, 1); break;
        case 31: { bool still = true; for (int i = 0; i < 4; ++i) still &= c.slot[i].mix == mixWas[i]; ok("RIGHT: the balances stay", still && c.used == 4); more(1); break; }
        case 32: ok("a fifth click: an empty canvas", !c.used && is("NET", "") && tab == Canvas); picture(); step = 60; more(1); break;
        case 60: step = 33; ok("the next: a new chain with one, its balance 50 %", c.used == 1 && is("NET", kinds[c.slot[0].kind].name) && c.slot[0].mix == .5f && lamp() && tab == Canvas); pressN = pressAt = 0; add(0, 1, 60); add(1, 1, 100); add(0, 0, 200); break;
        case 33: ok("both almost at once, RIGHT first: also adds", c.used == 2 && tab == Canvas); tap(1, 0); wait_ = 50; break;
        case 34: wait_ = 60; break;
        case 35: kn[MORP] = .5f; wait_ = 200; break;
        case 36: ok("BALANCE, a knob with no effect: 4 EMPTY", is("4", "EMPTY") && c.used == 2); tap(1, 0); break;
        case 37: trigIn = true; amp = .3; wait_ = 689 * 12; break;
        case 38: snprintf(t, sizeof t, "a clock at TRIG: %.0f samples a beat (22048)", double(c.clock.spb)); ok(t, std::fabs(c.clock.spb - 22048) < 60); trigIn = false; voct = 12; wait_ = 400; break;
        case 39: snprintf(t, sizeof t, "V/OCT an octave up: %.2f semitones", double(c.clock.volts)); ok(t, std::fabs(c.clock.volts - 12) < .3f); voct = 0; levelJack = 0; wait_ = 100; break;
        case 40: kn[TIMB] = 0; wait_ = 800; break;
        case 41: ok("MIX back at 0", c.rv[0] == 0 && c.mixNow == 0 && is("MIX", "0%") && !c.stale); clear(); wait_ = 2000; break;
        case 42: { const double a = 2 / double(heard) * std::hypot(re_, im_); snprintf(t, sizeof t, "LEVEL jack at 0: the plain sound (%.4f)", a); ok(t, std::fabs(a / amp - 1) < .01 && width == 0); levelJack = -1; tap(1, 0); break; }
        case 43: wait_ = 60; break;
        case 44: ok("round again to CANVAS", tab == Canvas); heavy = BlockClocks / uint32_t(1 + 2 * c.used); wait_ = 60; break;
        case 45: ok("too heavy: first with less", eased && !c.skip); wait_ = 500; break;
        case 46: ok(".. then without the heaviest, and it says so", (c.skip == 1 || c.skip == 2) && is("NET", "HEAVY")); picture(); heavy = 0; clear(); wait_ = 300; break;
        case 47: if (++sub < 60) { step = 47; pressN = pressAt = 0; for (int i = 0; i < 4; ++i) add(unit(noise) < .6f, unit(noise) < .6f, unit(noise) < .2f ? 1000 : 10 + int(unit(noise) * 100)); add(0, 0, 60); for (float &k : kn) k = unit(noise); wait_ = 100; break; }
            ok("240 presses at random: nothing out of bounds, never out of step", peak[0] <= 1 && peak[1] <= 1 && !slips && lamp()); break;
        default: printf("%d failures\n", fails); exit(fails != 0);
    }
}
int main(int argc, char **argv)
{
    noise = argc > 1 ? uint32_t(atoi(argv[1])) * 77u + 3 : 3; dice = noise;
    cell(RCC) = 1u << 24 | 1u << 25 | 1u << 16 | 1u << 17; cell(RCC + 0x10) = 3 | 3 << 3; cell(RCC + 0x2C) = 0x01FF0010; cell(0x5C001000u) = 0x20030450u; buttons(0, 0);
    ee[0x90] = 0xBB; for (int i = 0; i < Q_N; ++i) { float v[2] = {cal[i][0] + (i == Q_VOCT ? 1.5f : .01f), cal[i][1] * 1.01f}; memcpy(ee + 0x40 + 10 * i, v, 8); }
    if (argc > 2) {                                                  // the numbers written to the chip
        clocks(); const bool good = panel_init() && ears(); audio();
        const uint32_t d2 = cell(RCC + 0x38), i2 = cell(SPI3 + 0x50); const double p2 = 8e6 / (cell(RCC + 0x28) >> 12 & 63) * ((d2 & 511) + 1 + (cell(RCC + 0x3C) >> 3) / 8192.) / ((d2 >> 9 & 127) + 1);
        const double fs = p2 / 256 / (2 * (i2 >> 16 & 255) + (i2 >> 24 & 1)), trig = p2 / (cell(LPTIM1 + 0x18) + 1);
        ok("DAC 88.2 kHz, readings exactly 8 a frame", good && std::fabs(fs - 88200) < 1 && std::fabs(trig / fs - 8) < 1e-9);
        ok("MODEL: input 18 on ADC2, by the timer, to its own DMA stream", cell(ADC2 + 0x30) == 18u << 6 && cell(ADC2 + 0x1C) == 1u << 18 && (cell(ADC2 + 0x0C) >> 5 & 31) == 18 && (cell(ADC2 + 0x0C) >> 10 & 3) == 1 && cell(0x40020828u) == 10 && cell(EARS + 8) == ADC2 + 0x40 && (cell(ADC2 + 0x14) >> 24 & 7) == 3);
        ok("the rest on ADC1, one at a time, V/OCT among them", !(cell(ADC1 + 0x0C) >> 10 & 3) && cell(ADC1 + 0x1C) >> 19 & 1);
        ok("ADC clock right for newer chips", (cell(0x40022308u) >> 18 & 15) == 1 && (cell(0x58026308u) >> 18 & 15) == 1);
        cell(0x5C001000u) = 0x10030450u; panel_init(); ok(".. and for the oldest", (cell(0x40022308u) >> 18 & 15) == 2);
        printf("%d failures\n", fails); return fails != 0;
    }
    auto drawn = [](const char *s) { bool all = true; for (; *s; ++s) { int k = 0; while (LET[k] && LET[k] != *s) ++k; all &= *s == ' ' || LET[k]; } return all; };
    bool all = true; for (const Kind &k : kinds) all &= drawn(k.name);
    for (const char *s : {"BRAINIAC", "FX", "CLEAN", "NEW", "HEAVY", "LOAD", "TEST", "REVERB", "MIX", "DECAY", "DAMP", "SIZE", "BALANCE", "EMPTY", "HEAVY", "ERR", "0123456789%"}) all &= drawn(s);
    for (const char *s : SHORT) all &= drawn(s);
    ok("the screen has every letter it needs", all);
    main_loop();
}
