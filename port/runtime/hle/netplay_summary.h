// Window-free match diagnostics. Frame samples use the game's observed ping.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
namespace slippi::diagnostics {
struct Samples {
  std::array<uint64_t, 2049> bins{};
  uint64_t count = 0, maximum = 0;
  void add(uint64_t n) { ++bins[std::min<uint64_t>(n, bins.size() - 1)]; ++count; maximum = std::max(maximum, n); }
  uint64_t percentile(unsigned p) const {
    if (!count) return 0;
    const auto rank = (count * p + 99) / 100;
    uint64_t sum = 0;
    for (size_t i = 0; i < bins.size(); ++i) if ((sum += bins[i]) >= rank) return i;
    return bins.size() - 1;
  }
};
// How the match felt, 2.5 s at a time once it has settled, and what made a stretch bad: the pads stopped coming
// (stalls), they come from far away (how many frames this game runs ahead of them), or a game was too slow for 60 Hz.
// The score is Slippi 4.0's own (match-quality): the worst of the three adds 4, 8 or 15 points for the stretch, a short
// stall 3, a real one 9, a healthy stretch takes 1 back, and Slippi ends a ranked match at 30. Here nothing ends or
// changes a match: it only goes in the log.
struct Quality {
  static constexpr int kWarmup = 120, kWindow = 150, kLate = 3600, kEnd = 30, kMinStall = 5;
  static constexpr double kMergeSeconds = 0.5;
  int next = 0, windows = 0, uneven = 0, stalled = 0, far = 0, slow = 0, worst_frame = 0;
  int debt = 0, worst_debt = 0, end_frame = 0, stall_events = 0;
  double start = 0, worst_depth = 0, worst_over = 0, depth_sum = 0, last_stall = -1;
  uint64_t stalls_seen = 0; int samples = 0, run = 0, window_events = 0, window_passes = 0;
  static int points(double v, double mild, double bad, double severe, double late) {
    return v >= severe * late ? 15 : v >= bad * late ? 8 : v >= mild * late ? 4 : -1;
  }
  // Every pass of a game frame: `behind` the newest frame this game has from everyone, `stalls` counted so far.
  void tick(int frame, double now, uint64_t stalls, int behind, int delay = 2) {
    const bool stall = stalls > stalls_seen;
    stalls_seen = stalls;
    depth_sum += std::clamp(behind - std::max(2 - delay, 0), 0, 8); ++samples;   // under 2 frames of delay is the player's choice
    if (stall) {
      if (frame <= kWarmup) return;
      ++window_passes;
      if (last_stall < 0 || now - last_stall > kMergeSeconds) run = 0;   // a spike halts, lets go and halts again: one event
      last_stall = now;
      if (++run == kMinStall) { ++window_events; ++stall_events; }
      return;
    }
    if (frame < kWarmup || (next && frame < next)) return;
    const double depth = samples ? depth_sum / samples : 0, over = next ? (now - start) / (kWindow / 59.94) - 1.0 : 0;
    const int events = window_events, passes = window_passes;
    const bool first = !next;
    next = frame - (frame - kWarmup) % kWindow + kWindow; start = now; depth_sum = 0; samples = 0; window_events = window_passes = 0;
    if (first) return;   // the first boundary only starts the clock
    const double late = frame > kLate ? 1.15 : 1.0;
    const int by_time = points(over, 0.1, 0.5, 0.75, late), by_depth = points(depth, 2.0, 3.0, 4.75, late),
              by_stall = events ? 9 : passes ? 3 : -1;
    debt = std::max(0, debt + std::max({by_time, by_depth, by_stall}));
    worst_debt = std::max(worst_debt, debt);
    if (debt >= kEnd && !end_frame) end_frame = frame;
    const bool s = events > 0, d = by_depth > 0, o = !s && by_time > 0;   // a stall also makes the stretch long: counted once, as what it was
    ++windows; stalled += s; far += d; slow += o; uneven += s || d || o;
    if (depth > worst_depth) worst_depth = depth;
    if (over > worst_over) { worst_over = over; worst_frame = frame - kWindow; }
  }
  std::string line() const {
    char out[420], ended[64] = "never at its limit";
    if (end_frame) std::snprintf(ended, sizeof ended, "a ranked match there would have ended at frame %d", end_frame);
    std::snprintf(out, sizeof out, "netplay quality: %d of %d stretches (2.5 s each) uneven: %d stalled waiting for inputs, %d far apart (2+ frames ahead of their inputs), %d with a game too slow; worst: %.1f frames ahead, %.0f%% too long at frame %d; Slippi's score %d of %d at worst, %d stall events, %s",
                  uneven, windows, stalled, far, slow, worst_depth, worst_over * 100, worst_frame, worst_debt, kEnd, stall_events, ended);
    return out;
  }
};
struct Summary {
  bool active = false;
  uint32_t frames = 0, max_rollback = 0;
  uint64_t held_up = 0, fell_behind = 0;
  Samples ping;
  Quality quality;
  std::string mode;
  void begin(int id, bool friends) {
    *this = {};
    active = true;
    mode = friends ? "friends" : id == 0 ? "ranked" : id == 1 ? "unranked" : id == 2 ? "direct" : id == 3 ? "teams" : "party";
  }
  std::string line(uint64_t rollbacks, uint64_t stalls, uint64_t desyncs, const char* result) const {
    char out[512];
    std::snprintf(out, sizeof out,
        "netplay summary: mode %s frames %u secs %.3f ping p50 %llu p95 %llu max %llu rollbacks %llu max-rollback %u stalls %llu held-up %llu fell-behind %llu desyncs %llu result %s",
        mode.c_str(), frames, frames / 60.0, (unsigned long long)ping.percentile(50), (unsigned long long)ping.percentile(95),
        (unsigned long long)ping.maximum, (unsigned long long)rollbacks, max_rollback, (unsigned long long)stalls,
        (unsigned long long)held_up, (unsigned long long)fell_behind, (unsigned long long)desyncs, result);
    return out;
  }
};
} // namespace slippi::diagnostics
