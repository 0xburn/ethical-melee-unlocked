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
// The tiers are Slippi's (match-quality, 4.0); nothing here ends or changes a match, it only goes in the log.
struct Quality {
  static constexpr int kWarmup = 120, kWindow = 150;
  int next = 0, windows = 0, uneven = 0, stalled = 0, far = 0, slow = 0, worst_frame = 0;
  double start = 0, worst_depth = 0, worst_over = 0, depth_sum = 0;
  uint64_t stalls_at = 0; int samples = 0;
  // Every pass of a game frame: `behind` the newest frame this game has from everyone, `stalls` counted so far.
  void tick(int frame, double now, uint64_t stalls, int behind) {
    if (frame < kWarmup) return;
    if (!next) { next = kWarmup + kWindow; start = now; stalls_at = stalls; return; }
    if (frame < next) { depth_sum += std::clamp(behind, 0, 7); ++samples; return; }
    const double depth = samples ? depth_sum / samples : 0, over = (now - start) / (kWindow / 59.94) - 1.0;
    const uint64_t held = stalls - stalls_at;
    const bool s = held >= 5, d = depth >= 2.0, o = !s && over >= 0.1;   // a stall also makes the stretch long: counted once, as what it was
    ++windows; stalled += s; far += d; slow += o; uneven += s || d || o;
    if (depth > worst_depth) worst_depth = depth;
    if (over > worst_over) { worst_over = over; worst_frame = frame - kWindow; }
    next = frame + kWindow; start = now; stalls_at = stalls; depth_sum = 0; samples = 0;
  }
  std::string line() const {
    char out[320];
    std::snprintf(out, sizeof out, "netplay quality: %d of %d stretches (2.5 s each) uneven: %d stalled waiting for inputs, %d far apart (2+ frames ahead of their inputs), %d with a game too slow; worst: %.1f frames ahead, %.0f%% too long at frame %d",
                  uneven, windows, stalled, far, slow, worst_depth, worst_over * 100, worst_frame);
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
