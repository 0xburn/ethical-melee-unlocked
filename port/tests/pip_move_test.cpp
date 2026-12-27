// Picture in picture's glide (host/pip_move.h). SPDX-License-Identifier: GPL-2.0-or-later
#include "pip_move.h"
#include <cstdio>
using namespace host::pip_move;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)
static bool near(double a, double b, double by = 0.01) { return std::abs(a - b) <= by; }
static void glide(Box from, Box to, double aspect) {
  const Box buffer = to.w * to.h > from.w * from.h ? to : from, in = picture(buffer, aspect);
  double last = -1;
  for (int i = 0; i <= 100; ++i) {
    const Step s = step(from, to, aspect, i / 100.0);
    CHECK(near(s.window.w / s.window.h, buffer.w / buffer.h, 0.0001));   // never stretched
    const double k = s.window.h / buffer.h;                                 // the picture lies inside what shows
    const double px = s.window.x + (in.x - buffer.x) * k, py = s.window.y + (in.y - buffer.y) * k;
    CHECK(px >= s.shown.x - 0.6 && py >= s.shown.y - 0.6 && px + in.w * k <= s.shown.x + s.shown.w + 0.6 && py + in.h * k <= s.shown.y + s.shown.h + 0.6);
    const double gone = std::abs(s.shown.w - from.w);
    CHECK(gone >= last); last = gone;                                       // one way, no bounce
  }
  const Step a = step(from, to, aspect, 0), b = step(from, to, aspect, 1);
  CHECK(near(a.shown.x, from.x) && near(a.shown.w, from.w) && near(b.shown.y, to.y) && near(b.shown.h, to.h));
  const Step& big = buffer.w == to.w ? b : a;                               // on the large side the window is exactly itself
  CHECK(near(big.window.x, buffer.x) && near(big.window.y, buffer.y) && near(big.window.w, buffer.w) && near(big.window.h, buffer.h));
  const Box p = picture(to, aspect);                                        // and the picture ends where the renderer then draws it
  const double k = b.window.h / buffer.h;
  CHECK(near(b.window.x + (in.x - buffer.x) * k, p.x) && near(b.window.y + (in.y - buffer.y) * k, p.y) && near(in.h * k, p.h));
}
int main() {
  const Box small{1500, 700, 384, 288};
  for (const Box& full : {Box{0, 0, 1920, 1080}, Box{100, 60, 1280, 960}, Box{-2560, 0, 2560, 1440}, Box{0, 0, 7680, 2160}})
    for (double aspect : {73.0 / 60.0, 16.0 / 9.0, 4.0 / 3.0}) { glide(full, small, aspect); glide(small, full, aspect); }
  if (!failures) std::printf("picture in picture glide: ok\n");
  return failures != 0;
}
