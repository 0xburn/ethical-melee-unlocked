// Slippi Free Ranked Day countdown helper.
// Uses the same 4-day UTC cycle as Slippi Launcher (ranked_status.tsx):
// anchor 2024-04-15 08:00:00 UTC (Unix 1713168000), active for 24 hours every 4 days.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>

namespace slippi::ranked_day {

constexpr int64_t kAnchorUtc = 1713168000;   // 2024-04-15T08:00:00Z
constexpr int64_t kDaySeconds = 86400;
constexpr int64_t kCycleDays = 4;

struct Status {
  bool active = false;
  int64_t seconds_remaining = 0;   // active: time until it ends; inactive: time until it starts
};

inline Status status_at(int64_t now_utc) {
  const int64_t delta = now_utc - kAnchorUtc;
  int64_t days_since = delta / kDaySeconds;
  if (delta < 0 && (delta % kDaySeconds) != 0) --days_since;
  const int64_t day_in_cycle = ((days_since % kCycleDays) + kCycleDays) % kCycleDays;
  if (day_in_cycle == 0) {
    const int64_t end_utc = kAnchorUtc + (days_since + 1) * kDaySeconds;
    return {true, end_utc > now_utc ? end_utc - now_utc : 0};
  }
  const int64_t next_start_utc = kAnchorUtc + (days_since + (kCycleDays - day_in_cycle)) * kDaySeconds;
  return {false, next_start_utc > now_utc ? next_start_utc - now_utc : 0};
}

inline Status now() {
  return status_at((int64_t)std::time(nullptr));
}

inline std::string format_duration(int64_t seconds) {
  if (seconds < 60) return "<1m";
  const int64_t total_minutes = seconds / 60;
  const int64_t days = total_minutes / (60 * 24);
  const int64_t hours = (total_minutes / 60) % 24;
  const int64_t mins = total_minutes % 60;
  char buf[48];
  if (days > 0) std::snprintf(buf, sizeof buf, "%lldd %lldh", (long long)days, (long long)hours);
  else if (hours > 0) std::snprintf(buf, sizeof buf, "%lldh %lldm", (long long)hours, (long long)mins);
  else std::snprintf(buf, sizeof buf, "%lldm", (long long)mins);
  return buf;
}

inline std::string short_label(const Status& s) {
  return s.active ? ("Free " + format_duration(s.seconds_remaining) + " left")
                  : ("Free in " + format_duration(s.seconds_remaining));
}

inline std::string card_sublabel(const Status& s) {
  return s.active ? (format_duration(s.seconds_remaining) + " left")
                  : ("in " + format_duration(s.seconds_remaining));
}

}  // namespace slippi::ranked_day
