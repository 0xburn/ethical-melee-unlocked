// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <atomic>
#include <cstdlib>
#include <string>
#include <string_view>

namespace squad_stage_rules {
inline std::atomic<bool> enabled{true};
inline std::atomic<int> online_match{-1}; // -1: no confirmed online setup

inline int environment_override() {
  static const int override_value = [] {
    const char* value = std::getenv("MELEE_STAGE_EXPANSION");
    return value && *value ? int(*value != '0') : -1;
  }();
  return override_value;
}

inline bool configured() {
  const int override_value = environment_override();
  return override_value >= 0 ? override_value != 0 : enabled.load(std::memory_order_relaxed);
}

// The first hex digit identifies the stage rule in the existing 64-digit Squad budget envelope.
// The caller hashes the disc budget and the rule under the new domain before tagging. Old clients
// still format the same envelope, but cannot agree with the new confirmed setup.
inline constexpr std::string_view kBudgetDomain = "mu-squad-stage-rules-v1";

inline bool valid_digest(std::string_view digest) {
  if (digest.size() != 64) return false;
  for (char c : digest) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  return true;
}

inline std::string tag_digest(std::string digest, bool expansion) {
  if (!valid_digest(digest)) return {};
  digest[0] = expansion ? 'e' : 'd';
  return digest;
}

inline int from_budget(std::string_view digest) {
  if (!valid_digest(digest)) return -1;
  return digest[0] == 'e' ? 1 : digest[0] == 'd' ? 0 : -1;
}

inline bool effective() {
  const int matched = online_match.load(std::memory_order_relaxed);
  return matched >= 0 ? matched != 0 : configured();
}
} // namespace squad_stage_rules
