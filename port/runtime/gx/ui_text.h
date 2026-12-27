// Text placed by its ink. ImGui measures a string by its line height and its letters' advances, so a lone capital
// centred that way sits off the middle of its disc (owner 12-25: the X and A of the controller picture). Here the drawn
// pixels are measured: a badge's letter stands in its middle and is made smaller until it fits.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "imgui.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>

namespace gx::ui_text {

struct Ink { float x0 = 0, y0 = 0, x1 = 0, y1 = 0; bool any = false; };

// What the string covers when it is drawn from (0, 0).
inline Ink ink_of(ImFont* font, float px, const char* s) {
  Ink out;
  ImFontBaked* baked = font && s ? font->GetFontBaked(px) : nullptr;
  if (!baked || baked->Size <= 0.0f) return out;
  const float scale = px / baked->Size;
  float pen = 0.0f;
  while (*s) {
    unsigned int c = 0;
    const int n = ImTextCharFromUtf8(&c, s, nullptr);
    if (n <= 0) break;
    s += n;
    const ImFontGlyph* g = baked->FindGlyph((ImWchar)c);
    if (!g) continue;
    if (g->Visible) {
      const float x0 = pen + g->X0 * scale, x1 = pen + g->X1 * scale, y0 = g->Y0 * scale, y1 = g->Y1 * scale;
      if (!out.any) { out.x0 = x0; out.y0 = y0; out.x1 = x1; out.y1 = y1; out.any = true; }
      else { out.x0 = std::min(out.x0, x0); out.y0 = std::min(out.y0, y0); out.x1 = std::max(out.x1, x1); out.y1 = std::max(out.y1, y1); }
    }
    pen += g->AdvanceX * scale;
  }
  return out;
}

// A badge's text, ready to draw. `centre` is where the ink's middle lands: ImGui draws text on whole pixels, so the badge
// is drawn round `centre` (at most half a pixel from the one asked for) and the two agree exactly.
struct Badge { ImFont* font = nullptr; float px = 0; ImVec2 at, centre; const char* text = ""; };
inline Badge badge(ImFont* font, float px, ImVec2 c, const char* s, float max_w = 0.0f, float max_h = 0.0f) {
  Badge b; b.font = font; b.px = px; b.text = s ? s : ""; b.centre = b.at = c;
  Ink k = ink_of(font, px, b.text);
  if (!k.any) return b;
  float fit = 1.0f;
  if (max_w > 0.0f) fit = std::min(fit, max_w / std::max(1.0f, k.x1 - k.x0));
  if (max_h > 0.0f) fit = std::min(fit, max_h / std::max(1.0f, k.y1 - k.y0));
  if (fit < 1.0f) { b.px = std::max(6.0f, std::floor(px * fit)); k = ink_of(font, b.px, b.text); }
  const float mx = (k.x0 + k.x1) * 0.5f, my = (k.y0 + k.y1) * 0.5f;
  b.at = ImVec2(std::round(c.x - mx), std::round(c.y - my));
  b.centre = ImVec2(b.at.x + mx, b.at.y + my);
  return b;
}
inline void draw(ImDrawList* dl, const Badge& b, ImU32 col) { if (*b.text) dl->AddText(b.font, b.px, b.at, col, b.text); }
// Text in the middle of a shape that is already drawn.
inline void draw_centred(ImDrawList* dl, ImFont* font, float px, ImVec2 c, ImU32 col, const char* s, float max_w = 0.0f, float max_h = 0.0f) {
  draw(dl, badge(font, px, c, s, max_w, max_h), col);
}

// A line of text centred in [x0, x1], its capitals centred on `mid_y`: drawn smaller when it is too long (not under
// `min_scale`), then ended with "...". It never leaves the span, so nothing is cut through a letter.
inline void draw_line(ImDrawList* dl, ImFont* font, float px, float x0, float x1, float mid_y, ImU32 col, const char* s, float min_scale = 0.75f) {
  if (!font || !s || !*s || x1 <= x0) return;
  const float room = x1 - x0 + 0.5f;   // half a pixel: a span measured from the text itself fits it
  float w = font->CalcTextSizeA(px, FLT_MAX, 0.0f, s).x;
  std::string cut;
  if (w > room) { px = std::max(std::floor(px * min_scale), std::floor(px * room / w)); w = font->CalcTextSizeA(px, FLT_MAX, 0.0f, s).x; }
  if (w > room) {
    cut = s;
    do {
      while (!cut.empty() && ((unsigned char)cut.back() & 0xC0) == 0x80) cut.pop_back();
      if (!cut.empty()) cut.pop_back();
      w = font->CalcTextSizeA(px, FLT_MAX, 0.0f, (cut + "...").c_str()).x;
    } while (!cut.empty() && w > room);
    cut += "..."; s = cut.c_str();
  }
  const Ink caps = ink_of(font, px, "H");
  const float my = caps.any ? (caps.y0 + caps.y1) * 0.5f : px * 0.5f;
  dl->AddText(font, px, ImVec2(std::round(std::max(x0, (x0 + x1 - w) * 0.5f)), std::round(mid_y - my)), col, s);
}

// The same from the left edge `x0`.
inline void draw_left(ImDrawList* dl, ImFont* font, float px, float x0, float x1, float mid_y, ImU32 col, const char* s, float min_scale = 0.75f) {
  const float w = font && s ? font->CalcTextSizeA(px, FLT_MAX, 0.0f, s).x : 0.0f;
  draw_line(dl, font, px, x0, w < x1 - x0 ? x0 + w : x1, mid_y, col, s, min_scale);
}

}  // namespace gx::ui_text
