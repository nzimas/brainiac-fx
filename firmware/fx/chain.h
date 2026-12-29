// SPDX-License-Identifier: MIT
// The chain: up to four effects, their recipe, what the four knobs move, and the master reverb after them.
// The effects are joined as in Amalthea's LIFEBLOOD: any order, side by side, split and merged again, never back in a circle.
// add(), redraw() and rewire() belong to the main program, and only while `held` is set: until then the audio interrupt fades the
// chain out to the plain sound, afterwards it fades it in again.
#pragma once
#include "chop.h"
#include "wreck.h"
#include "reverb.h"
constexpr int Slots = 4, In = 0, Out = Slots + 1, Points = Slots + 2,          // points of the net: In, 1 .. 4 the effects, Out
   Knobs = 4, MaxDest = 5, Kinds = 13;
enum { FREQ, HARM, TIMB, MORP };

template <class T> Fx *make(void *at, Mem m) { return ::new (at) T(m); }
template <class T> constexpr int count() { return int(sizeof T::params / sizeof(P)); }
#define FX(NAME, T, lev, gate, draw) {NAME, T::params, count<T>(), lev, gate, make<T>, draw}
constexpr Kind kinds[Kinds] = {
  FX("CUT", Cut, false, false, nullptr), FX("SHUFFLE", Shuffle, false, false, nullptr), FX("STUTTER", Stutter, false, false, nullptr),
  FX("SCRUB", Scrub, false, false, nullptr), FX("SPLICE", Splice, false, false, nullptr),
  FX("DIST", Dist, true, true, Dist::character), FX("BENT", Bent, true, true, Bent::character), FX("CRUSH", Crush, true, false, nullptr),
  FX("TEAR", Tear, true, true, nullptr), FX("GRIND", Grind, true, false, nullptr), FX("FLIP", Flip, true, true, nullptr),
  FX("MONSTER", Monster, true, false, nullptr), FX("ECHO", Echo, false, false, Echo::character)};
#undef FX
constexpr size_t biggest() { size_t n = 0; for (size_t s : {sizeof(Cut), sizeof(Shuffle), sizeof(Stutter), sizeof(Scrub), sizeof(Splice), sizeof(Dist), sizeof(Bent), sizeof(Crush), sizeof(Tear), sizeof(Grind), sizeof(Flip), sizeof(Monster), sizeof(Echo)}) n = std::max(n, s); return n; }

struct Slot {
  alignas(8) unsigned char room[biggest()];
  Fx *fx; int kind;
  float base[MaxP], now[MaxP], sent[MaxP], mix, mixNow;              // drawn; with the knobs; as the effect last heard it. mix: the balance, only ever set by hand
  float voltsSent; uint32_t cost;                                    // cost: processor clocks a block
  float inPow, outPow, trim, trimNow, gate, gateEnv, level;          // level: for the screen
  float even, wantPow, havePow;                                      // dry and effect together: as loud as each alone
};
struct Dest { uint8_t slot, param; float depth; };

struct Chain {
  Slot slot[Slots]; Mem mem[Slots]; int used;
  uint8_t from[Points], flow[Slots];                                 // from: what feeds a point, a bit each. flow: the slots, each after what feeds it
  float meanPow[Points], sumPow[Points], join[Points];               // where several meet: as loud as they are one by one
  Dest dest[Knobs][MaxDest]; int dests[Knobs];
  float knob[Knobs], cv[Knobs], wet;                                 // knob: 0 .. 1, cv: added; wet: the LEVEL jack
  Clock clock; uint32_t seed; uint8_t turn;
  volatile bool want, held; volatile int skip; float amp;            // skip: slots left out, too heavy (a bit each)
  // the reverb
  Reverb rev; float rv[4], mixNow, sizeNow, ring; bool ringing;      // MIX, DECAY, DAMP, SIZE: 0 .. 1

  void init(int16_t *const *sound, int n, float *reverbMem, uint32_t s) {
    for (int i = 0; i < Slots; ++i) mem[i] = {sound[i], n};
    used = 0; unwire(); seed = s | 1; clock = Clock{}; skip = 0; wet = 1; for (int k = 0; k < Knobs; ++k) { knob[k] = .5f; cv[k] = 0; dests[k] = 0; }
    rev = Reverb{}; rev.init(reverbMem); rv[0] = 0; rv[1] = .35f; rv[2] = .3f; rv[3] = .5f; mixNow = 0; sizeNow = rv[3]; ring = 0; ringing = false; stale = false; want = false; held = false; amp = 0; tempo();
  }
  void tempo() { clock.spb = Rate * 60 / among(seed, 75, 165); }

