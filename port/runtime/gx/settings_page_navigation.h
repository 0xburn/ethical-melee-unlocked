// Shared page entry and label-only focus observation for the settings presentations.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "imgui.h"
#include "imgui_internal.h"
#include "pc_settings_lang.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>
#include <utility>

namespace gx::settings_page {
inline const char* public_label(const char* text) {
  if (!text || *text != '#') return text;
  // These fields put their visible caption beside the widget instead of in its ImGui ID.
  static constexpr const char* names[][2] = {
      {"##gecko_name", "Name"}, {"##gecko_body", "Code lines"},
      {"##profile", "Profile"}, {"##new_name", "Name"},
      {"##dlss5_profile", "Profile"}, {"##dlss5_name", "Name"},
      {"##shaderfilter", "Search presets"}, {"##current_menu_style", "Menu style"},
      {"##palette_swatch", "Palette"}, {"##menu_accent_wheel", "Custom menu accent"},
      {"##variant", "Variant"}, {"##pick", "Variant"},
      {"##palette", "Palette"}, {"##appearance_preview", "Menu style"},
      {"##appearance_picture", "Menu style"}, {"##appearance_style", "Menu style"}};
  for (const auto& name : names) if (std::strcmp(text, name[0]) == 0) return name[1];
  return text;
}
struct Navigation {
  int tab = -1, style = -1;
  ImGuiID logged_focus = 0;
  bool active = false;
  std::unordered_map<ImGuiID, std::string> labels;

  void begin(int next_tab, int next_style) {
    active = true;
    labels.clear();
    if (tab != next_tab || style != next_style) {
      // Unlike default focus, this also replaces a previously visited child's NavLastIds.
      ImGui::SetScrollY(0.0f);
      ImGui::SetKeyboardFocusHere();
      // Focus a slider/input without opening its editor or consuming the player's next Down.
      GImGui->NavMoveFlags &= ~ImGuiNavMoveFlags_Activate;
      logged_focus = 0;
    }
    tab = next_tab;
    style = next_style;
  }
  void leave() { active = false; tab = style = -1; logged_focus = 0; labels.clear(); }
  void label(ImGuiID id, const char* text) {
    text = public_label(text);
    if (!active || !id || !text || !*text || *text == '#') return;
    // Never include an ImGui ID suffix or a field's value in the log.
    const char* end = ImGui::FindRenderedTextEnd(text);
    labels[id] = std::string(text, end);
    for (char& c : labels[id]) if (c == '\n' || c == '\r') c = ' ';
  }
  const char* changed_focus() {
    const ImGuiID id = ImGui::GetFocusID();
    if (id == logged_focus) return nullptr;
    auto found = labels.find(id);
    if (found == labels.end()) { logged_focus = 0; return nullptr; }
    logged_focus = id;
    return found->second.c_str();
  }
};
// Only the content being submitted in this ImGui frame is observed. Helpers used elsewhere
// (practice, category homes, popups outside settings) cannot produce settings-focus messages.
inline thread_local Navigation* observer = nullptr;
inline bool open_all = false;   // tests (ui_audit.h)
inline void label_item(const char* label) {
  if (observer) observer->label(ImGui::GetItemID(), label);
}
inline void label_focused_parts(const char* label) {
  // Compound widgets (RGB inputs, two-component sizes) focus a child ID. Associate that
  // rectangle with the control caption, without inspecting any input buffer or component value.
  auto& g = *GImGui;
  auto* window = ImGui::GetCurrentWindow();
  if (!observer || !g.NavId || g.NavWindow != window) return;
  ImRect rect = window->NavRectRel[g.NavLayer];
  rect.Translate(window->Pos);
  if (g.LastItemData.Rect.Contains(rect)) observer->label(g.NavId, label);
}
}  // namespace gx::settings_page

