// SPDX-License-Identifier: GPL-3.0-only
// The effects that sample and reorder: CUT, SHUFFLE, STUTTER, SCRUB, SPLICE. From Amalthea (src/native, granola_mangler),
// made mono, in 16-bit memory. The originals:
//   CUT      Livecut (Remy Muller; BBCut by Nick Collins), GPL      SHUFFLE  SupaTrigga (Bram de Jong), GPL
//   STUTTER  Buffer Override, SCRUB Scrubby: Destroy FX (Sophia Poirier, Tom Murphy 7), GPL-2.0-or-later
//   SPLICE   Amalthea's MANGLER; there it plays a file, here it catches its loop from what comes in
#pragma once
#include "fx.h"

/* ------------------------------------------------------------------- CUT --- */
struct Cut final : Fx {
  static constexpr P params[] = {{"STYLE", 0, 1, 0}, {"GRID", .15f, .57f, 1}, {"PHRASE", 0, .5f, 0}, {"ROLLS", .3f, 1, 2}, {"AREA", .2f, .8f, 1},
    {"REPEATS", .1f, .6f, 2}, {"STRAIGHT", .1f, .7f, 1}, {"ACTIVITY", .2f, .9f, 2}, {"DYNAMICS", 0, .5f, 1}, {"DIRT", 0, .3f, 1}};
  struct Fill { int8_t n; struct { int8_t n; float b[6]; } s[5]; };
  static constexpr Fill fills[13] = {
    {2, {{4, {.75f, .75f, .75f, .75f}}, {1, {1}}}}, {3, {{2, {.5f, 1}}, {1, {1}}, {2, {1, .5f}}}}, {3, {{1, {.5f}}, {3, {1, 1, 1}}, {1, {.5f}}}},
    {5, {{1, {.571f}}, {2, {.571f, .571f}}, {2, {.571f, .571f}}, {1, {.571f}}, {2, {.286f, .286f}}}}, {3, {{2, {1, .5f}}, {2, {1, .5f}}, {2, {.5f, .5f}}}},
    {3, {{2, {.5f, .5f}}, {3, {.66f, .67f, .67f}}, {1, {1}}}}, {3, {{1, {.34f}}, {3, {.33f, .33f, 2.33f}}, {2, {.34f, .33f}}}},
    {4, {{1, {1.4f}}, {2, {.4f, .4f}}, {2, {.6f, .2f}}, {1, {1}}}}, {2, {{6, {.167f, .167f, .166f, 1, 1, .5f}}, {1, {1}}}},
    {2, {{3, {1.5f, .5f, 1}}, {4, {.25f, .25f, .25f, .25f}}}}, {4, {{2, {.2f, .2f}}, {2, {.4f, .4f}}, {2, {.4f, .4f}}, {1, {2}}}},
    {2, {{3, {.75f, .75f, 1}}, {6, {.25f, .25f, .25f, .25f, .25f, .25f}}}}, {5, {{2, {.5f, 1}}, {1, {.5f}}, {4, {.125f, .125f, .125f, .125f}}, {1, {1}}, {3, {.167f, .167f, .166f}}}}};
  struct Piece { int size; float amp; };
  static constexpr int Most = 256;
  Mem m; Piece cut[Most]; int cuts = 0, now = 0, in = 0, out = 0, longest = 0;
  int style = 0, sub = 8, maxPhrase = 4, maxRep = 2; float rolls = .8f, area = .5f, straight = .3f, activity = .5f, minAmp = 1, dirt = 0;
  int done = 0, total = 0, block = 0, inside = 0, last = -1, fillNo = 0, fillPos = 0; bool fill = false;
  double position = 0; uint32_t s = 0x11ec0717, epoch = 0;
  float mul = 1, inv = 1, lag = 1, count = 0, held = 0, e0 = 1, e1 = 1;
  explicit Cut(Mem q) : m(q) {}
  float amp() { return among(s, minAmp, 1); }
  void set(const float *v, const Clock &) override {
    static constexpr int subs[7] = {6, 8, 12, 16, 18, 24, 32};
    const int k = subs[choice(v[1], 7)];
    style = choice(v[0], 3);
    if (k != sub) { position = position * k / sub; last = last < 0 ? -1 : int(position); sub = k; }
    maxPhrase = 1 + choice(v[2], 8); rolls = v[3]; area = v[4]; maxRep = 1 + choice(v[5], 5); straight = v[6]; activity = v[7]; minAmp = 1 - v[8]; dirt = v[9] < .02f ? 0 : v[9];
  }
  void plain(int n, float size) { for (int i = 0; i < n; ++i) cut[i] = {int(size), amp()}; }
  int cut11(float spu) {
    const int left = total - done; int units = 1, reps = 1;
    if (float(left) / float(sub) < area && unit(s) < rolls) {         // a roll at the end of the phrase
      static constexpr int numbers[] = {1, 1, 1, 1, 2, 2, 2, 3, 4, 6, 8};
      const int mult = numbers[rnd(s) % 11]; reps = std::min(left * mult, Most); block = std::max(1, reps / mult);
      const float a = amp(), b = amp(); for (int i = 0; i < reps; ++i) cut[i] = {int(spu / float(mult)), a + (b - a) * float(i) / float(reps)};
      return reps;
    }
    units = 2 * int(among(s, 0, float(sub) / 4) + .5f) + 1; reps = whole(s, 1, maxRep);
    while (units > left) units -= 2;
    if (units < 1) units = 1;
    while (reps * units > left) { if (reps > 1) --reps; else { units = left; reps = 1; } }
    block = reps * units; plain(reps, float(units) * spu); return reps;
  }
  int warp(float spu) {
    const int left = total - done; const float q = unit(s); block = std::min(left, q < .5f ? 1 : q < .9f ? 2 : 4);
    if (unit(s) < straight) { plain(1, spu * float(block)); return 1; }
    static constexpr int reps[] = {4, 8, 16, 32}; const int n = reps[whole(s, block < sub ? 0 : 1, block < sub ? 2 : 3)];
    const float a = amp(), b = amp(), acc = .9f; const bool regular = unit(s) < .5f;
    const float t = regular ? float(block) / float(n) : float(block) * (1 - acc) / (1 - std::pow(acc, float(n)));
    float z = spu * t; for (int i = 0; i < n; ++i) { cut[i] = {int(z), a + (b - a) * float(i) / float(n)}; if (!regular) z *= acc; }
    if (!regular && unit(s) < .5f) std::reverse(cut, cut + n);
    return n;
  }
  int pusher(float spu) {
    const int left = sub - done % sub, beatpos = done * 16 / sub % 4, quaver = done * 8 / sub % 8; const float beat = spu * float(sub) / 4;
    static constexpr float weights[] = {0, .3f, 0, .5f, .7f, .8f, .9f, .6f};
    if (total - done == sub) { fill = true; fillNo = whole(s, 0, 12); fillPos = 0; }
    if (fill) {
      if (fillPos < fills[fillNo].n) {
        const auto &f = fills[fillNo].s[fillPos++]; float sum = 0; for (int i = 0; i < f.n; ++i) { cut[i] = {int(beat * f.b[i]), amp()}; sum += f.b[i]; }
        block = std::clamp(int(sum * float(sub) / 4 + .5f), 1, left); return f.n;
      }
      fill = false;
    }
    int t = beatpos == 2 ? 1 : 1 + 2 * whole(s, 0, 1);
    block = std::clamp(t * sub / 8, 1, left);
    if (unit(s) < weights[quaver] * activity) { plain(2 * t, .25f * beat); return 2 * t; }
    plain(t, .5f * beat); return t;
  }
  void dirty() { if (dirt <= 0) return; mul = std::exp2(among(s, 14 - 11 * dirt, 14 - 7 * dirt)); inv = 1 / mul; lag = std::exp2(among(s, 3.3f, 5.3f) * dirt); }
  void unitNow(int at, float spu) {
    if (last < 0) inside = block = 0;
    if (done >= total) { if (at) return; total = sub * whole(s, 1, maxPhrase); done = 0; inside = block = 0; fill = false; }
    if (inside >= block) {
      inside = 0; cuts = style == 0 ? cut11(spu) : style == 1 ? warp(spu) : pusher(spu);
      in = out = now = 0; longest = 0; for (int i = 0; i < cuts; ++i) longest = std::max(longest, cut[i].size);
      longest = std::min(longest, m.n); dirty();
    }
    ++inside; ++done;
  }
  void run(float *x, const Clock &c) override {
    if (c.epoch != epoch) { epoch = c.epoch; position = 0; last = -1; done = total = 0; }
    const float spu = c.spb * 4 / float(sub); const double step = 1. / double(spu);
    for (int i = 0; i < N; ++i, position += step) {
      const int u = int(position);
      if (position > 1e6) position -= double(sub) * double(int(position) / sub);
      if (u != last) { unitNow(u % sub, spu); last = u; }
      float y = 0;
      if (now < cuts) {
        if (in < longest) m.p[in++] = keep(x[i]);
        const Piece &p = cut[now];
        if (out < in && out < p.size) {
          y = float(m.p[out]) * Give * p.amp; const int rest = p.size - out;
          if (out < 300) y *= 1 - std::exp(float(out) * (-5.f / 88));
          if (rest < 300) y *= 1 - std::exp(float(rest) * (-5.f / 88));
        }
        if (++out >= p.size) { ++now; out = 0; dirty(); }
      }
      if (dirt > 0) { count += 1; if (count > lag) { count -= lag; if (count > lag) count = 0; held = std::floor(y * mul) * inv; } y = held; }
      x[i] = y;
    }
  }
};

