// SPDX-License-Identifier: MIT
// The website's demos, from the firmware's own code. Sound in on stdin, out on stdout: 44.1 kHz, 16 bits; mono in, stereo out.
//   demo EFFECT SEED    3 s as it goes in, then three recipes of that effect alone, 4 s each, balance 100 %
//   demo chain SEED     3 s as it goes in, then a chain built one effect at a time, 3 s each, balance 50 %; new connections and
//                       a little reverb for 6 s
// The names of the effects and what was drawn go to stderr.
#include <cstdint>
static uint32_t ticks() { return 0; }
#include "chain.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
static Chain c;
int main(int argc, char **argv) {
  if (argc < 3) return 1;
  constexpr int Room = 74240; int16_t *mem[Slots]; for (auto &p : mem) p = new int16_t[Room]; float *rev = new float[Reverb::Room];
  std::vector<float> in; int16_t s; while (fread(&s, 2, 1, stdin) == 1) in.push_back(float(s) / 32768 * .8f);
  const bool chain = !std::strcmp(argv[1], "chain"); int kind = 0; if (!chain) while (kind < Kinds && std::strcmp(kinds[kind].name, argv[1])) ++kind;
  if (kind == Kinds) return 1;
  c.init(mem, Room, rev, uint32_t(atoi(argv[2])) * 7919u + 13u);
  const int second = int(Rate) / N, total = 3 * second + (chain ? 18 : 12) * second, each = (chain ? 3 : 4) * second; int next = 3 * second, part = 0;
  double was = 0, now = 0, change = 0;
  for (int b = 0; b < total; ++b) {
    float x[N], l[N], r[N]; for (int i = 0; i < N; ++i) { const size_t at = size_t(b * N + i); x[i] = in.empty() ? 0 : in[at % in.size()]; }
    if (b == next - 40 && part < (chain ? 5 : 3)) c.want = true;
    if (c.want && c.held && b >= next) {
      if (chain) { if (part < 4) std::fprintf(stderr, "%s%s", part ? " " : "", kinds[c.add()].name); else { c.rewire(); c.rv[0] = .3f; } }
      else { if (part) c.redraw(); else c.put(kind); c.slot[0].mix = c.slot[0].mixNow = 1; }
      for (int k = 0; k < Knobs; ++k) c.knob[k] = .5f;
      ++part; next += each; c.want = false; c.held = false;
    }
    if (part) for (int k = 0; k < Knobs; ++k) c.knob[k] = .5f + .4f * std::sin(float(b) * .0011f * float(k + 2));
    c.block(x, l, r); const float g = std::min({1.f, float(b) / 30, float(total - b) / 300});
    for (int i = 0; i < N; ++i) {
      if (part) { was += x[i] * x[i]; now += l[i] * l[i]; change += (l[i] - x[i]) * (l[i] - x[i]); }
      for (float v : {l[i], r[i]}) { const int16_t o = int16_t(hold(v * g, -1, 1) * 32767); fwrite(&o, 2, 1, stdout); }
    }
  }
  std::fprintf(stderr, " | %.1f dB, changed %.1f dB\n", 10 * std::log10(now / was), 10 * std::log10(change / was)); return 0;
}
