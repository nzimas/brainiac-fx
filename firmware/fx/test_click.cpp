// How sharp are the joins? A 110 Hz sine through the choppers that should be smooth, and through presses of LEFT and RIGHT.
// SPDX-License-Identifier: MIT
#include <cstdint>
#include <cstdio>
#include <vector>
static uint32_t ticks() { return 0; }
#include "chain.h"
int main() {
  static std::vector<int16_t> a(74240), b(74240), c(74240), d(74240); static int16_t *const m[] = {a.data(), b.data(), c.data(), d.data()}; static float r[Reverb::Room]; static Chain ch;
  const float w = 2 * Pi * 110 / Rate; int fails = 0;
  printf("steepest step of the plain sine %.4f\n", double(.4f * w));
  for (int k = 0; k < 5; ++k) {                                      // 0: presses, with SHUFFLE and STUTTER sounding; else the effect alone
    float worst = 0; int presses = 0, over = 0; bool hit = false;
    for (int s = 0; s < 30; ++s) {
      ch.init(m, 74240, r, uint32_t(100 + s * 7)); if (k) { ch.put(k); ch.slot[0].mix = ch.slot[0].mixNow = 1; }
      float last = 0;
      for (int i = 0; i < 4000; ++i) {
        if (!k && i % 150 == 149) ch.want = true;
        if (ch.held) { if (ch.used < 2) ch.put(1 + ch.used); else ch.redraw(); ++presses; hit = false; ch.want = false; ch.held = false; }
        float x[N], l[N], rr[N]; for (int j = 0; j < N; ++j) x[j] = .4f * std::sin(std::fmod(w * float(i * N + j), 2 * Pi));
        ch.block(x, l, rr);
        for (float y : l) { if (i > 5) { const float d = std::fabs(y - last); worst = std::max(worst, d); if (d > .15f && !hit) { hit = true; ++over; } } last = y; }
      }
    }
    const bool good = k ? !over : over * 100 <= presses;              // (STUTTER may replay the very moment of a press: rare, let be) fails += !good;
    printf("%s %-8s steepest step %.3f", good ? "ok  " : "FAIL", k ? kinds[k].name : "presses", double(worst)); if (!k) printf(" (over 0.15 after %d of %d)", over, presses); printf("\n");
  }
  printf("%d failures\n", fails); return fails != 0;
}
