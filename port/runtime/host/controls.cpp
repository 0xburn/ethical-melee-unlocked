// SPDX-License-Identifier: GPL-2.0-or-later
#include "controls.h"
#include "../abi/mu_controls.h"
#include "gameplay_policy.h"
#include "lcancel.h"
#include "slippi_online.h"
#include <mutex>
#include <atomic>

namespace controls {
namespace {
Settings g_settings;
std::mutex g_mutex;
std::atomic<bool> g_engine{false};
unsigned own_bits_locked() {
  const Settings& s = g_settings;
  unsigned bits = 0;
  if (s.tapjump_off) bits |= MU_CONTROL_TAPJUMP_OFF;
  if (s.tilt_stick) bits |= MU_CONTROL_TILT_STICK;
  if (s.tilt_dash_attack) bits |= MU_CONTROL_TILT_DASH_ATTACK;
  if (s.tilt_item_tilt_throw) bits |= MU_CONTROL_TILT_ITEM_TILT_THROW;
  if (s.melee103) bits |= MU_CONTROL_20XX103;
  return mu_controls_normalize(bits);
}

}
Settings settings() { std::lock_guard<std::mutex> lk(g_mutex); return g_settings; }
void set_settings(const Settings& s) { std::lock_guard<std::mutex> lk(g_mutex); g_settings = s; }
unsigned own_bits() {
  std::lock_guard<std::mutex> lk(g_mutex);
  return own_bits_locked();
}
void set_engine_supported(bool on) { g_engine.store(on, std::memory_order_relaxed); }
bool engine_supported() { return g_engine.load(std::memory_order_relaxed); }
uint32_t match_word() {
  if (!engine_supported() || host::gameplay::vanilla_only()) return 0;
  if (slippi::online::session_mode() >= 0) return 0;
  // Offline the automatic L-cancel bit rides along too, so Start + D-pad Right can turn it off in a match.
  unsigned bits = own_bits() & MU_CONTROL_GAME_BITS;
  if (lcancel::automatic_enabled()) bits |= MU_CONTROL_AUTO_LCANCEL;
  return bits * 0x01010101u;
}

std::string describe(unsigned bits) {
  std::string out;
  auto add = [&](const char* s) { if (!out.empty()) out += ", "; out += s; };
  if (bits & MU_CONTROL_TAPJUMP_OFF) add("Tap jump off");
  if (bits & MU_CONTROL_TILT_STICK) {
    std::string tilt = "Tilt stick";
    std::string sub;
    if (bits & MU_CONTROL_TILT_DASH_ATTACK) sub = "dash attack";
    if (bits & MU_CONTROL_TILT_ITEM_TILT_THROW) sub += sub.empty() ? "light throws" : ", light throws";
    if (!sub.empty()) tilt += " (" + sub + ")";
    add(tilt.c_str());
  }
  if (bits & MU_CONTROL_AUTO_LCANCEL) add("Auto L-cancel");
  if (bits & MU_CONTROL_20XX103) add("20XX Melee 1.03");
  return out.empty() ? std::string("default controls") : out;
}

}  // namespace controls
