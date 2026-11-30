// Calibration and binding capture for nine-byte GameCube adapter port reports.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>

namespace gc_report {
inline bool has_controller_data(const uint8_t* pad) {
  for (int i = 1; i < 9; ++i) if (pad[i]) return true;
  return false;
}

template<class Origin>
bool calibrate(const uint8_t* pad, Origin& origin) {
  if (!(pad[0] & 0x30)) { origin.set = false; return false; }
  if (!origin.set) {
    // A port can announce a controller before supplying any controller data.
    // Calibrating on that packet would leave both plugged triggers offset from zero.
    if (!has_controller_data(pad)) return false;
    origin = {true, pad[3], pad[4], pad[5], pad[6], pad[7], pad[8]};
  }
  return true;
}

inline bool trigger_moved(uint8_t travel, uint8_t baseline) {
  // Binding only. Leave gameplay travel and the physical click independent.
  return int(travel) - int(baseline) >= 24;
}
}
