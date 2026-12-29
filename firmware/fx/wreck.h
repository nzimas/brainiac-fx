// SPDX-License-Identifier: GPL-3.0-or-later
// The effects that distort, and ECHO. From Amalthea, made mono. The originals:
//   DIST     ATTIC's DIST, after Biztortion (Gabriel Bizzo), GPL-3.0; one band or two
//   BENT     bent_dsp, after Sinevibes Malfunction
//   CRUSH    ATTIC's CRUSH: our CORROSION and Airwindows BitGlitter (Chris Johnson, MIT)
//   TEAR     Airwindows Disintegrate, GRIND Airwindows PitchNasty (Chris Johnson, MIT)
//   FLIP     Polarizer, ECHO Transverb: Destroy FX (Sophia Poirier, Tom Murphy 7), GPL-2.0-or-later
//   MONSTER  Treemonster (Surge Synth Team), GPL-3.0-or-later
#pragma once
#include "fx.h"
inline float squash(float x) { x = hold(x, -4.9f, 4.9f); const float q = x * x; return x * (135135 + q * (17325 + q * (378 + q))) / (135135 + q * (62370 + q * (3150 + q * 28))); }   // tanh
inline float sine(float x) { x *= 1 / (2 * Pi); x -= std::floor(x + .5f); const float y = x * (8 - 16 * std::fabs(x)); return y * (.775f + .225f * std::fabs(y)); }                       // sin

/* ------------------------------------------------------------------ DIST --- */
struct Dist final : Fx {
  static constexpr P params[] = {{"DRIVE", .2f, .8f, 2}, {"PITCH", .25f, .8f, 2}, {"WIDTH", .3f, 1, 1}, {"SLOPE", 0, .5f, 2}, {"FOLD", 0, 0, 2}, {"FOLDS", .1f, .8f, 1},
    {"LOPSIDED", .5f, .5f, 2}, {"BIAS", .3f, .7f, 1}, {"PEAK", 0, .7f, 2}, {"RING", .2f, .8f, 1}, {"SMEAR", 0, 0, 2}, {"SPLIT", 0, 0, 1}};
  static void character(float *v, uint32_t &s) {
    switch (whole(s, 0, 4)) {
      case 0: v[3] = among(s, 0, .25f); break;                                      // saturation
      case 1: v[4] = among(s, .4f, 1); v[3] = among(s, 0, .2f); break;              // folding
      case 2: v[3] = among(s, .1f, .6f); v[6] = unit(s) < .5f ? among(s, 0, .3f) : among(s, .7f, 1); break;    // the asymmetric clip
      case 3: v[10] = among(s, .3f, .8f); if (unit(s) < .4f) v[4] = among(s, .1f, .4f); break;                // the smear
      default: v[11] = among(s, .3f, 1); v[2] = among(s, .1f, .4f); if (unit(s) < .5f) v[4] = among(s, .2f, .8f); break;    // two bands
    }
    if (unit(s) < .4f) v[8] = 0;
    if (v[11] <= 0 && unit(s) < .5f) v[2] = 1;
  }
  struct Band { Biquad lo, hi, pk; float slew = 0, dx = 0, dy = 0; bool useLo = false, useHi = false, usePk = false; } b[2];
  float drive = 1, driveTo = 1, ta = 1, ts = 1, sa = 0, sf = 1, sym = 0, bias = 0, slew = 0, split = 0; bool easy = false;
  explicit Dist(Mem) {}
  void ease() override { easy = true; }
  void set(const float *v, const Clock &c) override {
    driveTo = decibels(40 * v[0]); ts = 1 + 14 * v[3] * v[3]; sa = v[4] < .02f ? 0 : v[4]; ta = 1 - .6f * sa; sf = .5f * std::pow(48.f, v[5]);
    sym = 2 * v[6] - 1; if (std::fabs(sym) < .06f) sym = 0; bias = 1.4f * (v[7] - .5f);
    slew = v[10] < .05f ? 0 : 10000 / Rate * std::pow(.00001f, .12f + .4f * v[10]); split = v[11] < .1f ? 0 : v[11];
    const float note = 24 + 84 * v[1] + c.volts, width = 18 + 118 * v[2], q = .5f * std::pow(16.f, v[9]), db = 22 * v[8];
    for (int k = 0; k < 2; ++k) {                                    // the second band above the first
      Band &z = b[k]; const float f = hold(440 * cents(note + (k ? .6f * width + 12 : 0) - 69), 20, 16000), lo = f * cents(-width / 2), hi = f * cents(width / 2);
      z.useLo = lo > 25; z.useHi = hi < 18000; z.usePk = db > .5f;
      if (z.useLo) z.lo.highPass(std::min(lo, 16000.f), .7071f);
      if (z.useHi) z.hi.lowPass(hi, .7071f);
      if (z.usePk) z.pk.peak(f, q, db);
    }
  }
  float band(Band &z, float x, float d) {
    x += 1e-20f;
    if (z.useLo) x = z.lo.run(x);
    if (z.usePk) x = z.pk.run(x);
    if (z.useHi) x = z.hi.run(x);
    x *= d;
    float w = ta * squash(x * ts); if (sa > 0) w += sa * sine(x * sf);
    if (sym > 0) { if (x >= -bias) w = x * sym + w * (1 - sym); } else if (sym < 0) { if (x < -bias) w = w * (1 + sym) - x * sym; }
    w = hold(w, -1, 1);
    if (slew > 0) { z.slew += hold(w - z.slew, -slew, slew); w = z.slew; }
    const float y = .99964f * (w - z.dx) + .99929f * z.dy; z.dx = w; z.dy = y + 1e-20f;   // 5 Hz
    return y;
  }
  void run(float *x, const Clock &) override {
    const float st = (driveTo - drive) / N, sp = easy ? 0 : split;
    for (int i = 0; i < N; ++i) { drive += st; const float in = x[i]; x[i] = band(b[0], in, drive); if (sp > 0) x[i] = .75f * (x[i] + sp * band(b[1], in, drive)); }
  }
};

