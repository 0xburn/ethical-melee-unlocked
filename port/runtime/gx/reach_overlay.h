// Native, display-only Bubble Theory. The renderer never reads live game memory.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../abi/mu_reach_snapshot.h"
#include "../../app/melee_reach/core/reach.h"
#include <cstdint>
#include <memory>

namespace gx::reach_overlay {

struct Options {
  bool enabled = false, legend = true;
  int mode = REACH_RISK, frames = 7, attacks = REACH_BOTH, ports = 15, opacity = 100;
};

struct Ticket;
using Picture = std::shared_ptr<const Ticket>;
using Read = int (*)(MuReachSnapshot*);

// Simulation thread. Prepare on first draw and capture at picture handoff.
void set_available(bool supported);
void prepare(Read read);
Picture capture(Read read, uint64_t sequence, bool discontinuous);

// UI thread. A separate settings-only process need not have loaded a game yet.
bool module_outdated();
// Build the legend with the other widgets. Collect range geometry once the
// game scene has been recorded, immediately before drawing the UI.
bool pending();
void finish();
void shutdown();
void draw(const Options& options, const Picture& picture, float x, float y, float w, float h, float widen);

}  // namespace gx::reach_overlay