/* --------------------------------------------------------------- SHUFFLE --- */
struct Shuffle final : Fx {
  static constexpr P params[] = {{"BAR", div(1), div(4), 0}, {"SLICES", .3f, .7f, 2}, {"BRAKE", .1f, .8f, 1}, {"REVERSE", 0, .5f, 2}, {"SLOW", 0, .25f, 2},
    {"REORDER", .4f, 1, 2}, {"HOLES", 0, .15f, 1}, {"REPEAT", .1f, .7f, 2}};
  static constexpr int Bits = 7, Slides = 1 << Bits, Fade = 150;
  struct Step { uint8_t offset; bool reverse, stop, silence; };
  Mem m; Step seq[Slides]{}; int at = 0, bar = 88200, prev = -1, gran = 0; uint32_t mask = 0;
  float gain = 0, speed = 0, pos = 0, coef = std::exp(std::log(.01f) / Fade), brake = 1, pr = 0, ps = 0, po = .9f, ph = 0, pp = .4f, len = 4; int slices = 2; bool first = true, dealt = false;
  uint32_t s = 0x5a9a7e11, epoch = 0;
  explicit Shuffle(Mem q) : m(q) {}
  void set(const float *v, const Clock &) override {
    len = Beats[division(v[0])]; slices = choice(v[1], 8); brake = std::exp(std::log(.01f) / (((1 - v[2]) + .01f) * Rate * 4)); pr = v[3]; ps = v[4]; po = v[5]; ph = v[6]; pp = v[7];
  }
  void deal() {
    const uint32_t k = 0xffffffffu << (Bits - slices); dealt = true;
    for (uint32_t i = 0; i < Slides; ++i) {
      Step &q = seq[i]; const uint32_t b = (i - 1) & k; q.offset = 0;
      if (unit(s) < po) q.offset = uint8_t(unit(s) < pp ? (i && b < Slides ? (seq[b].offset + (i - b)) & mask : 0) : i * (rnd(s) % Slides) / Slides);
      q.reverse = unit(s) < pr && q.offset; q.stop = unit(s) < ps; q.silence = unit(s) < ph;
    }
  }
  float between(int n, float f) const { return n >= 1 && n < m.n - 2 ? hermite(m.p[n - 1], m.p[n], m.p[n + 1], m.p[n + 2], f) * Give : n >= 0 && n < m.n ? float(m.p[n]) * Give : 0; }
  void run(float *x, const Clock &c) override {
    if (c.epoch != epoch) { epoch = c.epoch; at = 0; }
    const int newBar = std::max(Slides * 2, int(fit(len * c.spb, float(m.n - 4))));     // taken up where a bar ends, in the fade
    if (!dealt) { deal(); bar = newBar; }
    const uint32_t newMask = 0xffffffffu << (Bits - slices);
    for (int i = 0; i < N; ++i) {
      const uint32_t B = uint32_t(bar);
      m.p[at] = keep(x[i]);
      uint32_t k = uint32_t(at) * Slides / B & mask;
      if (newMask != mask && (!k || !(uint32_t(at) * Slides / B & newMask))) { mask = newMask; gran = slices; k = uint32_t(at) * Slides / B & mask; }
      const Step &q = seq[k]; const uint32_t shift = q.offset & mask;
      const uint32_t ahead = uint32_t((at + Fade) % bar) * Slides / B, f = ahead & mask; const Step &z = seq[f];
      const bool other = newMask != mask && ahead != uint32_t(at) * Slides / B && (!f || !(ahead & newMask));          // other slices from there on
      const float target = q.silence || other || (z.offset & mask) != shift || at + Fade > bar || z.reverse != q.reverse || (f != k && (q.stop || (q.reverse && shift))) ? 0.f : 1.f;
      gain = coef * gain + (1 - coef) * target + 1e-20f;
      const int diff = int(shift * B / Slides); float y;
      if (int(k) != prev) { first = true; prev = int(k); }
      if (q.reverse && shift) {
        const int size = std::max(1, bar >> gran), start = at / size * size, n = std::max(0, 2 * start + size - at - diff);
        if (!q.stop) y = n < m.n ? float(m.p[n]) * Give : 0;
        else { if (first) { pos = float(n); speed = 1; first = false; } speed *= brake; pos = std::max(0.f, pos - speed); y = between(int(pos), pos - float(int(pos))); }
      } else if (!q.stop || !shift) y = float(m.p[std::max(0, at - diff)]) * Give;
      else { if (first) { pos = float(std::max(0, at - diff)); speed = 1; first = false; } speed *= brake; pos += speed; y = between(int(pos), pos - float(int(pos))); }
      x[i] = y * gain;
      if (++at >= bar) { deal(); at = 0; bar = newBar; }
    }
  }
};