  /* ------------------------------------------------------ the net (held) --- */
  static int many(uint32_t bits) { int n = 0; for (; bits; bits &= bits - 1) ++n; return n; }
  void unwire() { for (uint8_t &f : from) f = 0; from[Out] = 1 << In; joints(); }
  void joints() { for (int v = 0; v < Points; ++v) { meanPow[v] = sumPow[v] = 0; join[v] = from[v] ? std::pow(float(many(from[v])), -.75f) : 1; } }
  bool rewire() {                                                    // RIGHT held: other connections, the same effects
    if (used < 2) return false;
    uint8_t old[Points]; std::copy(from, from + Points, old);
    do {
      for (int i = used - 1; i > 0; --i) std::swap(flow[i], flow[rnd(seed) % uint32_t(i + 1)]);
      for (uint8_t &f : from) f = 0;
      int placed[Slots + 1] = {In}, m = 1; uint32_t feeds = 0;
      for (int i = 0; i < used; ++i) {
        const int v = 1 + flow[i]; from[v] = uint8_t(1 << placed[rnd(seed) % uint32_t(m)]);
        if (i && unit(seed) < .35f) from[v] = uint8_t(from[v] | 1 << placed[rnd(seed) % uint32_t(m)]);                    // merged again now and then
        feeds |= from[v]; placed[m++] = v;
      }
      for (int i = 0; i < used; ++i) if (!(feeds >> (1 + flow[i]) & 1)) from[Out] = uint8_t(from[Out] | 1 << (1 + flow[i]));      // loose ends are heard
    } while (std::equal(old, old + Points, from));
    joints(); return true;
  }

  /* ------------------------------------------------ the recipe (held) --- */
  void drawSlot(Slot &q) {
    const Kind &k = kinds[q.kind];
    for (int i = 0; i < k.n; ++i) q.base[i] = among(seed, k.p[i].lo, k.p[i].hi);
    if (k.draw) k.draw(q.base, seed);
    if (q.kind == 4) { static constexpr float st[] = {0, 0, 0, -12, 12, -5, 7, -24}; q.base[5] = .5f + st[rnd(seed) & 7] / 48; }   // SPLICE's pitch
    std::copy(q.base, q.base + MaxP, q.now); for (float &x : q.sent) x = -9;
    q.trim = q.trimNow = 1; q.inPow = q.outPow = 0; q.gate = 0; q.gateEnv = 0; q.cost = 0;
  }
  bool taken(int s, int p) const { for (int k = 0; k < Knobs; ++k) for (int i = 0; i < dests[k]; ++i) if (dest[k][i].slot == s && dest[k][i].param == p) return true; return false; }
  bool target(int k, int s, int least) {                             // one more thing for knob k to move, in slot s
    if (dests[k] >= MaxDest) return false;
    const Kind &q = kinds[slot[s].kind]; int can[MaxP], n = 0;
    for (int i = 0; i < q.n; ++i) if (q.p[i].knob >= least && !taken(s, i)) can[n++] = i;
    if (!n) return false;
    const float depth = among(seed, .3f, .75f) * (unit(seed) < .3f ? -1.f : 1.f);
    dest[k][dests[k]++] = {uint8_t(s), uint8_t(can[rnd(seed) % uint32_t(n)]), depth}; return true;
  }
  void deal(int k0) {                                                // from slot k0 on: every knob gets something, none more than five
    int order[Knobs] = {0, 1, 2, 3}; for (int i = 3; i > 0; --i) std::swap(order[i], order[rnd(seed) % uint32_t(i + 1)]);
    for (int i = 0; i < Knobs; ++i) { const int k = order[i], s = k0 + i % (used - k0); if (!dests[k] || i < 2) { if (!target(k, s, 2)) target(k, s, 1); } }
    for (int i = 0; i < Knobs; ++i) for (int extra = whole(seed, 0, k0 ? 1 : MaxDest - 1), t = 0; t < extra; ++t) target(order[i], whole(seed, k0, used - 1), unit(seed) < .6f ? 2 : 1);
  }
  int add() {                                                        // one more; after four, none: an empty canvas (-1)
    if (!used || used == Slots) for (int &d : dests) d = 0;
    if (used == Slots) { used = 0; skip = 0; unwire(); tempo(); return -1; }
    int k; bool there; do { k = whole(seed, 0, Kinds - 1); there = false; for (int i = 0; i < used; ++i) there |= slot[i].kind == k; } while (there);
    return put(k);
  }
  int put(int k) {
    Slot &q = slot[used]; q.kind = k; q.mix = .5f; q.level = 0; q.even = 1; q.wantPow = q.havePow = 0; flow[used] = uint8_t(used); from[1 + used] = from[Out]; from[Out] = uint8_t(1 << (1 + used)); joints();     // after all that was heard
    std::memset(mem[used].p, 0, size_t(mem[used].n) * 2); q.fx = kinds[k].make(q.room, mem[used]); drawSlot(q); ++used; deal(used - 1); skip = 0; settle(); return k;
  }
  void redraw() { tempo(); for (int &d : dests) d = 0; for (int i = 0; i < used; ++i) drawSlot(slot[i]); if (used) deal(0); skip = 0; settle(); }   // RIGHT
  void settle() { for (int i = 0; i < used; ++i) { aim(i); Slot &q = slot[i]; std::copy(q.now, q.now + MaxP, q.sent); q.fx->set(q.now, clock); q.voltsSent = clock.volts; q.mixNow = q.mix; } }