namespace gx::settings_widgets {
// Preserve widget IDs, arguments, return values and default parameters. Record the public label
// before a combo/popup submits its own items; never inspect the value being edited.
// A widget that shows its label shows it in the player's language (pc_settings_lang.h): "Shown###English", so its
// id is the same in every language. An id-only label ("##x") or one already in that form is passed as it is.
#define SETTINGS_OBSERVED_WIDGET(name) \
  template<class... Args> bool name(const char* english, Args&&... args) { \
    const char* label = settings_lang::widget_label(english); \
    if (settings_page::observer) settings_page::observer->label(ImGui::GetID(label), label); \
    const bool result = ImGui::name(label, std::forward<Args>(args)...); \
    settings_page::label_focused_parts(label); \
    return result; \
  }
// A folding header: tests open them all (settings_page::open_all), so what they hide is read too.
#define SETTINGS_OBSERVED_HEADER(name) \
  template<class... Args> bool name(const char* english, Args&&... args) { \
    if (settings_page::open_all) ImGui::SetNextItemOpen(true); \
    const char* label = settings_lang::widget_label(english); \
    if (settings_page::observer) settings_page::observer->label(ImGui::GetID(label), label); \
    const bool result = ImGui::name(label, std::forward<Args>(args)...); \
    settings_page::label_focused_parts(label); \
    return result; \
  }
// Widgets whose label is an id only, never shown.
#define SETTINGS_OBSERVED_ID_WIDGET(name) \
  template<class... Args> bool name(const char* label, Args&&... args) { \
    if (settings_page::observer) settings_page::observer->label(ImGui::GetID(label), label); \
    const bool result = ImGui::name(label, std::forward<Args>(args)...); \
    settings_page::label_focused_parts(label); \
    return result; \
  }
// A button lower than its text and padding (a set height, and the looks' tall padding) pushed its text down and cut it
// off (owner 12-25): the padding gives way, so the text keeps the middle.
inline bool Button(const char* english, const ImVec2& size = ImVec2(0, 0)) {
  const char* label = settings_lang::widget_label(english);
  if (settings_page::observer) settings_page::observer->label(ImGui::GetID(label), label);
  const ImVec2 pad = ImGui::GetStyle().FramePadding;
  const float room = size.y > 0.0f ? std::max(0.0f, std::floor((size.y - ImGui::GetFontSize()) * 0.5f)) : pad.y;
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(pad.x, std::min(pad.y, room)));
  const bool result = ImGui::Button(label, size);
  ImGui::PopStyleVar();
  settings_page::label_focused_parts(label);
  return result;
}
// ImGui's small button has no room over or under its text, so a letter's tail sat on the border: two pixels here.
inline bool SmallButton(const char* english) {
  const char* label = settings_lang::widget_label(english);
  if (settings_page::observer) settings_page::observer->label(ImGui::GetID(label), label);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, 2.0f));
  const bool result = ImGui::ButtonEx(label, ImVec2(0, 0), ImGuiButtonFlags_AlignTextBaseLine);
  ImGui::PopStyleVar();
  settings_page::label_focused_parts(label);
  return result;
}
SETTINGS_OBSERVED_WIDGET(Checkbox)
SETTINGS_OBSERVED_WIDGET(Combo)
SETTINGS_OBSERVED_WIDGET(BeginCombo)
SETTINGS_OBSERVED_WIDGET(SliderInt)
SETTINGS_OBSERVED_WIDGET(SliderFloat)
SETTINGS_OBSERVED_WIDGET(InputInt)
SETTINGS_OBSERVED_WIDGET(InputInt2)
SETTINGS_OBSERVED_WIDGET(InputFloat)
SETTINGS_OBSERVED_WIDGET(InputText)
SETTINGS_OBSERVED_WIDGET(InputTextWithHint)
SETTINGS_OBSERVED_WIDGET(InputTextMultiline)
SETTINGS_OBSERVED_WIDGET(ColorEdit3)
SETTINGS_OBSERVED_WIDGET(ColorEdit4)
SETTINGS_OBSERVED_WIDGET(ColorPicker3)
SETTINGS_OBSERVED_ID_WIDGET(ColorButton)
SETTINGS_OBSERVED_WIDGET(RadioButton)
SETTINGS_OBSERVED_WIDGET(Selectable)
SETTINGS_OBSERVED_HEADER(CollapsingHeader)
SETTINGS_OBSERVED_WIDGET(TreeNode)
SETTINGS_OBSERVED_WIDGET(TreeNodeEx)
SETTINGS_OBSERVED_WIDGET(BeginTabItem)
SETTINGS_OBSERVED_ID_WIDGET(ArrowButton)
SETTINGS_OBSERVED_ID_WIDGET(ImageButton)
#undef SETTINGS_OBSERVED_WIDGET
#undef SETTINGS_OBSERVED_ID_WIDGET
}  // namespace gx::settings_widgets
