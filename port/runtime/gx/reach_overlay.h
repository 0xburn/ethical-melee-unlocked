// Native, display-only Bubble Theory. The renderer never reads live game memory.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../abi/mu_reach_snapshot.h"
#include "../../app/melee_reach/core/reach.h"
#include <cstdint>
#include <memory>

namespace gx::reach_overlay {

struct Picks;
struct Options {
  bool enabled = false, legend = true;
  int frames = 11, attacks = REACH_BOTH, ports = 15, opacity = 100;
  bool custom = false;
  std::shared_ptr<const Picks> picks;
};

struct Ticket;
using Picture = std::shared_ptr<const Ticket>;
using Read = int (*)(MuReachFrame*);

// Simulation thread. Prepare on first draw and capture at picture handoff.
void set_available(bool supported);
void prepare(Read read);
Picture capture(Read read, uint64_t sequence, bool discontinuous);

// UI thread. A separate settings-only process need not have loaded a game yet.
bool module_outdated();
int first_fighter(const Picture& picture, int ports);
// Build the legend with the other widgets. Collect range geometry once the
// game scene has been recorded, immediately before drawing the UI.
bool pending();
void finish();
void shutdown();
void draw(const Options& options, const Picture& picture, float x, float y, float w, float h, float widen);

}  // namespace gx::reach_overlay