/* --------------------------------------------------------------- STUTTER --- */
struct Stutter final : Fx {
  static constexpr P params[] = {{"DIVIDE", .13f, .5f, 2}, {"BUFFER", div(2), div(11), 1}, {"INTERRUPT", 0, 1, 0}, {"SMOOTH", .03f, .25f, 1}, {"WOBBLE RATE", div(0), div(10), 1},
    {"WOBBLE", 0, .7f, 2}, {"WOBBLE SHAPE", 0, 1, 0}, {"DRIFT RATE", div(0), div(10), 0}, {"DRIFT", 0, .5f, 1}, {"DRIFT SHAPE", 0, 1, 0}, {"LENGTH", .4f, 1, 2}, {"DECAY", .3f, .75f, 1}};
  struct Lfo {
    float depth = 0, pos = 0, a = 0, b = 0; int shape = 0;
    void move(float steps, uint32_t &s) { pos += steps; if (pos >= 1) { pos -= std::floor(pos); a = b; b = unit(s); } }
    float value() const {                                            // 1 - depth .. 1 + depth
      const float t = pos < .5f ? pos * 2 : 2 - pos * 2; float v;
      switch (shape) { case 0: v = .5f + .5f * std::sin((pos - .25f) * 2 * Pi); break; case 1: v = t; break; case 2: v = pos < .5f; break; case 3: v = pos; break; case 4: v = 1 - pos; break; case 5: v = t * t; break; case 6: v = b; break; default: v = a + (b - a) * pos; }
      return 1 + depth * (2 * v - 1);
    }
  };
  Mem m; float divisor = 4, smooth = .09f, decay = 0, portion = 1, beats = 1, divBeats = 1, bufBeats = 1; bool interrupt = true;
  int forced = 1, w = 1, mini = 1, audible = 1, prevMini = 0, r = 1, inLen = 0, inLeft = 0, outLen = 0, outLeft = 0; float g = 1, gPrev = 0;
  Lfo dl, bl; uint32_t s = 0x0b0e1f01, epoch = 0;
  explicit Stutter(Mem q) : m(q) {}
  void set(const float *v, const Clock &) override {
    divisor = std::exp2(8 * v[0]); beats = Beats[division(v[1])]; interrupt = v[2] >= .3f; smooth = std::max(.01f, v[3]); divBeats = Beats[division(v[4])]; dl.depth = v[5] * .95f; dl.shape = choice(v[6], 8);
    bufBeats = Beats[division(v[7])]; bl.depth = v[8] * .9f; bl.shape = choice(v[9], 8); portion = std::max(.05f, v[10]); decay = 2 * v[11] - 1;
  }
  void next(const Clock &c) {
    r = 0; const bool cutShort = audible < mini; prevMini = mini; const bool anew = w >= forced;
    dl.move(float(prevMini) / (divBeats * c.spb), s); bl.move(float(prevMini) / (bufBeats * c.spb), s);
    if (anew) { w = 0; forced = std::clamp(int(fit(beats * c.spb * (2 - bl.value()), float(m.n))), 64, m.n); }
    float d = divisor; if (d >= 2) d = std::max(2.f, d * dl.value()); else d = 1;
    if (anew) mini = int(float(forced) / d);
    else { if (interrupt) mini = int(float(forced) / d); const int left = forced - w; if (mini * 2 >= left) mini = left; }
    mini = std::max(mini, 16); audible = std::max(1, int(float(mini) * portion));
    gPrev = g; const float p = float(w) / float(forced), t = decay < 0 ? p : 1 - p, a = std::fabs(decay); g = 1 - a + a * t; g *= g;
    const bool carry = !cutShort && prevMini + int(smooth * float(mini)) < m.n;   // the old piece sounds on under the new one
    inLen = inLeft = std::min(int(smooth * float(mini)), audible); outLen = outLeft = carry ? inLen : 0;
  }
  void run(float *x, const Clock &c) override {
    if (c.epoch != epoch) { epoch = c.epoch; w = forced; r = mini; }
    for (int i = 0; i < N; ++i) {
      if (r >= mini) next(c);
      if (w < m.n) m.p[w] = keep(x[i]);
      if (r == audible && audible < mini) { outLen = outLeft = std::min(int(smooth * float(mini)) + 8, mini - audible); }
      const bool on = r < audible; float y = on || outLeft > 0 ? float(m.p[std::min(r, m.n - 1)]) * Give * g : 0;
      if (inLeft > 0) { y *= std::sin(Pi / 2 * float(inLen - inLeft + 1) / float(inLen + 1)); --inLeft; }
      if (outLeft > 0) {
        const float q = std::cos(Pi / 2 * float(outLen - outLeft + 1) / float(outLen + 1)); --outLeft;
        if (on) y += float(m.p[std::min(r + prevMini, m.n - 1)]) * Give * gPrev * q; else y *= q;
      }
      x[i] = y; ++r; ++w;
    }
  }
};