/* ------------------------------------------------------------------ BENT --- */
struct Bent final : Fx {
  static constexpr P params[] = {{"PRESET", 0, 1, 0}, {"BEND", .5f, .5f, 2}, {"DAMP", .5f, .5f, 2}, {"CUTOFF", .5f, .5f, 2}, {"RESONANCE", .3f, .3f, 1}, {"BEND SWING", .5f, .5f, 2}, {"FILTER SWING", .5f, .5f, 2}, {"SPEED", .35f, .65f, 1}};
  enum { Off, Lp, Hp, Bp, Notch, Peak };
  struct Pre { float hz, res; bool b; float cut, cutRes; uint8_t mode, stages; float d1, r1; uint8_t w1; float d2, r2; uint8_t w2; };        // r: beats a turn / 4
  static constexpr Pre pre[24] = {                                   // Malfunction's factory settings, as bent_presets.inc has them
    {20000, 100, 0, 3052, 35, Lp, 1, 0, .25f, 0, -49, .25f, 6}, {1146, 36, 0, 20000, 20, Off, 2, -14, 4, 2, 0, .25f, 0}, {200, 15, 1, 1004, 20, Hp, 2, 1, .5f, 0, 0, .25f, 0}, {2500, 50, 0, 20000, 20, Lp, 2, 0, .25f, 0, 0, .25f, 0},
    {10452, 15, 1, 20000, 15, Lp, 4, -35, 1, 12, -75, .25f, 11}, {800, 39, 1, 100, 15, Hp, 4, 1, .75f, 0, 0, 1, 1}, {7766, 28, 1, 2047, 0, Notch, 4, -29, 1, 4, 100, 1, 0}, {1051, 0, 0, 6247, 15, Hp, 4, 100, 1, 2, -100, .5f, 14},
    {20000, 0, 0, 1148, 15, Lp, 2, -9, .25f, 1, 100, .25f, 10}, {175, 0, 1, 1002, 47, Peak, 4, 0, .25f, 0, 77, 2, 1}, {20000, 16, 0, 1948, 30, Notch, 4, -2, .25f, 7, 68, .1667f, 1}, {20000, 0, 1, 1750, 67, Bp, 2, 0, .25f, 0, 30, 1, 0},
    {20000, 0, 0, 8752, 30, Notch, 2, -20, .5f, 12, -100, .25f, 10}, {100, 100, 0, 538, 0, Notch, 4, 0, .25f, 0, 45, 1.5f, 0}, {4048, 70, 1, 6955, 25, Notch, 4, -63, 1, 10, -100, 1, 2}, {493, 25, 1, 105, 10, Hp, 3, -10, 4, 2, -15, 4, 2},
    {4850, 0, 0, 20000, 20, Lp, 2, 3, .045f, 0, 0, .25f, 0}, {336, 16, 1, 7287, 41, Bp, 1, 30, .5f, 3, -49, .5f, 6}, {601, 31, 0, 735, 21, Lp, 4, 30, 1, 14, 49, 2, 14}, {305, 10, 0, 2950, 15, Off, 2, 89, .5f, 14, 37, .75f, 13},
    {1500, 0, 0, 195, 15, Hp, 1, 3, .65f, 0, 0, .25f, 0}, {771, 0, 1, 3202, 15, Lp, 2, -100, .25f, 10, 55, 1, 2}, {375, 30, 0, 1246, 25, Hp, 2, -35, .25f, 3, 45, .125f, 2}, {2496, 50, 0, 20000, 0, Notch, 4, 100, .25f, 2, -100, 1, 12}};
  static float place(float hz) { return std::log(hz / 20) / std::log(1000.f); }
  static float hertz(float v) { return 20 * std::pow(1000.f, v); }
  static void character(float *v, uint32_t &s) {
    const Pre &p = pre[choice(v[0], 24)];
    auto near = [&](float x, float by) { return hold(x + among(s, -by, by), 0, 1); };
    v[1] = near(place(p.hz), .08f); v[2] = near(p.res * .01f, .1f); v[3] = near(place(p.cut), .08f); v[4] = near(p.cutRes * .01f, .1f); v[5] = near(.5f + .005f * p.d1, .06f); v[6] = near(.5f + .005f * p.d2, .06f);
  }
  static float wave(int k, float p) {
    if ((0x323u >> k) & 1u) { p += .25f; if (p >= 1) p -= 1; }
    const float tri = p <= .25f ? 4 * p : p <= .75f ? 2 - 4 * p : 4 * p - 4;
    switch (k) {
      case 0: return std::cos(2 * Pi * p); case 1: return tri; case 2: return 1 - 2 * p; case 3: return p <= .5f ? 1.f : -1.f; case 4: return p <= .25f ? 1.f : -1.f;
      case 6: return (p <= .5f ? 1 - 2 * p : 2 * p - 2) * .5f + .5f;
      case 7: { if (p <= .5f) { const float x = 4 * p - 1, y = x * x; return 1 - y * y; } const float y = (4 * p - 3) * (4 * p - 3); return y * y - 1; }
      case 10: return 1.0067836f * std::exp(-5 * p) - .0067836544f;
      case 11: if (p <= .5f) return std::cbrt(2 * p); p = 2 - 2 * p; return p * p * p;
      case 12: return p <= .375f || p > .625f ? 0.f : 1 - .5f * (p <= .5f ? 7 - 16 * p : 16 * p - 9) - .5f;
      case 13: return p <= .3333f ? 1.f : p <= .6667f ? .5f : 0.f;
      case 14: return p <= .25f ? 1.f : p <= .5f ? .6667f : p <= .75f ? .3333f : 0.f;
    }
    return 0;
  }
  struct Stage { float low = 0, band = 0; };
  struct Four {
    Stage s[4];
    void run(float *d, float g) {
      for (int k = 0; k < 4; ++k) {
        float x = d[k], high = 0;
        for (int i = 0; i < 3; ++i) { Stage &q = s[i]; for (int j = 0; j < 2; ++j) { q.low += q.band * g; high = x - q.band - q.low; q.band += high * g; } x = q.low; }
        const float extra = high * g + s[2].band; Stage &q = s[3]; q.low += (extra + q.band) * g; q.band = (x - extra - q.low) * g + extra; d[k] = q.low;
      }
    }
  } up, down;
  Stage f[4]; float x_ = 0, y_ = 0, g4, bend = .5f, damp = .5f, cut = .5f, res = .3f, d1 = 0, d2 = 0, p1 = 0, p2 = 0, l1 = 0, l2 = 0, speed = 1, env = 0, hush = 0, kNow = .1f, gNow = .1f; const Pre *p = pre; bool easy = false;
  explicit Bent(Mem) { g4 = std::sin(Pi / 2 / (4 * Rate) * 17500); }
  void ease() override { easy = true; }
  void set(const float *v, const Clock &) override { p = &pre[choice(v[0], 24)]; bend = v[1]; damp = v[2]; cut = v[3]; res = v[4]; d1 = 2 * v[5] - 1; d2 = 2 * v[6] - 1; if (std::fabs(d1) < .02f) d1 = 0; if (std::fabs(d2) < .02f) d2 = 0; speed = std::exp2(std::floor(8 * v[7] - 3.5f)); }
  void run(float *io, const Clock &c) override {
    const float beat = float(N / 4) / (c.spb * 4), s1 = beat / p->r1 * speed, s2 = beat / p->r2 * speed, dm = .9f - .9f * damp; const int st = easy ? 1 : p->stages, mode = p->mode;
    float r = res; for (int i = 1; i < st; ++i) r *= .735f; if (mode == Peak) r *= .5f;
    r = 1 / (3.5f * r + .5f);
    for (int q = 0; q < 4; ++q) {                                    // the swings eight samples at a time
      l1 += (wave(p->w1, p1) - l1) * .17f * 1.5f; l2 += (wave(p->w2, p2) - l2) * .17f * 1.5f; p1 += s1; p1 -= std::floor(p1); p2 += s2; p2 -= std::floor(p2);
      const float kTo = 2 * Pi / (4 * Rate) * hold(hertz(bend) * std::exp2(8 * d1 * l1), 20, 20000), gTo = std::tan(Pi / Rate * hold(hertz(cut) * std::exp2(8 * d2 * l2), 20, 18500));
      const float ks = (kTo - kNow) / 8, gs = (gTo - gNow) / 8;
      for (int i = q * 8; i < q * 8 + 8; ++i) {
        const float in = io[i]; kNow += ks; gNow += gs; const float k = kNow, g = gNow, ret = 1 - k * dm;
        if (std::fabs(in) > .002f) hush = Rate * .025f;
        if (hush > 0) { hush -= 1; env = std::min(1.f, env + 1000 / Rate); } else env += (-.01f - env) * (20 / Rate);
        if (env < 0) env = 0;
        float d[4] = {in, 0, 0, 0}; up.run(d, g4);
        for (float &z : d) {
          const float xn = k * hold(z * 4, -1, 1) + ret * x_ - y_ * k, yn = ret * y_ - xn * k; const bool a = std::fabs(xn) > 1, b = std::fabs(yn) > 1;
          x_ = a || (!p->b && b) ? 0 : xn; y_ = b || (!p->b && a) ? 0 : yn; z = y_;
        }
        down.run(d, g4); float w = d[0] * env;
        if (mode != Off) {
          const float fb = r + g, dv = 1 / (1 + g * fb);
          for (int j = 0; j < st; ++j) {
            Stage &z = f[j]; const float hi = (w - z.band * fb - z.low) * dv, nb = g * hi + z.band, nl = g * nb + z.low; z.band = g * hi + nb + 1e-20f; z.low = g * nb + nl + 1e-20f;
            switch (mode) { case Lp: w = nl; break; case Hp: w = hi; break; case Bp: w = nb; break; case Notch: w = nl + hi; break; default: w = nl - hi; }
          }
        }
        io[i] = w;
      }
    }
  }
};

