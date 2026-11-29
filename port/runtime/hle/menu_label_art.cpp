// SPDX-License-Identifier: GPL-2.0-or-later
#include "menu_label_art.h"
#include "../host/host.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>

namespace menu_label_art {
namespace {
struct Glyph { int index = -1, left = 0, right = 0; };
struct Font {
  bool tried = false, ok = false;
  std::array<Glyph, 128> glyph{};
  std::vector<uint8_t> pixels;   // 287 glyphs, 32x32 I4 (8x8 tiles, high nibble first)
};
Font g_font;
std::mutex g_mutex;

uint16_t sjis_for(char c) {
  if (c >= '0' && c <= '9') return (uint16_t)(0x824F + (c - '0'));
  if (c >= 'A' && c <= 'Z') return (uint16_t)(0x8260 + (c - 'A'));
  if (c >= 'a' && c <= 'z') return (uint16_t)(0x8281 + (c - 'a'));
  switch (c) {
    case ',': return 0x8143; case '.': return 0x8144; case ':': return 0x8146; case '?': return 0x8148;
    case '!': return 0x8149; case '/': return 0x815E; case '\'': return 0x8166; case '(': return 0x8169;
    case ')': return 0x816A; case '+': return 0x817B; case '-': return 0x817C; case '#': return 0x8194;
    case '&': return 0x8195; case '%': return 0x8193;
    default: return 0;
  }
}

// The same table practice_menu.cpp font_load reads (the game's own text font).
void load() {
  g_font.tried = true;
  std::vector<uint8_t> codes(576), sjis(576), metrics(576);
  g_font.pixels.resize(287 * 512);
  if (!host::dol_data_read(0x8040C680u, codes.data(), 576) || !host::dol_data_read(0x8040C8C0u, sjis.data(), 576) ||
      !host::dol_data_read(0x8040CB00u, metrics.data(), 576) ||
      !host::dol_data_read(0x8040CD40u, g_font.pixels.data(), (uint32_t)g_font.pixels.size()))
    return;
  for (int c = 32; c < 127; ++c) {
    const uint16_t want = sjis_for((char)c);
    if (!want) continue;
    for (int i = 0; i < 288; ++i) {
      if (((sjis[i * 2] << 8) | sjis[i * 2 + 1]) != want) continue;
      const int t = ((codes[i * 2] << 8) | codes[i * 2 + 1]) - 0x2000;
      if (t >= 0 && t < 287) g_font.glyph[c] = Glyph{t, metrics[t * 2], metrics[t * 2 + 1]};
      break;
    }
  }
  g_font.ok = g_font.glyph['A'].index >= 0;
}

// A glyph's coverage 0..1 at (x, y) in its 32x32 cell (bilinear).
float glyph_at(int index, float x, float y) {
  auto texel = [&](int tx, int ty) -> float {
    if (tx < 0 || ty < 0 || tx > 31 || ty > 31) return 0.0f;
    const int tile = (ty / 8) * 4 + tx / 8, in = (ty % 8) * 8 + tx % 8;
    const uint8_t b = g_font.pixels[(size_t)index * 512 + tile * 32 + in / 2];
    return (float)((in % 2 == 0) ? (b >> 4) : (b & 15)) / 15.0f;
  };
  const int x0 = (int)std::floor(x - 0.5f), y0 = (int)std::floor(y - 0.5f);
  const float fx = x - 0.5f - (float)x0, fy = y - 0.5f - (float)y0;
  return texel(x0, y0) * (1 - fx) * (1 - fy) + texel(x0 + 1, y0) * fx * (1 - fy) + texel(x0, y0 + 1) * (1 - fx) * fy +
         texel(x0 + 1, y0 + 1) * fx * fy;
}
constexpr float kTracking = 1.0f;
float advance(char c) {
  const Glyph& g = g_font.glyph[(unsigned char)c & 127];
  if (c == ' ' || g.index < 0) return 13.0f;
  return 32.0f - (float)(g.left + g.right - 2) + kTracking;
}
}  // namespace

std::vector<uint8_t> make(const std::string& text) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_font.tried) load();
  if (!g_font.ok) return {};
  // The letter size of the baked rows (their capitals 19 texels): a 32-texel cell at 0.8, smaller when it must fit.
  float width = 0.0f;
  for (char c : text) width += advance(c);
  const float margin = 10.0f;
  float k = 0.8f;
  if (width * k > kWidth - 2 * margin) k = (kWidth - 2 * margin) / std::max(1.0f, width);
  const float cell = 32.0f * k;
  std::vector<float> fill((size_t)kWidth * 32, 0.0f);
  float pen = (kWidth - width * k) / 2.0f;
  const float top = (kHeight - cell) / 2.0f + 1.0f;
  for (char c : text) {
    const Glyph& g = g_font.glyph[(unsigned char)c & 127];
    if (c != ' ' && g.index >= 0) {
      const float gx0 = pen - (float)(g.left - 1) * k;
      for (int y = 0; y < kHeight; ++y)
        for (int x = (int)gx0; x < (int)(gx0 + cell) + 1 && x < kWidth; ++x) {
          if (x < 0) continue;
          // 2x2 samples a texel
          float a = 0.0f;
          for (int sy = 0; sy < 2; ++sy)
            for (int sx = 0; sx < 2; ++sx)
              a += glyph_at(g.index, ((float)x + 0.25f + 0.5f * sx - gx0) / k, ((float)y + 0.25f + 0.5f * sy - top) / k);
          float& f = fill[(size_t)y * kWidth + x];
          f = std::max(f, a / 4.0f);
        }
    }
    pen += advance(c) * k;
  }
  // The rim: the letters grown by 1.5 texels, dark, under the white.
  std::vector<float> rim(fill.size(), 0.0f);
  for (int y = 0; y < kHeight; ++y)
    for (int x = 0; x < kWidth; ++x) {
      float m = 0.0f;
      for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx) {
          const int xx = x + dx, yy = y + dy;
          if (xx < 0 || yy < 0 || xx >= kWidth || yy >= kHeight) continue;
          const float d = std::sqrt((float)(dx * dx + dy * dy));
          if (d > 2.2f) continue;
          m = std::max(m, fill[(size_t)yy * kWidth + xx] * std::min(1.0f, 2.2f - d + 0.3f));
        }
      rim[(size_t)y * kWidth + x] = m;
    }
  std::vector<uint8_t> out(kBytes, 0);
  for (int y = 0; y < 32; ++y)
    for (int x = 0; x < kWidth; ++x) {
      const float f = y < kHeight ? fill[(size_t)y * kWidth + x] : 0.0f, r = y < kHeight ? rim[(size_t)y * kWidth + x] : 0.0f;
      const float a = std::max(f, r);
      const int alpha = (int)std::lround(std::min(1.0f, a) * 15.0f);
      const int intensity = a > 0.0f ? (int)std::lround(std::min(1.0f, f / a) * 15.0f) : 0;
      // IA4 tiles: 8x4 texels, 32 bytes, tiles in rows
      const int tile = (y / 4) * (kWidth / 8) + x / 8, in = (y % 4) * 8 + x % 8;
      out[(size_t)tile * 32 + in] = (uint8_t)(alpha << 4 | intensity);
    }
  return out;
}
}  // namespace menu_label_art
