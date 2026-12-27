// Test runs only (MELEE_TEST_UI_AUDIT=1, hidden): reads the letters a finished ImGui frame really draws and logs text that is cut
// through by its clip rectangle's side ("cut"), by its top or bottom ("vcut": also a list's edge row), drawn over other text of
// the same window ("overlap") or off the window ("outside"). One log line per finding.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "imgui.h"
#include "imgui_internal.h"
#include "host.h"
#include "test_env.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace gx::ui_audit {

struct Run { std::string text; ImRect box, clip; ImU32 col = 0; float px = 0; bool cut = false, vcut = false; };

inline uint64_t uv_key(float u, float v) { uint32_t a, b; std::memcpy(&a, &u, 4); std::memcpy(&b, &v, 4); return (uint64_t)a << 32 | b; }

inline bool on() { static const bool v = host::test_env::getenv("MELEE_TEST_UI_AUDIT") != nullptr; return v; }
constexpr int kSettle = 96;   // frames before the first reading: the menus slide in
constexpr int kStep = 8;   // frames a view stands still: the last of them is read (and saved, settings_window.cpp), then it scrolls

// The next screenful of every window that has more to show.
inline void scroll_on() {
  for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows)
    if (w->Active && (w->ParentWindow || !(w->Flags & ImGuiWindowFlags_NoScrollWithMouse)) && w->ScrollMax.y > 1.0f && w->Scroll.y < w->ScrollMax.y - 1.0f)
      ImGui::SetScrollY(w, std::min(w->ScrollMax.y, w->Scroll.y + w->InnerRect.GetHeight() * 0.85f));
}

inline void frame(const ImDrawData* data, const char* page) {
  if (!data) return;
  static int count = 0;
  if (++count <= kSettle || (count - kSettle) % kStep) return;
  ImFontAtlas* atlas = ImGui::GetIO().Fonts;
  if (!atlas || !atlas->Builder) return;
  std::unordered_map<uint64_t, unsigned> glyphs;
  for (int b = 0; b < atlas->Builder->BakedPool.Size; ++b)
    for (const ImFontGlyph& g : atlas->Builder->BakedPool[b].Glyphs) if (g.Visible) glyphs[uv_key(g.U0, g.V0)] = g.Codepoint;
  static std::set<std::string> said;
  auto say = [&](const char* kind, const std::string& what, const ImRect& at) {
    if (!said.insert(std::string(page) + kind + what).second || said.size() > 2000) return;
    host::log("ui audit: %s | %s | %s | at %.0f,%.0f %.0fx%.0f", page, kind, what.c_str(), at.Min.x, at.Min.y, at.GetWidth(), at.GetHeight());
  };
  const ImRect screen(data->DisplayPos, ImVec2(data->DisplayPos.x + data->DisplaySize.x, data->DisplayPos.y + data->DisplaySize.y));
  for (const ImDrawList* dl : data->CmdLists) {
    std::vector<Run> runs;
    for (const ImDrawCmd& cmd : dl->CmdBuffer) {
      if (cmd.UserCallback) continue;
      const ImRect clip(cmd.ClipRect.x, cmd.ClipRect.y, cmd.ClipRect.z, cmd.ClipRect.w);
      for (unsigned e = 0; e + 6 <= cmd.ElemCount; e += 3) {
        const ImDrawIdx* ix = dl->IdxBuffer.Data + cmd.IdxOffset + e;
        if (ix[1] != ix[0] + 1 || ix[2] != ix[0] + 2 || ix[3] != ix[0] || ix[4] != ix[0] + 2 || ix[5] != ix[0] + 3) continue;
        const ImDrawVert* v = dl->VtxBuffer.Data + cmd.VtxOffset + ix[0];
        if (v[0].uv.x == v[2].uv.x || (v[0].col >> IM_COL32_A_SHIFT) < 60) continue;
        const auto it = glyphs.find(uv_key(v[0].uv.x, v[0].uv.y));
        if (it == glyphs.end()) continue;
        e += 3;
        const ImRect box(v[0].pos, v[2].pos);
        if (!box.Overlaps(clip) || box.GetWidth() <= 0) continue;
        const float px = box.GetHeight();
        Run* r = runs.empty() ? nullptr : &runs.back();
        const bool same = r && r->col == v[0].col && std::memcmp(&r->clip, &clip, sizeof clip) == 0 && box.Min.x >= r->box.Max.x - 3 &&
                          box.Min.x - r->box.Max.x < std::max(6.0f, r->px) && box.Min.y < r->box.Max.y + 3 && box.Max.y > r->box.Min.y - 3;
        if (!same) { runs.push_back({}); r = &runs.back(); r->box = box; r->clip = clip; r->col = v[0].col; r->px = px; }
        else {
          if (box.Min.x - r->box.Max.x > std::max(2.5f, r->px * 0.28f)) r->text += ' ';
          r->box.Add(box); r->px = std::max(r->px, px);
        }
        r->text += it->second < 128 ? (char)it->second : '?';
        if (box.Min.x < clip.Min.x - 1.5f || box.Max.x > clip.Max.x + 1.5f) r->cut = true;
        const float seen = std::min(box.Max.y, clip.Max.y) - std::max(box.Min.y, clip.Min.y);
        if (seen < px * 0.8f) r->vcut = true;
      }
    }
    for (const Run& r : runs) {
      if (r.cut) say("cut", r.text, r.box);
      else if (r.vcut) say("vcut", r.text, r.box);
      if (r.box.Min.x < screen.Min.x - 1 || r.box.Max.x > screen.Max.x + 1 || r.box.Min.y < screen.Min.y - 1 || r.box.Max.y > screen.Max.y + 1)
        say("outside", r.text, r.box);
    }
    for (size_t a = 0; a < runs.size(); ++a)
      for (size_t b = a + 1; b < runs.size(); ++b) {
        if (runs[a].text == runs[b].text) continue;   // a shadow or an outline
        ImRect ra = runs[a].box, rb = runs[b].box;
        ra.ClipWithFull(runs[a].clip); rb.ClipWithFull(runs[b].clip);
        ImRect both = ra; both.ClipWithFull(rb);
        const float w = both.GetWidth(), h = both.GetHeight();
        if (w > 2 && h > 2 && ra.Overlaps(rb) && w * h > 0.12f * std::min(ra.GetArea(), rb.GetArea())) say("overlap", runs[a].text + " <> " + runs[b].text, both);
      }
  }
  scroll_on();
}

}  // namespace gx::ui_audit
