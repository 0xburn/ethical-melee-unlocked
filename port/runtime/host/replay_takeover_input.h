// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace host {

// Replay ports identify fighters, not the viewer's physical sockets. The always-present
// keyboard fallback on P1 must not hide a live controller plugged into another socket.
inline int replay_takeover_source(int fighter, unsigned connected, unsigned keyboard) {
  if (fighter < 0 || fighter >= 4) return -1;
  const unsigned target = 1u << fighter;
  const unsigned controllers = connected & ~keyboard;
  if (controllers & target) return fighter;
  for (int port = 0; port < 4; ++port)
    if (controllers & (1u << port)) return port;
  if (connected & target) return fighter;
  for (int port = 0; port < 4; ++port)
    if (connected & (1u << port)) return port;
  return -1;
}

}  // namespace host
