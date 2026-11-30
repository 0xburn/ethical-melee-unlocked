// Offline Source Port controls.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <string>

namespace controls {

// ---- settings (saved in the settings file: tapjumpoff, tiltstick, tiltdash, tiltitem)
struct Settings {
  bool tapjump_off = false;
  bool tilt_stick = false;
  bool tilt_dash_attack = true;        // tilt stick in a dash: dash attack (as Ultimate), else forward smash
  bool tilt_item_tilt_throw = false;   // tilt stick with an item: light throw, else Melee's smash throw
  bool melee103 = false;               // 20XX Melee 1.03 ruleset (saved as melee103)
};
Settings settings();
void set_settings(const Settings& s);
// This PC's MU_CONTROL_* game bits from the settings, normalized.
unsigned own_bits();

// Only the Source Port runs these decisions (they live in the game's own functions). The Static
// Recomp never sets this: it neither applies them offline nor offers them online.
void set_engine_supported(bool on);
bool engine_supported();
uint32_t match_word();
std::string describe(unsigned bits);
}