/* ----------------------------------------------------------------- SCRUB --- */
struct Scrub final : Fx {
  static constexpr P params[] = {{"RANGE", .35f, .85f, 2}, {"RATE", div(5), div(12), 2}, {"RATE SPREAD", 0, .5f, 1}, {"MOVE", .2f, 1, 2}, {"MOVE SPREAD", 0, .8f, 1},
    {"HAND", 0, 1, 0}, {"IN KEY", 0, 1, 0}, {"SCALE", 0, 1, 0}};
  Mem m; int w = 0, move = 0, seek = 0; double pos = 0; float step = 1, port = 1; Biquad hp; uint32_t s = 0x5c2bb1e5, epoch = 0;
  float range = .3f, dur = 1, durMin = 1; int rate = 7, rateMin = 7, scale = 0; bool dj = false, key = false;
  explicit Scrub(Mem q) : m(q) { hp.highPass(39, .7071f); }
  void set(const float *v, const Clock &) override {
    range = .0003f * std::pow(20000.f, v[0]); rate = division(v[1]); rateMin = std::max(2, rate - int(v[2] * 8)); dur = .03f + .97f * v[3]; durMin = dur * (1 - v[4] * .97f);
    dj = v[5] > .5f; key = v[6] > .6f; scale = choice(v[7], 10);
  }
  float inKey(float st) const {
    static constexpr uint16_t masks[10] = {0x001, 0x081, 0x091, 0x089, 0x0a1, 0x295, 0xab5, 0x5ad, 0x555, 0xfff};
    int n = int(std::floor(12 * std::log2(std::max(std::fabs(st), .001f)) + .1f)); while (!(masks[scale] >> (((n % 12) + 12) % 12) & 1)) --n;
    return std::copysign(cents(float(n)), st);
  }
  static float speedFor(float a, float n, float k) {                 // from speed a, evenly quicker for n steps, over k samples
    const float x = n * a / k; float l = x <= 500 ? .665f * (1 + .0195f * std::log(x + 1)) * std::log(x + 1) + .04f : std::log(x - 4) - (1 - 1 / std::log(x)) * std::log(std::log(x));
    float b = k * l / n; if (!(b > 0 && b < 1e6f)) b = 1; return b < 1 ? std::pow(b, .63f) : b;
  }
  void target(const Clock &c) {
    const float cycle = Beats[whole(s, rateMin, rate)] * c.spb; seek = std::max(64, int(cycle)); move = std::max(16, int(cycle * among(s, durMin, dur)));
    const int reach = std::min(int(range * Rate), m.n - 4096); int to = w - whole(s, 8, std::max(9, reach)), from = int(pos); if (from >= w) from -= m.n;
    int dist = to - from; if (!dist) dist = 1; float st = float(dist) / float(move);
    if (key && !dj) st = inKey(st);
    port = 1;
    if (dj) { const float old = std::max(std::fabs(step), .001f), b = speedFor(old, float(move), std::fabs(float(dist))); port = std::exp(std::log(b / old) / float(move)); st = std::copysign(old, st); }
    step = hold(st, -64, 64);
  }
  void run(float *x, const Clock &c) override {
    if (c.epoch != epoch) { epoch = c.epoch; seek = 0; }
    for (int i = 0; i < N; ++i) {
      m.p[w] = keep(x[i]); const int p = int(pos); 
      int gap = std::abs(p - w); gap = std::min(gap, m.n - gap);     // the newest sound meets the oldest here: pass it quietly
      const float near = 8 + 48 * std::min(std::fabs(step), 8.f), duck = float(gap) < near ? float(gap) / near : 1;
      x[i] = hp.run(around(m.p, m.n, float(pos - p), p) * duck + 1e-20f);
      if (++w == m.n) w = 0;
      --seek; --move;
      if (seek < 0) target(c);
      if (move >= 0) { step = hold(step * port, -64, 64); pos += double(step); if (pos >= m.n) pos -= m.n; if (pos < 0) pos += m.n; if (!(pos >= 0 && pos < m.n)) pos = 0; }
    }
  }
};

