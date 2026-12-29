// SPDX-License-Identifier: GPL-3.0-or-later
// The rewritten reverb against Amalthea's original, and then as it is used: how soon does it answer?
// (Above SIZE 65 the original runs out of memory for its lines and stops growing; here it grows on, so they part.)
#include "reverb.h"
#include "biofield_reverb.hpp"
#include <cstdio>
#include <vector>
static float mem[Reverb::Room];
static int fails;
static void ok(const char *w, bool c) { printf("%s %s\n", c ? "ok  " : "FAIL", w); fails += !c; }
int main() {
  for (int size : {5, 35, 60}) for (int decay : {40, 100}) for (int damping : {60, 110}) {
    amalthea::BiofieldReverb o; amalthea::BiofieldReverb::Controls c;
    c.size = size; c.decay = decay; c.lowpass = 127; c.damping = damping; o.set(c);
    static Reverb v; v = Reverb(); v.init(mem); v.late = Reverb::OriginalLate; v.fade = 1;
    v.set(float(size), float(decay), float(damping)); std::copy(v.combNew, v.combNew + 12, v.combLen); std::copy(v.diffNew, v.diffNew + 2, v.diffLen); v.fade = 1;
    double diff = 0, all = 0; uint32_t s = 1;
    for (int b = 0; b < 44100 * 2 / 16; ++b) {
      int in[32], out[32]; float x[16], l[16], r[16];
      for (int i = 0; i < 16; ++i) { s = s * 1664525u + 1013904223u; const int q = b < 1000 ? int(s) >> 14 : 0; in[2 * i] = in[2 * i + 1] = q; x[i] = 2 * float(q) / 8388608.f; }
      o.play(in, out); v.run(x, l, r, 16);
      for (int i = 0; i < 16; ++i) { const double p = out[2 * i] / 8388608., q = out[2 * i + 1] / 8388608.; diff += (p - l[i]) * (p - l[i]) + (q - r[i]) * (q - r[i]); all += p * p + q * q; }
    }
    char t[99]; const double db = 10 * std::log10(diff / all + 1e-20);
    snprintf(t, sizeof t, "size %d decay %d damping %d: apart by %.1f dB", size, decay, damping, db); ok(t, db < -40);
  }
  for (float size : {0.f, 53.f, 106.f}) {
    static Reverb v; v = Reverb(); v.init(mem); v.set(size, 100, 100); std::copy(v.combNew, v.combNew + 12, v.combLen); std::copy(v.diffNew, v.diffNew + 2, v.diffLen); v.fade = 1;
    std::vector<double> y; double all = 0, most = 0, sum = 0;
    for (int b = 0; b < 44100 * 3 / 32; ++b) { float x[32] = {}, l[32], r[32]; if (!b) x[0] = 1; v.run(x, l, r, 32); for (int i = 0; i < 32; ++i) { const double e = double(l[i]) * l[i] + double(r[i]) * r[i]; y.push_back(e); all += e; most = std::max(most, e); } }
    size_t first = 0, tenth = 0; while (y[first] < most / 1000) ++first; while ((sum += y[tenth]) < all / 10) ++tenth;
    char t[99]; snprintf(t, sizeof t, "size %.0f: answers after %.2f ms, a tenth of its energy by %.1f ms", double(size), first / 44.1, tenth / 44.1); ok(t, first < 3);
  }
  { static Reverb v; v = Reverb(); v.init(mem); double worst = 0; uint32_t s = 7;                 // everything turned at once, long and loud
    for (int b = 0; b < 44100 * 60 / 32; ++b) { float x[32], l[32], r[32]; for (float &q : x) { s = s * 1664525u + 1013904223u; q = float(int(s)) / 2147483648.f; }
      v.set(float(s >> 8 & 127) * .83f, 124, float(s >> 16 & 127)); v.run(x, l, r, 32); for (int i = 0; i < 32; ++i) worst = std::max(worst, double(std::fabs(l[i]) + std::fabs(r[i]))); }
    printf("     loudest under abuse %.2f\n", worst); ok("stays in bounds", std::isfinite(worst) && worst < 50); }
  printf("%d failures\n", fails); return fails != 0;
}