/* ----------------------------------------------------------------- CRUSH --- */
struct Crush final : Fx {
  static constexpr P params[] = {{"RATE", .2f, .85f, 2}, {"BITS", .1f, .7f, 2}, {"JITTER", 0, .6f, 1}, {"DRIVE", 0, .5f, 1}, {"LOPSIDED", .2f, .8f, 1}, {"SLEW", 0, .5f, 1}, {"TONE", .5f, 1, 2}, {"GLITTER", 0, 1, 1}};
  float inc = 1, levels = 8, rez = .1f, jit = 0, drive = 1, asym = 0, slew = 1, tone = 1, gl = 0, phase = 1, held = 0, pa = 0, ha = 0, pb = 0, hb = 0, half = 0, last = 0, sl = 0, to = 0, dx = 0, dy = 0; uint32_t s = 0x9e3779b9;
  explicit Crush(Mem) {}
  static float grid(float x, float z) { x = x > 0 ? std::ceil(x / z) * z : std::floor(x / z) * z; x *= 1 - z; return std::fabs(x) < z ? 0 : x; }
  static float take(float x, float by, float &p, float &h) { p += by; float o = h; if (p > 1) { p -= 1; if (p > 1) p = 0; h = x * (1 - p); o = .5f * (o + h); } return o; }
  void set(const float *v, const Clock &) override {
    inc = 150 * std::pow(160.f, v[0]) / Rate; levels = std::exp2(.6f + 10 * v[1]); rez = std::min(.6f, 1 / levels); jit = v[2] < .15f ? 0 : .8f * v[2]; drive = decibels(24 * v[3]);
    asym = std::fabs(v[4] - .5f) < .1f ? 0 : 1.4f * (v[4] - .5f); slew = std::pow(.03f, v[5]); tone = 1 - std::exp(-2 * Pi * 600 * std::pow(30.f, v[6]) / Rate); gl = v[7];
  }
  void run(float *x, const Clock &) override {
    for (int i = 0; i < N; ++i) {
      const float in = x[i], v = in * drive * (in < 0 ? 1 - asym : 1 + asym), j = jit > 0 ? 1 + jit * (2 * unit(s) - 1) : 1; float o = 0;
      if (gl < 1) { if (phase >= 1) { phase -= std::floor(phase); held = std::floor(hold(v, -2, 2) * levels + .5f) / levels; } phase += inc * j; o = held * (1 - gl); }
      if (gl > 0) {
        const float g = sine(hold(v, -1, 1) * 1.2533141f * std::fabs(hold(v, -1, 1)) * 1.2533141f) / std::max(1e-6f, std::fabs(hold(v, -1, 1)) * 1.2533141f), h = .5f * (g + half); half = g;
        const float m = .5f * (grid(take(g, inc * j, pa, ha), rez) + grid(take(h, inc * j * 1.618034f, pb, hb), std::min(.8f, rez * 1.6f))); o += .5f * (m + last) * gl; last = m;
      }
      sl += slew * (o - sl); to += tone * (sl - to) + 1e-20f; const float h = to - dx + .997f * dy; dx = to; dy = h; x[i] = h;
    }
  }
};

