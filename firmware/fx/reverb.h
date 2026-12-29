// SPDX-License-Identifier: GPL-3.0-or-later
// The master reverb: the Biofield's, from Amalthea (src/biofield_reverb*), written anew in floating point.
// The original is a translated program in 24-bit whole numbers, with 64-bit sums; this is the same network, read out of
// it: a one-pole filter, five early taps, two all-passes in a row, twelve damped combs side by side, fixed signs to left
// and right. test_reverb.cpp holds the two against each other.
// Changed on purpose: no pre-delay of any kind. The original feeds its all-passes and combs 81 ms after the sound; here
// they get it at once (Taps::late = 0). A new SIZE is crossfaded, where the original jumps.
#pragma once
#include <cmath>
#include <cstring>
#include <algorithm>

struct Reverb {
  static constexpr int Combs = 12, Frames = 16, Early = 3584, DiffA = 2090, DiffB = 1376, CombRoom = 18600;
  static constexpr int Room = Early + DiffA + DiffB + CombRoom;      // floats
  static constexpr float TotMost = 18200;
  float *early = nullptr, *diff[2]{}, *comb[Combs]{};
  int combRoom[Combs]{}, diffRoom[2]{DiffA, DiffB}, earlyAt = 0, diffAt[2]{}, combAt[Combs]{};
  int diffLen[2]{100, 60}, diffNew[2]{100, 60}, combLen[Combs]{}, combNew[Combs]{};
  float fbk[Combs]{}, hold[Combs]{}, damp[Combs]{};                   // feedback, its low-pass, the low-pass's state
  float g = -100.f / 128, inPrev = 0, inOut = 0, K = .992f, hp = 0;
  float fade = 1;                                                    // 0 .. 1: from the old lengths to the new
  int late = 0;                                                      // where the combs listen: 0 = at once (the original: 3577)
  static constexpr int Tap[5] = {454, 1983, 2325, 2751, 3493};
  static constexpr int OriginalLate = 3577;
  static constexpr float LenW[Combs] = {596316, 577080, 634788, 654024, 682237, 701473, 724556, 705320, 759822, 779058, 796584, 777348};
  static constexpr float DecW[Combs] = {6157659, 6362915, 5784468, 5614336, 5382165, 5234573, 5067808, 5206021, 4832593, 4713270, 4609570, 4723637};

  void init(float *mem) {
    std::memset(mem, 0, size_t(Room) * sizeof(float));
    early = mem; mem += Early;
    diff[0] = mem; mem += DiffA; diff[1] = mem; mem += DiffB;
    for (int k = 0; k < Combs; ++k) { comb[k] = mem; combRoom[k] = int(TotMost * LenW[k] / 8388608.f) + 2; mem += combRoom[k]; }
    set(53, 100, 110); std::copy(combNew, combNew + Combs, combLen); std::copy(diffNew, diffNew + 2, diffLen); fade = 1;
  }
  // As in the instrument's list, 0 .. 127, but in between too. (Its SHAPE stays at 64, LOWPASS at 127, HIGHPASS at 0,
  // DIFFUSION at 100: what Amalthea starts with.)
  void set(float size, float decay, float damping) {
    const float d = 1 - decay / 128, h = std::clamp((127 - damping) / 128, 0.f, .95f);
    const float M = std::min(5000.f, 2 * (206 + 22 * size)), tot = std::min(2653 + 144 * size, TotMost);
    for (int k = 0; k < Combs; ++k) {
      const float G = std::exp2(-DecW[k] / 8388608.f * d * d);
      fbk[k] = G * (1 - h); hold[k] = G * h;
    }
    if (fade < 1) return;                                            // (the next call takes it up)
    int n[Combs], m[2] = {std::min(int(M * 3491840 / 8388608.f), DiffA - 1), std::min(int(M * 2304000 / 8388608.f), DiffB - 1)};
    for (int k = 0; k < Combs; ++k) n[k] = std::min(int(tot * LenW[k] / 8388608.f), combRoom[k] - 1);
    if (std::abs(n[0] - combLen[0]) > 1 || std::abs(m[0] - diffLen[0]) > 1) {
      std::copy(n, n + Combs, combNew); std::copy(m, m + 2, diffNew); fade = 0;
    }
  }
  static float at(const float *b, int room, int w, int ago) { int i = w - ago; if (i < 0) i += room; return b[i]; }
  // One block, mono in, stereo wet out. n <= 32
  void run(const float *in, float *l, float *r, int n) {
    float t5[32];
    const float c1 = 1 - g * g, g0 = K * (1 - hp * .5f) * .25f, c = -hp * K * .125f, d = 1 - K;
    const bool moving = fade < 1;
    const float f0 = fade, step = 1.f / 1024;
    for (int i = 0; i < n; ++i) {
      const float s = in[i];
      inOut = g0 * s + c * inPrev + d * inOut + 1e-20f; inPrev = s;
      early[earlyAt] = inOut;
      const float e0 = at(early, Early, earlyAt, Tap[0]), e1 = at(early, Early, earlyAt, Tap[1]), e2 = at(early, Early, earlyAt, Tap[2]);
      const float e3 = at(early, Early, earlyAt, Tap[3]), e4 = at(early, Early, earlyAt, Tap[4]);
      float u = late ? at(early, Early, earlyAt, late) : inOut;
      const float f = moving ? std::min(1.f, f0 + step * float(i + 1)) : 1.f;
      for (int k = 0; k < 2; ++k) {
        float w = at(diff[k], diffRoom[k], diffAt[k], diffLen[k]);
        if (moving) w += (at(diff[k], diffRoom[k], diffAt[k], diffNew[k]) - w) * f;
        diff[k][diffAt[k]] = u + g * w; u = c1 * w - g * u;
        if (++diffAt[k] == diffRoom[k]) diffAt[k] = 0;
      }
      t5[i] = u; l[i] = e0 + e1 - e2; r[i] = e4 + u - e3;
      if (++earlyAt == Early) earlyAt = 0;
    }
    static constexpr signed char Sign[Combs] = {1, -1, -1, -1, 1, 1, 1, 1, 1, -1, -1, -1};
    for (int k = 0; k < Combs; ++k) {
      float *b = comb[k], *o = k < 6 ? l : r, v = damp[k];
      const int room = combRoom[k]; int w = combAt[k], a = w - combLen[k], q = w - combNew[k];
      if (a < 0) a += room;
      if (q < 0) q += room;
      const float fb = fbk[k], ho = hold[k], sg = Sign[k];
      for (int i = 0; i < n; ++i) {
        float y = b[a];
        if (++a == room) a = 0;
        if (moving) { y += (b[q] - y) * std::min(1.f, f0 + step * float(i + 1)); if (++q == room) q = 0; }
        o[i] += sg * y;
        v = t5[i] + fb * y + ho * v;
        b[w] = v;
        if (++w == room) w = 0;
      }
      combAt[k] = w; damp[k] = v;
    }
    for (int i = 0; i < n; ++i) { l[i] *= .25f; r[i] *= .25f; }
    if (moving) { fade = std::min(1.f, f0 + step * float(n)); if (fade >= 1) { std::copy(combNew, combNew + Combs, combLen); std::copy(diffNew, diffNew + 2, diffLen); } }
  }
};
