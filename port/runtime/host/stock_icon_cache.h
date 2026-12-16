// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <chrono>

namespace host::stock_icon_cache {
// Failed reads may be transient (the disc can still be opening). Cache successful
// assets at the call site and throttle failures so an unavailable icon is cheap per frame.
class Retry {
 public:
  using Clock = std::chrono::steady_clock;

  bool try_now(Clock::time_point now = Clock::now()) {
    if (now < next_) return false;
    next_ = now + std::chrono::seconds(1);
    return true;
  }

 private:
  Clock::time_point next_ = Clock::time_point::min();
};
}  // namespace host::stock_icon_cache