/* ------------------------------------------------------------------ TEAR --- */
struct Tear final : Fx {
  static constexpr P params[] = {{"HEAT", .6f, .95f, 2}, {"SIZE", .35f, .9f, 2}, {"LAYERS", .2f, .55f, 1}, {"SMOOTH", .25f, .75f, 2}};
  static constexpr int Longest = 180, Most = 14; float *d; float pos[Most]{}, posB[Most]{}, out = 0, top = .0064f, boost = 1, f = .25f; int at[Most]{}, size = 90, layers = 4, cap = Most;
  explicit Tear(Mem m) : d(reinterpret_cast<float *>(m.p)) {}
  void ease() override { cap = 5; }
  void set(const float *v, const Clock &) override {
    top = 6.4e-8f * decibels(128 - 48 * (1 - v[0])); size = int(v[1] * (Longest - 1)) + 1; layers = std::min(cap, 1 + choice(v[2], Most)); f = std::max(.002f, v[3] * v[3]); boost = 1 + f / float(layers + 1);
    for (int &a : at) if (a >= size) a = 0;
  }
  void run(float *io, const Clock &) override {
    for (int i = 0; i < N; ++i) {
      float x = io[i] * top;
      for (int l = 0; l < layers; ++l) {
        float *q = d + l * Longest; x = hold(x * boost, -.222f, .222f); q[at[l]] = x;
        pos[l] += (posB[l] - pos[l]) * f; posB[l] += (std::fabs(x * (x * .25f - .5f)) - posB[l]) * f + 1e-20f;
        const float p = pos[l] * float(size); const int k = int(p); int a = at[l] - k, b = a - 1; if (a < 0) a += size; if (b < 0) b += size; if (b < 0) b = 0;
        x = q[a] + (q[b] - q[a]) * (p - float(k)); if (++at[l] >= size) at[l] = 0;
      }
      out = out * f + x * (1 - f) + 1e-20f; io[i] = out / top;
    }
  }
};

