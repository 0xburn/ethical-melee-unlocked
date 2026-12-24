// The Brawl Online look's palette (launcher_skin.cpp palette()): every surface made from one theme colour by the
// mockups' OKLCH rules. Plain C++ with no Windows types, so the Linux launcher draws the same colours. The maths is
// the same as launcher_skin.cpp's oklch_of, from_oklch, mix and palette, step for step; port/tests/
// launcher_skin_palette_test.cpp holds the two to the same values.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace launcher::skin_palette {

struct Rgb {
  uint8_t r = 0, g = 0, b = 0;
  constexpr bool operator==(const Rgb& o) const { return r == o.r && g == o.g && b == o.b; }
};

constexpr Rgb kMeleeBlue{0x4C, 0x5F, 0xD5};   // the default (launcher.cpp kDefaultSkinColor)
constexpr Rgb kBetaColor{0x96, 0x61, 0xF5};   // the lobby beta's default (kDefaultBetaSkinColor)

inline void oklch_of(Rgb c, double& L, double& C, double& H) {
  auto lin = [](double v) { v /= 255.0; return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
  const double r = lin(c.r), g = lin(c.g), b = lin(c.b);
  const double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b),
               m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b),
               s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
  L = 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s;
  const double A = 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
               B = 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s;
  C = std::hypot(A, B);
  H = std::atan2(B, A);
}

inline Rgb from_oklch(double L, double C, double H) {
  const double A = C * std::cos(H), B = C * std::sin(H);
  const double l = std::pow(L + 0.3963377774 * A + 0.2158037573 * B, 3),
               m = std::pow(L - 0.1055613458 * A - 0.0638541728 * B, 3),
               s = std::pow(L - 0.0894841775 * A - 1.2914855480 * B, 3);
  auto gam = [](double v) {
    v = std::clamp(v, 0.0, 1.0);
    return (uint8_t)std::lround(255.0 * (v <= 0.0031308 ? 12.92 * v : 1.055 * std::pow(v, 1 / 2.4) - 0.055));
  };
  return Rgb{gam(4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s),
             gam(-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s),
             gam(-0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s)};
}

inline Rgb mix(Rgb a, Rgb b, double t) {
  auto one = [t](uint8_t x, uint8_t y) { return (uint8_t)std::lround(x + (y - x) * t); };
  return Rgb{one(a.r, b.r), one(a.g, b.g), one(a.b, b.b)};
}

struct Palette {
  Rgb page, page_top, shell, raised, line_strong, accent, accent_hi, accent2, rim, soft_shell, soft_page;
  Rgb text{233, 233, 233}, text2{180, 180, 180}, dim{147, 147, 147};
};

inline Palette make(Rgb theme) {
  Palette P;
  double L, C, H;
  oklch_of(theme, L, C, H);
  const double pc = std::min(C * 0.38, 0.05), La = std::max(L, 0.62);
  P.page = from_oklch(0.277, pc, H); P.page_top = from_oklch(0.32, pc * 1.2, H); P.shell = from_oklch(0.245, pc, H);
  P.raised = from_oklch(0.325, pc + 0.006, H); P.line_strong = from_oklch(0.42, pc + 0.01, H);
  P.accent = from_oklch(La, C, H); P.accent_hi = from_oklch(std::min(La + 0.06, 0.8), C, H);
  P.accent2 = from_oklch(std::max(L - 0.15, 0.3), C * 0.77, H); P.rim = from_oklch(std::min(La + 0.12, 0.86), C * 0.8, H);
  P.soft_shell = mix(P.shell, Rgb{255, 255, 255}, 0.07); P.soft_page = mix(P.page, Rgb{255, 255, 255}, 0.07);   // rgba(255,255,255,.07)
  return P;
}

}  // namespace launcher::skin_palette
