// SPDX-License-Identifier: MIT
// What the effects share: one channel at 44.1 kHz, 32 samples at a time, parameters 0 .. 1, a piece of sound memory
// each. Nothing here knows about the chip, and nothing takes memory by itself.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>
constexpr int N = 32;
constexpr float Rate = 44100, Pi = 3.14159265f;

inline uint32_t rnd(uint32_t &s) { if (!s) s = 0x9e3779b9u; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
inline float unit(uint32_t &s) { return float(rnd(s) >> 8) * (1.f / 16777216.f); }
inline float among(uint32_t &s, float lo, float hi) { return lo + (hi - lo) * unit(s); }
inline int whole(uint32_t &s, int lo, int hi) { return hi <= lo ? lo : lo + int(rnd(s) % uint32_t(hi - lo + 1)); }
inline float hold(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }       // (a NaN comes out as itself)
inline float clean(float x) { return x > -4.f && x < 4.f ? x : x >= 4.f ? 4.f : x <= -4.f ? -4.f : 0.f; }
inline int choice(float v, int n) { return std::clamp(int(v * float(n)), 0, n - 1); }
inline float decibels(float d) { return std::exp2(d * .16609640f); }
inline float cents(float semis) { return std::exp2(semis * (1.f / 12)); }

// Sound is kept in 16 bits, with room for twice full scale. Towards zero, so that what goes round dies away.
struct Mem { int16_t *p; int n; };
constexpr float Keep = 16384.f, Give = 1.f / 16384.f;
inline int16_t keep(float x) { return int16_t(hold(x, -1.99f, 1.99f) * Keep); }

inline float hermite(float m1, float p0, float p1, float p2, float f) {
  const float c = (p1 - m1) * .5f, v = p0 - p1, w = c + v, a = w + v + (p2 - p0) * .5f, b = w + a;
  return (((a * f) - b) * f + c) * f + p0;
}
inline float around(const int16_t *d, int size, float f, int i) {     // between i and i + 1, round the end
  const int m = i ? i - 1 : size - 1, j = i + 1 < size ? i + 1 : 0, k = j + 1 < size ? j + 1 : 0;
  return hermite(d[m], d[i], d[j], d[k], f) * Give;
}
struct Biquad {                                                      // transposed direct form II
  float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
  float run(float x) { const float y = b0 * x + s1; s1 = b1 * x - a1 * y + s2; s2 = b2 * x - a2 * y; return y; }
  void lowPass(float hz, float q) { const float n = 1 / std::tan(Pi * hz / Rate), n2 = n * n, c = 1 / (1 + n / q + n2); b0 = b2 = c; b1 = 2 * c; a1 = 2 * c * (1 - n2); a2 = c * (1 - n / q + n2); }
  void highPass(float hz, float q) { const float n = std::tan(Pi * hz / Rate), n2 = n * n, c = 1 / (1 + n / q + n2); b0 = b2 = c; b1 = -2 * c; a1 = 2 * c * (n2 - 1); a2 = c * (1 - n / q + n2); }
  void peak(float hz, float q, float db) {
    const float A = decibels(db * .5f), w = 2 * Pi * hz / Rate, al = std::sin(w) / (2 * q), c = -2 * std::cos(w), i = 1 / (1 + al / A);
    b0 = (1 + al * A) * i; b1 = a1 = c * i; b2 = (1 - al * A) * i; a2 = (1 - al / A) * i;
  }
};

// The recipe's tempo, or the clock at TRIG. epoch changes on a downbeat to fall in with.
struct Clock { float spb = 22050; uint32_t epoch = 0; float volts = 0; };        // samples a beat; V/OCT in semitones
constexpr float Beats[16] = {16, 8, 4, 3, 2, 1.5f, 4 / 3.f, 1, .75f, 2 / 3.f, .5f, 1 / 3.f, .25f, 1 / 6.f, .125f, .0625f};
constexpr float div(int i) { return float(i) / 15.f; }                // the value of a division
inline int division(float v) { return std::clamp(int(v * 15 + .5f), 0, 15); }
inline float fit(float samples, float room) { while (samples > room) samples *= .5f; return samples; }

// A parameter: drawn between lo and hi; a knob may take it anywhere. knob: 0 never, 1 now and then, 2 what one wants to turn.
struct P { const char *name; float lo, hi; uint8_t knob; };
constexpr int MaxP = 12;
struct Fx {
  virtual void set(const float *v, const Clock &c) = 0;
  virtual void run(float *x, const Clock &c) = 0;                    // N samples, in place, wet only
  virtual void ease() {}                                             // too much for the processor: do with less
protected:
  ~Fx() = default;
};
struct Kind {
  const char *name;
  const P *p; int n;
  bool level, gate;                                                  // evened out in loudness; the hiss of an open jack kept out
  Fx *(*make)(void *at, Mem m);
  void (*draw)(float *v, uint32_t &s);                               // a character on top of the plain draw, or null
};