/* ----------------------------------------------------------------- GRIND --- */
struct Grind final : Fx {
  static constexpr P params[] = {{"NOTE", 0, 1, 2}, {"BEND", .4f, .6f, 2}, {"GRIND", .1f, .6f, 2}, {"FEEDBACK", 0, .5f, 1}};
  float *d; int in = 1; float out = 1, sw = 0, fb = 0, speed = 1, width = 168, feed = 0; bool turn = false;
  explicit Grind(Mem m) : d(reinterpret_cast<float *>(m.p)) {}
  void set(const float *v, const Clock &c) override { speed = cents(hold(float(choice(v[0], 25) - 12) + 24 * v[1] - 12 + c.volts, -48, 48)); width = std::min(9990.f, 44100 / 261.6f / cents(float(choice(v[2], 73) - 36))); feed = .96f * v[3]; }
  void run(float *x, const Clock &) override {
    const int size = int(width);
    for (int i = 0; i < N; ++i) {
      float s = x[i] + fb * feed; if (std::fabs(fb) > 1) s /= std::fabs(fb);
      d[in] = s; ++in; out += speed;
      if (out > float(in) && turn) { sw = 1; turn = false; }
      while (float(in) > width) in = int(float(in) - width);
      if (in < 0) in = 0;
      while (out > width) { out -= width; turn = true; }
      int a = int(out), b = a + 1; const float f = out - float(a); if (a > size) a = 0; if (b > size) b = 0;
      float y = d[a] + (d[b] - d[a]) * f; const float live = d[in], gap = std::fabs(y - live); if (sw > gap * 2) sw = sw * .5f + gap;
      y = live * sw + y * (1 - sw); fb = clean(y) + 1e-20f; x[i] = fb;
    }
  }
};