/* ---------------------------------------------------------------- SPLICE --- */
struct Splice final : Fx {
  static constexpr P params[] = {{"LOOP", div(4), div(10), 1}, {"PIECES", .2f, .95f, 2}, {"GLITCH", .1f, .8f, 2}, {"WAY", 0, 1, 0}, {"HOLD", 0, .7f, 1}, {"PITCH", .5f, .5f, 2}, {"VOICE", 0, .8f, 1}, {"INTERVAL", 0, 1, 0}, {"ORDER", 0, 1, 1}};
  static constexpr int MaxPieces = 16, Fade = 132;
  struct Voice { int step = 0, pass = 0, dir = 1, reps = 1, rep = 0; bool drop = false; float base = 0, span = 64, into = 0, ratio = 1, factor = 1, fade = 0, old = 0, oldStep = 0, last = -1, lastStep = 0, gain = 0; const int16_t *from = nullptr, *oldFrom = nullptr; int size = 0, oldSize = 0; uint32_t s = 1; };
  Mem half; int16_t *play, *rec; int len = 0, got = 0, want = 0, wait = 0, passes = 0, pieces = 4, newPieces = 4, way = 0, keepFor = 2; int8_t order[MaxPieces]{};
  float beats = 1, glitch = .3f, semis = 0, second = 0, interval = 1, leave = 1; uint32_t deal = 1, dealt = 0, epoch = 0; Voice v[2];
  explicit Splice(Mem q) : half{q.p, q.n / 2} { play = q.p; rec = q.p + half.n; v[0].s = 0x7e57ab1e; v[1].s = 0x3ad8025f; }
  void set(const float *x, const Clock &c) override {
    static constexpr int counts[8] = {1, 2, 3, 4, 6, 8, 12, 16}; static constexpr float ivs[6] = {12, 7, -12, 5, 19, -5};
    beats = Beats[division(x[0])]; newPieces = counts[choice(x[1], 8)]; glitch = x[2]; way = choice(x[3], 4); keepFor = 1 + int(x[4] * x[4] * 16);
    semis = std::floor((x[5] - .5f) * 48 + .5f) + c.volts; second = x[6] < .25f ? 0 : x[6]; interval = cents(ivs[choice(x[7], 6)]); deal = 1 + uint32_t(x[8] * 24);
  }
  void shuffle() {
    pieces = std::max(1, std::min(newPieces, len / 512)); uint32_t s = deal * 2654435761u ^ uint32_t(pieces); dealt = deal; for (int i = 0; i < pieces; ++i) order[i] = int8_t(i);
    for (int i = pieces - 1; i > 0; --i) std::swap(order[i], order[rnd(s) % uint32_t(i + 1)]);
  }
  void begin(Voice &q, bool lead) {
    if (q.step >= pieces) { q.step = 0; ++q.pass; if (lead) ++passes; }
    if (lead && want && got >= want && (passes >= keepFor || !len)) {   // the newest loop takes over
      std::swap(play, rec); len = want; want = 0; got = 0; wait = 2 * Fade; passes = 0; q.step = 0; shuffle(); v[1].step %= pieces;
    } else if (lead && !q.step && (newPieces != pieces || deal != dealt)) { shuffle(); v[1].step %= pieces; }
    if (!len) return;
    const int n = pieces; bool back = way == 1 || (way == 2 && q.pass % 2); int slot = back ? n - 1 - q.step % n : q.step % n;
    if (way == 3) { slot = whole(q.s, 0, n - 1); back = unit(q.s) < .4f; }
    q.dir = back ? -1 : 1; q.factor = 1; q.reps = 1; q.drop = false; const float length = float(len) / float(n);
    auto most = [&](int r) { return std::max(1, std::min(r, int(length / 700))); };
    for (int k = 0; k < 2; ++k) {
      if (unit(q.s) >= (k ? glitch * glitch * .6f : glitch * .85f)) break;
      const float what = unit(q.s);
      if (what < .3f) { static constexpr int r[] = {2, 2, 3, 4, 4, 6, 8, 16}; q.reps = most(r[rnd(q.s) % 8]); }
      else if (what < .5f) q.dir = -q.dir;
      else if (what < .64f) q.reps = most(48);
      else if (what < .8f) { static constexpr float r[] = {2, 2, .5f, 1.4983f, .7492f}; q.factor = r[rnd(q.s) % 5]; }
      else if (what < .92f) q.drop = true;
      else slot = whole(q.s, 0, n - 1);
    }
    q.span = length / float(q.reps); q.base = float(order[slot]) * length; q.rep = 0; q.into = 0;             // (run() sees that the loop is another, and fades from the old one)
  }
  static float read(const int16_t *d, int size, float p) {           // past an end it turns back, so that a fade there has something smooth to fade
    const float end = float(size - 1); for (int k = 0; k < 4 && (p < 0 || p > end); ++k) p = p < 0 ? -p : 2 * end - p;
    p = hold(p, 0, end); const int i = int(p); auto at = [&](int n) { return d[std::clamp(n, 0, size - 1)]; };
    return hermite(at(i - 1), at(i), at(i + 1), at(i + 2), p - float(i)) * Give;
  }
  void run(float *x, const Clock &c) override {
    if (c.epoch != epoch) { epoch = c.epoch; if (got < want) got = 0; }
    float in[N]; std::memcpy(in, x, sizeof in);
    for (int i = 0; i < N; ++i) {
      if (!want) want = std::max(1024, int(fit(beats * c.spb, float(half.n))));
      if (wait) --wait; else if (got < want) rec[got++] = keep(in[i]);
    }
    if (!len) { if (got < want) return; begin(v[0], true); begin(v[1], false); }
    for (int i = 0; i < N; ++i) { x[i] *= leave; leave = std::max(0.f, leave - 1.f / Fade); }     // until the first loop is caught: the plain sound
    const float base = cents(hold(semis, -36, 36));
    for (int k = 0; k < 2; ++k) {
      Voice &q = v[k]; const float level = k ? second : 1.f;
      if (k && level <= 0 && q.gain <= 0) continue;
      for (int i = 0; i < N; ++i) {
        q.ratio = hold(base * q.factor * (k ? interval : 1), .125f, 8);
        const float p = q.dir > 0 ? q.base + q.into : q.base + q.span - q.into, st = float(q.dir) * q.ratio;
        if (q.last >= 0 && (std::fabs(p - q.last - q.lastStep) > 1.5f || st != q.lastStep || q.from != play)) { q.old = q.last; q.oldStep = q.lastStep; q.oldFrom = q.from; q.oldSize = q.size; q.fade = 1; }
        q.from = play; q.size = len; float y = read(play, len, p);
        if (q.fade > 0 && q.oldFrom) { q.old += q.oldStep; y += (read(q.oldFrom, q.oldSize, q.old) - y) * q.fade; q.fade -= 1.f / Fade; }
        q.gain += hold((q.drop ? 0 : level) - q.gain, -1.f / Fade, 1.f / Fade); x[i] += y * q.gain; q.last = std::max(0.f, p); q.lastStep = st;
        q.into += q.ratio;
        if (q.into >= q.span) { q.into -= q.span; if (++q.rep >= q.reps) { ++q.step; begin(q, k == 0); } if (q.into >= q.span) q.into = 0; }
      }
    }
    if (second > 0) for (int i = 0; i < N; ++i) x[i] *= .8f;
  }
};
