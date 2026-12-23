// F1 hitbox picker. Use the same rows, focus and search as other settings.
// SPDX-License-Identifier: GPL-3.0-or-later
static bool reach_picker(reach_overlay::Options& options) {
  using reach_overlay::Picks;
  static const char* const names[] = {
    "Bowser", "Captain Falcon", "Donkey Kong", "Dr. Mario", "Falco", "Fox", "Ganondorf",
    "Ice Climbers", "Jigglypuff", "Kirby", "Link", "Luigi", "Mario", "Marth", "Mewtwo",
    "Mr. Game & Watch", "Ness", "Peach", "Pichu", "Pikachu", "Roy", "Samus", "Sheik",
    "Yoshi", "Young Link", "Zelda"
  };
  static constexpr int ids[] = {5, 2, 3, 21, 22, 1, 25, 10, 15, 4, 6, 17, 0, 18, 16, 24, 8, 9, 23, 12, 26, 13, 7, 14, 20, 19};
  static_assert(IM_ARRAYSIZE(ids) == IM_ARRAYSIZE(names));
  static const char* const types[] = {"Ground", "Air", "Specials", "Grabs"};
  static int fighter = -1, category = 0, move = 0;
  static const Picks empty;
  const Picks& saved = options.picks ? *options.picks : empty;
  if (fighter < 0) {
    const int current = reach_overlay::first_fighter(g_reach_picture, options.ports);
    for (int i = 0; i < IM_ARRAYSIZE(ids); ++i) {
      if (current == ids[i]) { fighter = i; break; }
      if (fighter < 0 && saved.kinds(ids[i])) fighter = i;
    }
    if (fighter < 0) fighter = 0;
    category = move = -1;
  }
  if (settings_combo("Fighter", &fighter, names, IM_ARRAYSIZE(names))) category = move = -1;
  const int id = ids[fighter];
  const auto* boxes = reach_hitboxes(id);
  const int n = reach_hitbox_count(id);
  int selected = 0;
  for (int i = 0; i < n; ++i) if (saved.has(id, i)) {
    if (category < 0) category = boxes[i].category;
    ++selected;
  }
  if (category < 0) category = 0;
  if (settings_combo("Move type", &category, types, IM_ARRAYSIZE(types))) move = -1;
  const char* moves[64];
  int count = 0, first_picked = -1;
  for (int i = 0; i < n; ++i) {
    if (boxes[i].category != category) continue;
    int m = 0;
    while (m < count && std::strcmp(moves[m], boxes[i].move)) ++m;
    if (m == count) {
      if (count >= IM_ARRAYSIZE(moves)) continue;
      moves[count++] = boxes[i].move;
    }
    if (first_picked < 0 && saved.has(id, i)) first_picked = m;
  }
  if (!count) return false;
  if (move < 0 || move >= count) move = std::max(0, first_picked);
  settings_combo("Move", &move, moves, count);
  const auto belongs = [&](int i) {
    return boxes[i].category == category && !std::strcmp(boxes[i].move, moves[move]);
  };
  int in_move = 0, picked = 0;
  for (int i = 0; i < n; ++i) if (belongs(i)) {
    ++in_move;
    if (saved.has(id, i)) ++picked;
  }
  // Never mutate the snapshot that a motion worker may still be reading.
  std::shared_ptr<Picks> draft;
  const auto edit = [&]() -> Picks& {
    if (!draft) draft = std::make_shared<Picks>(saved);
    return *draft;
  };
  ImGui::PushID("bubble_picks");
  ImGui::PushID(id);
  settings_hint("%d selected for %s. %d of %d in this move.", selected, names[fighter], picked, in_move);
  bool all = picked == in_move;
  if (in_move > 1 && settings_toggle("Whole move", &all)) {
    for (int i = 0; i < n; ++i) if (belongs(i)) edit().set(id, i, all);
  }
  for (int i = 0; i < n; ++i) {
    if (!belongs(i)) continue;
    const auto& b = boxes[i];
    char label[160], damage[16] = {}, frames[24];
    if (b.damage) std::snprintf(damage, sizeof damage, "   %d%%", b.damage);
    if (b.first == b.last) std::snprintf(frames, sizeof frames, "%df", b.first);
    else std::snprintf(frames, sizeof frames, "%d-%df", b.first, b.last);
    std::snprintf(label, sizeof label, "%s%s   %s", b.label, damage, frames);
    ImGui::PushID(int(b.key));
    bool on = (draft ? *draft : saved).has(id, i);
    if (settings_toggle(label, &on)) edit().set(id, i, on);
    ImGui::PopID();
  }
  if (selected && settings_widgets::Button("Clear fighter")) edit().masks[id] = {};
  ImGui::PopID();
  ImGui::PopID();
  if (!draft) return false;
  options.picks = std::move(draft);
  return true;
}