/* ------------------------------------------------------------------ FLIP --- */
struct Flip final : Fx {
  static constexpr P params[] = {{"LEAP", 0, .7f, 2}, {"AMOUNT", .5f, 1, 2}, {"IMPLODE", 0, 1, 1}, {"SWEEP", 0, .6f, 2}, {"SWEEP RATE", div(3), div(11), 1}};
  int left = 0; float leap = .25f, amp = 0, to = 0, fold = 0, foldTo = 0, depth = 0, beats = 1, phase = 0; uint32_t epoch = 0;
  explicit Flip(Mem) {}
  void set(const float *v, const Clock &) override { leap = v[0]; to = 1 - 2 * v[1]; foldTo = v[2] < .5f ? 0 : 1; depth = v[3] < .1f ? 0 : v[3]; beats = Beats[division(v[4])]; }
  void run(float *x, const Clock &c) override {
    if (c.epoch != epoch) { epoch = c.epoch; phase = 0; }
    phase += N / (beats * c.spb); phase -= std::floor(phase);
    const float u = hold(leap + depth * (phase < .5f ? 4 * phase - 1 : 3 - 4 * phase), 0, 1), as = (to - amp) / N * .1f, fs = (foldTo - fold) / N * .1f; const int every = int(std::pow(81.f, u) + .5f);
    left = std::min(left, every);
    for (int i = 0; i < N; ++i) {
      float y = x[i]; amp += as; fold += fs; if (--left < 0) { left = every; y *= amp; }
      if (y != 0 && fold > .001f) y += fold * ((y > 0 ? 1 - y : -1 - y) - y);
      x[i] = y;
    }
  }
};