  /* ----------------------------------------------- the audio interrupt --- */
  void aim(int s) {
    Slot &q = slot[s]; float t[MaxP]; std::copy(q.base, q.base + MaxP, t);
    for (int k = 0; k < Knobs; ++k) for (int i = 0; i < dests[k]; ++i) if (dest[k][i].slot == s) t[dest[k][i].param] += dest[k][i].depth * (2 * knob[k] - 1 + cv[k]);
    for (int i = 0; i < kinds[q.kind].n; ++i) q.now[i] = hold(t[i], 0, 1);
  }
  void steer() {                                                     // one effect a block hears where the knobs are
    if (!used) return;
    const int s = turn = uint8_t((turn + 1) % used); Slot &q = slot[s]; aim(s); bool news = std::fabs(clock.volts - q.voltsSent) > .02f;
    for (int i = 0; i < kinds[q.kind].n; ++i) { const float d = q.now[i] - q.sent[i]; if (std::fabs(d) > .002f) { q.sent[i] += std::fabs(d) > .01f ? d * .4f : d; news = true; } }
    if (news) { q.voltsSent = clock.volts; q.fx->set(q.sent, clock); }
  }
  // (mix 0: exactly the plain sound; 1: exactly the effect)
  void through(Slot &q, float *x) {
    const Kind &k = kinds[q.kind]; float y[N], in = 0, out = 0;
    std::copy(x, x + N, y);
    if (k.gate) for (float &v : y) {                                 // 100 dB of drive would make a storm of an open jack's hiss
      const float a = std::fabs(v); q.gateEnv = a > q.gateEnv ? a : q.gateEnv * .9995f; q.gate += ((q.gateEnv > .004f ? 1.f : 0.f) - q.gate) * (q.gateEnv > .004f ? .02f : .001f); if (q.gate < 1e-4f) q.gate = 0; v *= q.gate;
    }
    for (float v : y) in += v * v;
    q.fx->run(y, clock);
    for (float &v : y) { v = clean(v); out += v * v; }
    if (k.level) {                                                   // as loud as it went in: slowly, and not while nothing comes
      in /= N; out /= N;
      if (in > 1e-5f) { q.inPow += (in - q.inPow) * .002f; q.outPow += (out - q.outPow) * .002f; if (out * q.trim * q.trim > 6 * in + 1e-4f) q.outPow += (out - q.outPow) * .02f; }
      if (q.outPow > 1e-9f) q.trim = hold(std::sqrt((q.inPow + 1e-7f) / (q.outPow + 1e-7f)), .02f, 3);
    }
    const float t0 = q.trimNow, dt = (q.trim - t0) / N, m0 = q.mixNow, m1 = std::fabs(q.mix - m0) < .002f ? q.mix : m0 + (q.mix - m0) * .15f; q.trimNow = q.trim; q.mixNow = m1;
    const float w0 = std::sin(m0 * Pi / 2), w1 = std::sin(m1 * Pi / 2), d0 = std::cos(m0 * Pi / 2), d1 = std::cos(m1 * Pi / 2);
    float px = 0, py = 0, pz = 0; const bool both = m1 > 0 && m1 < 1;
    for (int i = 0; i < N; ++i) { const float t = float(i) / N, a = x[i], b = y[i] * (t0 + dt * float(i)); x[i] = a * (d0 + (d1 - d0) * t) + b * (w0 + (w1 - w0) * t); px += a * a; py += b * b; pz += x[i] * x[i]; }
    // two that are alike add up to more than two that are not: slowly made good, or four at 50 % would pile up
    q.wantPow += ((d1 * d1 * px + w1 * w1 * py) / N - q.wantPow) * .005f; q.havePow += (pz / N - q.havePow) * .005f;
    const float e0 = q.even, to = !both ? 1.f : q.havePow > 1e-7f ? hold(std::sqrt(q.wantPow / q.havePow), .7f, 1.5f) : e0, e1 = std::fabs(to - e0) < 1e-4f ? to : e0 + (to - e0) * .1f; q.even = e1;
    if (e0 != 1 || e1 != 1) for (int i = 0; i < N; ++i) x[i] *= e0 + (e1 - e0) * float(i) / N;
    float top = 0; for (int i = 0; i < N; ++i) top = std::max(top, std::fabs(x[i])); q.level = std::max(top, q.level * .985f);
  }
  void gather(int v, const float (*p)[N], float *x) {
    const uint32_t f = from[v]; const int n = many(f);
    if (n == 1) { int u = 0; while (!(f >> u & 1)) ++u; std::copy(p[u], p[u] + N, x); return; }
    float each = 0, all = 0; std::fill(x, x + N, 0.f);
    for (int u = 0; u < Points; ++u) if (f >> u & 1) for (int i = 0; i < N; ++i) { x[i] += p[u][i]; each += p[u][i] * p[u][i]; }
    for (int i = 0; i < N; ++i) all += x[i] * x[i];
    meanPow[v] += (each / float(n) - meanPow[v]) * .01f; sumPow[v] += (all - sumPow[v]) * .01f;
    const float to = sumPow[v] > 1e-6f ? hold(std::sqrt(meanPow[v] / sumPow[v]), 1 / float(n), 1) : join[v], j0 = join[v], dj = (to - j0) * .1f / N; join[v] += (to - j0) * .1f;
    for (int i = 0; i < N; ++i) x[i] *= j0 + dj * float(i);
  }
  static float soft(float x) { const float a = std::fabs(x); if (a <= .7f) return x; const float y = a - .7f; return std::copysign(.7f + .3f * y / (y + .3f), x); }
  void block(const float *in, float *l, float *r) {
    float x[N]; std::copy(in, in + N, x);
    const bool live = used && !want;
    if (!held && used) {
      steer(); float p[Points - 1][N]; std::copy(x, x + N, p[In]);
      for (int i = 0; i < used; ++i) {
        const int s = flow[i]; gather(1 + s, p, p[1 + s]); if (skip >> s & 1) { slot[s].level = 0; continue; }
        const uint32_t t = ticks(); through(slot[s], p[1 + s]); slot[s].cost += (ticks() - t) / 16 - slot[s].cost / 16;
      }
      gather(Out, p, x);
    }
    const float to = live && !held ? hold(wet, 0, 1) : 0, st = hold(to - amp, -.1f, .1f) / N;
    for (int i = 0; i < N; ++i) { amp += st; x[i] = in[i] + (x[i] - in[i]) * amp; }
    if (want && amp < 1e-3f) { amp = 0; held = true; }
    // the reverb: nothing to do while it is at 0 and has rung out
    const float m0 = mixNow, m1 = m0 + (rv[0] - m0) * .1f; mixNow = m1 < 1e-3f && rv[0] <= 0 ? 0 : m1;
    if (mixNow > 0 && !stale) {
      ringing = true; sizeNow += (rv[3] - sizeNow) * .05f; const float k = rv[1] * 20; const int a = std::min(19, int(k)); static constexpr uint8_t D[21] = {0, 16, 34, 66, 80, 89, 95, 100, 104, 107, 109, 111, 113, 114, 115, 117, 118, 120, 121, 123, 124};
      rev.set(sizeNow * 106, D[a] + (D[a + 1] - D[a]) * (k - float(a)), 127 - 100 * rv[2]);
      float wl[N], wr[N]; rev.run(x, wl, wr, N);
      const float d0 = std::min(1.f, 2 - 2 * m0), d1 = std::min(1.f, 2 - 2 * mixNow), w0 = std::min(1.f, 2 * m0) * 2.6f, w1 = std::min(1.f, 2 * mixNow) * 2.6f;
      for (int i = 0; i < N; ++i) { const float t = float(i + 1) / N, d = d0 + (d1 - d0) * t, w = w0 + (w1 - w0) * t; l[i] = soft(x[i] * d + wl[i] * w); r[i] = soft(x[i] * d + wr[i] * w); }
    } else {
      if (ringing) { ringing = false; stale = true; }              // wash() empties it
      for (int i = 0; i < N; ++i) l[i] = r[i] = soft(x[i]);
    }
  }
  volatile bool stale;
  void wash() {                                                      // the main program's: what rang before must not come back
    if (!stale) return;
    std::memset(rev.early, 0, size_t(Reverb::Room) * sizeof(float)); std::fill(rev.damp, rev.damp + Reverb::Combs, 0.f); rev.inPrev = rev.inOut = 0; stale = false;
  }
};
