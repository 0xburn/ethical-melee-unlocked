// Exercise the same control word the Source Port supplies to the game on match start.
#include "controls.h"
#include "gameplay_policy.h"
#include "mu_controls.h"
#include <cstdio>

namespace {
int session = -1;
bool auto_lcancel = false;
}
namespace slippi::online { int session_mode() { return session; } }
namespace lcancel { bool automatic_enabled() { return auto_lcancel; } }

int main() {
  controls::Settings options{};
  options.tapjump_off = options.tilt_stick = options.melee103 = true;
  controls::set_settings(options);
  controls::set_engine_supported(true);
  auto_lcancel = true;
  unsigned expected = MU_CONTROL_TAPJUMP_OFF | MU_CONTROL_TILT_STICK | MU_CONTROL_TILT_DASH_ATTACK |
                      MU_CONTROL_20XX103 | MU_CONTROL_AUTO_LCANCEL;
  for (int slot = 0; slot < 4; ++slot)
    if (mu_controls_slot(controls::match_word(), slot) != expected) return 1;
  // Keep the player's offline settings when entering and leaving any online mode, Ranked included.
  for (session = 0; session <= 5; ++session)
    if (controls::match_word() != 0) return 1;
  session = -1;
  if (mu_controls_slot(controls::match_word(), 0) != expected) return 1;
  host::gameplay::vanilla_only_session = true;
  if (controls::match_word() != 0) return 1;
  host::gameplay::vanilla_only_session = false;
  controls::set_engine_supported(false);
  if (controls::match_word() != 0) return 1;
  std::puts("Offline controls and stock online rules passed");
  return 0;
}