/* --------------------------------------------------------------- MONSTER --- */
struct Monster final : Fx {
  static constexpr P params[] = {{"THRESHOLD", .25f, .6f, 1}, {"SPEED", .2f, .9f, 2}, {"LOW CUT", 0, .4f, 1}, {"HIGH CUT", .5f, 1, 1}, {"PITCH", .25f, .75f, 2}, {"RING", .2f, 1, 2}};
  float thr = .01f, glide = 0, ratio = 1, ringTo = .5f, ring = .5f, len = 100, lenTo = 100, lenNow = 100, last = 0, env = 0, r = 0, im = -1; bool first = true; Biquad hp, lp;
  static constexpr float A = .97934f, R = .99979118f;                // .01 reached in 5 ms, in 500 ms
  explicit Monster(Mem) {}
  void set(const float *v, const Clock &c) override {
    thr = decibels(-96 + 96 * v[0]); const float q = v[1] * v[1]; glide = std::exp(std::log(.9999f - q * q * .0999f / 128) * N * 1.0884f); hp.highPass(20 * std::pow(400.f, v[2]), .707f); lp.lowPass(400 * std::pow(45.f, v[3]), .707f);
    ratio = cents(48 * v[4] - 24 + c.volts); ringTo = v[5];
  }
  void run(float *x, const Clock &) override {
    lenNow = lenTo + (lenNow - lenTo) * glide; const float w = std::min(3.f, 2 * Pi / std::max(2.f, lenNow) * ratio), dr = std::cos(w), di = std::sin(w), n = 1 / std::sqrt(r * r + im * im + 1e-12f), st = (ringTo - ring) / N; r *= n; im *= n;
    for (int i = 0; i < N; ++i) {
      const float in = x[i], det = lp.run(hp.run(in + 1e-20f)), a = in; env = a > env ? A * (env - a) + a : R * (env - a) + a;
      if (last < 0 && det >= 0) { if (det > thr && len > 16) { lenTo = len > lenNow * 10 ? lenNow : len; if (first) lenNow = len; first = false; } len = 0; }
      const float z = r; r = dr * z - di * im; im = dr * im + di * z; ring += st;
      x[i] = r * (env * (1 - ring) + in * ring); len += 1; last = det;
    }
  }
};

