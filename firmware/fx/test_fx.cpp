// SPDX-License-Identifier: MIT
// Every effect by itself, many recipes, every kind of sound; then whole chains with buttons and knobs at random.
#include <cstdint>
static uint32_t ticks() { return 0; }
#include "chain.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <vector>
constexpr int Room = 74240;
static int16_t *sound[Slots]; static float *revMem; static Chain c;
static int fails; static void ok(bool good, const char *w) { if (!good) { ++fails; printf("FAIL %s\n", w); } }
static uint32_t ns = 5;
static float source(int kind, int t) {
  const float s = float(t) / Rate; const int beat = t % 22050;
  switch (kind) {
    case 0: return (std::sin(2 * Pi * (50 + 150 * std::exp(-float(beat) / 900)) * float(beat) / Rate) * std::exp(-float(beat) / 6000) + (t % 11025 > 5512 ? .3f * (2 * unit(ns) - 1) * std::exp(-float(t % 5512) / 800) : 0)) * .7f;    // drums
    case 1: return .3f * (std::sin(2 * Pi * 110 * s) + std::sin(2 * Pi * 164.8f * s) + .5f * std::sin(2 * Pi * 440 * s));                 // a chord
    case 2: return t < 66150 ? .5f * (2 * unit(ns) - 1) : .0007f * (2 * unit(ns) - 1);                                                 // noise, then an open jack
    case 3: return t % 200 < 100 ? 1.f : -1.f;                                                                                        // as loud as can be
    default: return 0;
  }
}
static double now() { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return double(t.tv_sec) * 1e9 + double(t.tv_nsec); }
static void fresh(uint32_t seed) { c.init(sound, Room, revMem, seed); }
int main(int argc, char **argv) {
  const int tries = argc > 1 ? atoi(argv[1]) : 40;
  for (auto &p : sound) p = static_cast<int16_t *>(aligned_alloc(64, Room * 2));      // (exactly as long: the address checker sees one step too far)
  revMem = static_cast<float *>(aligned_alloc(64, (Reverb::Room * 4 + 63) / 64 * 64));
  std::printf("%-8s %7s %7s %7s %8s %7s %7s\n", "", "in>out", "least", "most", "changes", "peak", "ns/blk");
  for (int k = 0; k < Kinds; ++k) {
    double least = 1e9, most = 0, sum = 0, change = 0, peak = 0, slow = 0, idle = 0; int n = 0, same = 0; char t[160];
    for (int seed = 0; seed < tries; ++seed) for (int kind = 0; kind < 5; ++kind) {
      fresh(uint32_t(seed * 5 + kind) * 7919u + 13u); c.held = true; c.put(k); ok(c.slot[0].mix == .5f, "not at 50 % at first"); if (seed % 3) c.slot[0].mix = c.slot[0].mixNow = 1; c.held = false;     // a third of them at 50 %, the others whole
     
      double in = 0, out = 0, diff = 0, time = 1e18, late = 0; const int blocks = 4100;
      for (int b = 0; b < blocks; ++b) {
        float x[N], l[N], r[N]; for (int i = 0; i < N; ++i) x[i] = source(kind, b * N + i);
        if (seed % 2) for (int j = 0; j < Knobs; ++j) c.knob[j] = .5f + .5f * std::sin(float(b) * .003f * float(j + 1) + float(seed));
        if (seed % 4 == 3) { c.clock.volts = float(b / 500 * 5 % 36 - 12); if (b % 689 == 0) ++c.clock.epoch; if (b % 1500 == 0) c.clock.spb = 13000 + float(b); }
        const double t0 = now(); c.block(x, l, r); time = std::min(time, now() - t0);
        for (int i = 0; i < N; ++i) { ok(std::isfinite(l[i]) && std::fabs(l[i]) <= 1.001f, kinds[k].name); if (b > 1400) { in += x[i] * x[i]; out += l[i] * l[i]; diff += (l[i] - x[i]) * (l[i] - x[i]); } peak = std::max(peak, double(std::fabs(l[i]))); if (kind == 2 && b > 3800) late += l[i] * l[i]; }
      }
      if (kind == 4) { snprintf(t, sizeof t, "%s: silence in, %.1e out (seed %d)", kinds[k].name, out, seed); ok(out < 1e-9, t); }
      else if (kind == 2) { idle = std::max(idle, std::sqrt(late / (300 * N))); }
      else { const double g = 10 * std::log10((out + 1e-12) / in); least = std::min(least, g); most = std::max(most, g); sum += g; ++n; const double d = 10 * std::log10((diff + 1e-12) / in); change += d; if (d < -25) ++same; }
      slow = std::max(slow, time);
    }
    printf("%-8s %6.1f  %6.1f  %6.1f  %6.1f   %6.2f %7.0f   open jack %5.1f dB  unheard %d of %d\n", kinds[k].name, sum / n, least, most, change / n, peak, slow, 20 * std::log10(idle + 1e-9), same, n);
    snprintf(t, sizeof t, "%s: mostly silent", kinds[k].name); ok(sum / n > -12, t); snprintf(t, sizeof t, "%s: does nothing", kinds[k].name); ok(same * 5 < n, t);
  }
  // whole chains: LEFT and RIGHT at any moment, knobs, jacks, the reverb
  uint32_t s = 99; int hist[Kinds]{}, destMin = 9, destMax = 0, wait = 0, press = 0; fresh(4242); double click = 0; int blocks = tries * 5000, nets = 0;
  for (int b = 0; b < blocks; ++b) {
    if (!wait && !(rnd(s) % 700)) { wait = 1; press = whole(s, 0, 2); c.want = true; }
    if (wait && c.held) {
      if (press == 1) { const int had = c.used, k = c.add(); if (k >= 0) ++hist[k]; ok(c.used == (had == Slots ? 0 : had + 1) && (k < 0) == (had == Slots), "one more, or none after four"); } else if (press) { if (c.rewire()) ++nets; } else c.redraw();
      { // the net: each effect after what feeds it, all of them fed, all of them heard
        uint32_t done = 1, fed = 0; for (int i = 0; i < c.used; ++i) { const int v = 1 + c.flow[i]; ok(c.from[v] && !(c.from[v] & ~done), "an effect before what feeds it"); done |= 1u << v; fed |= c.from[v]; }
        fed |= c.from[Out]; ok(c.from[Out] && !(c.from[Out] & ~done), "OUT fed by nothing"); ok(done == fed, "a point that leads nowhere"); ok(int(__builtin_popcount(done)) == c.used + 1, "an effect missing"); }
      for (int i = 0; i < c.used; ++i) for (int j = 0; j < i; ++j) ok(c.slot[i].kind != c.slot[j].kind, "the same effect twice");
      for (int k = 0; k < Knobs; ++k) if (c.used) { destMin = std::min(destMin, c.dests[k]); destMax = std::max(destMax, c.dests[k]); for (int i = 0; i < c.dests[k]; ++i) ok(c.dest[k][i].slot < c.used && c.dest[k][i].param < kinds[c.slot[c.dest[k][i].slot].kind].n, "a knob on nothing"); }
      c.want = false; c.held = false; wait = 0;
    }
    c.wash();
    if (!(rnd(s) % 50)) c.knob[rnd(s) & 3] = unit(s);
    if (!(rnd(s) % 90)) c.cv[rnd(s) & 3] = 2 * unit(s) - 1;
    if (!(rnd(s) % 400)) c.rv[rnd(s) & 3] = unit(s) < .3f ? 0 : unit(s);
    if (c.used && !(rnd(s) % 200)) { Slot &q = c.slot[rnd(s) % uint32_t(c.used)]; q.mix = unit(s) < .3f ? 0 : unit(s); }
    if (!(rnd(s) % 900)) c.wet = unit(s);
    if (!(rnd(s) % 300)) { ++c.clock.epoch; c.clock.spb = 13000 + 25000 * unit(s); }
    if (!(rnd(s) % 300)) c.clock.volts = 60 * unit(s) - 30;
    float x[N], l[N], r[N]; for (int i = 0; i < N; ++i) x[i] = source(b / 3000 % 5, b * N + i);
    c.block(x, l, r);
    for (int i = 0; i < N; ++i) { ok(std::isfinite(l[i]) && std::isfinite(r[i]) && std::fabs(l[i]) <= 1.001f && std::fabs(r[i]) <= 1.001f, "chain out of bounds"); click = std::max(click, double(std::fabs(l[i]))); }
    if (fails > 30) break;
  }
  printf("chains: drawn"); for (int h : hist) printf(" %d", h); printf("; things on a knob %d to %d; new nets %d\n", destMin, destMax, nets); ok(nets > tries / 4, "no new nets");
  { fresh(7); float x[N], l[N], r[N]; double d = 0; for (int b = 0; b < 3000; ++b) { for (int i = 0; i < N; ++i) x[i] = .6f * source(0, b * N + i); c.block(x, l, r); for (int i = 0; i < N; ++i) d = std::max(d, double(std::fabs(l[i] - x[i]))); } ok(d == 0, "no effects, no reverb: not the plain sound"); }
  { // the balances: all at 0 is the plain sound, whatever the effects; one set by hand outlives RIGHT, not a new chain
    fresh(8); for (int k = 0; k < Slots; ++k) c.put(k + 4); for (int i = 0; i < Slots; ++i) c.slot[i].mix = 0; c.redraw();
    float x[N], l[N], r[N]; double d = 0; for (int b = 0; b < 3000; ++b) { for (int i = 0; i < N; ++i) x[i] = .6f * source(0, b * N + i); c.block(x, l, r); if (b > 50) for (int i = 0; i < N; ++i) d = std::max(d, double(std::fabs(l[i] - x[i]))); }
    ok(d < 1e-6, "all balances at 0: not the plain sound");
    for (int t = 0; t < 40; ++t) { ok(c.rewire(), "nothing rewired"); double e = 0, p = 0; for (int b = 0; b < 2500; ++b) { for (int i = 0; i < N; ++i) x[i] = .5f * source(1, b * N + i); c.block(x, l, r); if (b > 2000) for (int i = 0; i < N; ++i) { e += (l[i] - x[i]) * (l[i] - x[i]); p += x[i] * x[i]; } } ok(e < p * 1e-4, "a rewired net at 0: not as loud as the plain sound"); } for (int i = 0; i < Slots; ++i) ok(c.slot[i].mix == 0, "a balance lost at RIGHT");
    c.add(); ok(!c.used, "after four: not empty"); for (int b = 0; b < 200; ++b) { for (int i = 0; i < N; ++i) x[i] = .5f * source(1, b * N + i); c.block(x, l, r); if (b > 50) for (int i = 0; i < N; ++i) ok(l[i] == x[i], "an empty canvas: not the plain sound"); }
    c.add(); ok(c.used == 1 && c.slot[0].mix == .5f, "a new chain with an old balance"); }
  { // four at 50 %, drawn at random, joined in a row or anyhow: about as loud as what goes in
    double worst = 0, least = 0, sum = 0; const int runs = 60;
    for (int t = 0; t < runs; ++t) {
      fresh(uint32_t(900 + t)); for (int i = 0; i < Slots; ++i) c.add(); if (t % 2) c.rewire();
      double in = 0, o = 0; for (int b = 0; b < 5000; ++b) { float x[N], l[N], r[N]; for (int i = 0; i < N; ++i) x[i] = .5f * source(t % 4 < 2 ? 1 : 0, b * N + i); c.block(x, l, r); if (b > 1500) for (int i = 0; i < N; ++i) { in += x[i] * x[i]; o += l[i] * l[i]; } }
      const double g = 10 * std::log10(o / in); worst = std::max(worst, g); least = std::min(least, g); sum += g;
    }
    printf("four at 50 %%: %.1f dB on average, %.1f to %.1f\n", sum / runs, least, worst); ok(std::fabs(sum / runs) < 3 && worst < 6, "four at 50 %: they pile up"); }
  printf("effect states: biggest %zu bytes\n%d failures\n", biggest(), fails); return fails != 0;
}
