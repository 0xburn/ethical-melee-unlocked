// The room's match window gliding between full size and its small place (picture in picture). Pure arithmetic, tested on its own
// (port/tests/pip_move_test.cpp). The match keeps one picture size for the whole move, the larger of the two, and Windows scales it,
// so nothing is rebuilt in between. The picture (without its black bars) goes straight from its place in one window to its place in the
// other, never stretched, and what lies outside the window of that moment is cut off.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>

namespace host::pip_move {

struct Box { double x = 0, y = 0, w = 0, h = 0; };
constexpr double kSeconds = 0.28;

inline double ease(double t) { t = std::clamp(t, 0.0, 1.0); return 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t); }
inline Box mix(const Box& a, const Box& b, double e) { return {a.x + (b.x - a.x) * e, a.y + (b.y - a.y) * e, a.w + (b.w - a.w) * e, a.h + (b.h - a.h) * e}; }
// The game's picture inside a window of that size, as the renderer places it: as large as it fits, in the middle.
inline Box picture(const Box& window, double aspect) {
  double w = window.w, h = w / std::max(0.1, aspect);
  if (h > window.h) { h = window.h; w = h * aspect; }
  return {window.x + (window.w - w) / 2, window.y + (window.h - h) / 2, w, h};
}

struct Step { Box window, shown; };   // where the window goes, and the part of it that shows (screen coordinates)
inline Step step(const Box& from, const Box& to, double aspect, double t) {
  const double e = ease(t);
  const Box buffer = to.w * to.h > from.w * from.h ? to : from;   // the size the match is drawn at during the move
  const Box in = picture(buffer, aspect), pic = mix(picture(from, aspect), picture(to, aspect), e);
  const double k = in.h > 0 ? pic.h / in.h : 1.0;
  Step s;
  s.window = {pic.x - (in.x - buffer.x) * k, pic.y - (in.y - buffer.y) * k, buffer.w * k, buffer.h * k};
  s.shown = mix(from, to, e);
  return s;
}

}  // namespace host::pip_move