/* ------------------------------------------------------------------ ECHO --- */
struct Echo final : Fx {
  static constexpr P params[] = {{"TIME", .55f, 1, 1}, {"SPEED 1", .3f, .7f, 2}, {"FEEDBACK 1", .1f, .8f, 2}, {"PLACE 1", .5f, 1, 0}, {"MIX 1", .5f, 1, 1}, {"SPEED 2", .1f, .8f, 2}, {"FEEDBACK 2", 0, .7f, 2}, {"PLACE 2", 0, 1, 0}, {"MIX 2", 0, 1, 1}, {"DIRT", 0, 1, 0}, {"STEPS", 0, 1, 0}};
  static void character(float *v, uint32_t &s) { if (unit(s) < .55f) v[1] = .5f; if (unit(s) < .2f) v[5] = .5f; }                          // often one head is a plain delay
  struct Head { int16_t *b; double read = 0; float speed = 1, speedTo = 1, mix = 0, mixTo = 0, feed = 0, feedTo = 0, placed = -1, last = 0; int left = 0, dur = 1; } h[2];
  int room, size = 1000, w = 0; bool dirt = false, fresh = true;
  explicit Echo(Mem m) : room(m.n / 2) { h[0].b = m.p; h[1].b = m.p + room; }
  static float speedOf(float v, bool steps, float volts) { float st = 48 * (v - .5f); if (std::fabs(st) < 1.2f) st = 0; else if (steps) { static constexpr float in[] = {-24, -19, -12, -7, -5, 0, 5, 7, 12, 19, 24}; float best = 0; for (float q : in) if (std::fabs(q - st) < std::fabs(best - st)) best = q; st = best; } return cents(hold(st + volts, -48, 36)); }
  void set(const float *v, const Clock &c) override {
    const int now = std::clamp(int(44.1f * std::pow(1100.f, v[0])), 64, room);
    if (now != size) { size = now; w %= size; for (Head &q : h) q.read = std::fmod(q.read, double(size)); }
    const float ceiling = std::min(.95f, std::pow(.001f, float(size) / Rate / 12));
    for (int k = 0; k < 2; ++k) { Head &q = h[k]; const float *p = v + 1 + 4 * k; q.speedTo = speedOf(p[0], v[10] < .7f, c.volts); q.feedTo = p[1] * ceiling * .92f; q.mixTo = p[3] * p[3]; if (p[2] != q.placed) { q.placed = p[2]; q.read = std::fmod(double(w) + double(size) - double(p[2]) * (size - 1), double(size)); } if (fresh) { q.speed = q.speedTo; q.feed = q.feedTo; q.mix = q.mixTo; } }
    dirt = v[9] > .8f; fresh = false;
  }
  void run(float *x, const Clock &) override {
    float o[N]{};
    const int w0 = w;
    for (Head &q : h) {
      const float ss = (q.speedTo - q.speed) / N * .1f, ms = (q.mixTo - q.mix) / N, fs = (q.feedTo - q.feed) / N; w = w0;
      for (int i = 0; i < N; ++i) {
        const int p = int(q.read), ago = w - p < 0 ? w - p + size : w - p; float y;
        if (dirt) y = float(q.b[p]) * Give;
        else if (ago > 2 && p > 0 && p < size - 2) y = hermite(q.b[p - 1], q.b[p], q.b[p + 1], q.b[p + 2], float(q.read - p)) * Give;
        else y = float(q.b[p]) * Give;
        if (q.left > 0) { y += (q.last - y) * float(q.left) / float(q.dur); --q.left; }
        q.b[w] = keep(x[i] + y * q.feed); o[i] += y * q.mix;
        const int nr = int(q.read + double(q.speed)), nw = w + 1; const bool cross = p < w ? nr >= nw : nr <= nw;
        if (cross && std::fabs(q.speed - 1) > 1e-4f && q.left <= 0) { q.last = y; q.dur = q.left = 42; }
        q.read += double(q.speed); while (q.read >= size) q.read -= size;
        if (++w >= size) w = 0;
        q.speed += ss; q.mix += ms; q.feed += fs;
      }
    }
    std::memcpy(x, o, sizeof o);
  }
};
