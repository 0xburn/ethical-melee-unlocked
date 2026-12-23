// Stable keys on disk, dense hitbox masks on the motion worker.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../../app/melee_reach/core/reach.h"
#include <array>
#include <memory>
#include <sstream>
#include <string>

namespace gx::reach_overlay {

struct Picks {
  // The active internal ID can change during a game. Both climbers use the
  // same catalog, while a transformation switches to the new fighter's picks.
  static constexpr int count = 27;
  static constexpr int fighter(int id) { return id == 11 ? 10 : id; }
  std::array<ReachFilter, count> masks{};

  bool has(int id, int bit) const {
    return masks[fighter(id)].bits[bit >> 3] & (1u << (bit & 7));
  }
  void set(int id, int bit, bool on) {
    auto& byte = masks[fighter(id)].bits[bit >> 3];
    const unsigned mask = 1u << (bit & 7);
    byte = static_cast<unsigned char>(on ? byte | mask : byte & ~mask);
  }
  int kinds(int id) const {
    const auto* boxes = reach_hitboxes(id);
    const int n = reach_hitbox_count(id);
    int kinds = 0;
    for (int i = 0; i < n && kinds != REACH_BOTH; ++i)
      if (has(id, i)) kinds |= boxes[i].category == 3 ? REACH_GRABS : REACH_STRIKES;
    return kinds;
  }
  std::string save() const {
    std::ostringstream stream;
    for (int c = 0; c < count; ++c) {
      if (c != fighter(c)) continue;
      const auto* boxes = reach_hitboxes(c);
      const int n = reach_hitbox_count(c);
      for (int i = 0; i < n; ++i) if (has(c, i)) stream << ' ' << c << ':' << boxes[i].key;
    }
    return stream.str();
  }
  static std::shared_ptr<const Picks> load(const std::string& value) {
    auto picks = std::make_shared<Picks>();
    std::istringstream in(value);
    int id;
    char separator;
    unsigned key;
    while (in >> id >> separator >> key) {
      if (separator != ':' || id < 0 || id >= count || id != fighter(id)) continue;
      const auto* boxes = reach_hitboxes(id);
      const int n = reach_hitbox_count(id);
      for (int i = 0; i < n; ++i) {
        if (boxes[i].key == key) { picks->set(id, i, true); break; }
      }
    }
    return picks;
  }
};

}  // namespace gx::reach_overlay
