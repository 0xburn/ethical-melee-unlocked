// Pure transformations shared by the native renderer and its tests.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "reach_overlay.h"
#include "reach_picks.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace gx::reach_overlay {

// Only the choices affecting computation travel to the worker.
constexpr unsigned attacks_shift = 5, ports_shift = 7;
constexpr unsigned custom_bit = 1u << 11;
inline unsigned encode(const Options& o) {
  return o.enabled && o.ports
      ? unsigned(o.frames | (o.attacks << attacks_shift) | (o.ports << ports_shift)) | (o.custom ? custom_bit : 0) : 0;
}

// Layer 0..3 holds the main fighters, 4..7 their live partners. Both
// Climbers get their own reach and target, but share a port color and toggle.
inline int port_of(int slot) { return slot % MU_REACH_PORTS; }

inline const MuReachFighter& fighter(const MuReachFrame& frame, int slot) {
  return slot < MU_REACH_PORTS ? frame.match.fighters[slot] : frame.partners[port_of(slot)];
}

inline bool can_attack(const MuReachFighter& p) {
  return p.present && reach_supported(p.kind);
}

inline ReachQuery query(const MuReachFrame& frame, int slot, unsigned config) {
  const auto& state = frame.match;
  const auto& p = fighter(frame, slot);
  ReachQuery q{};
  q.attacker = {float(p.kind), float(p.motion), p.frame, p.x, p.y, p.facing,
                float(p.grounded), p.vx, p.vy, p.ground_vx, float(p.jumps), p.percent, p.hitlag, p.stun};
  q.defenderCharacter = -1;
  float nearest = std::numeric_limits<float>::infinity();
  for (int other = 0; other < MU_REACH_FIGHTERS; ++other) {
    if (port_of(other) == port_of(slot)) continue;
    const auto& opponent = fighter(frame, other);
    if (!opponent.present || (state.teams && opponent.team == p.team)) continue;
    const float dx = opponent.x - p.x, dy = opponent.y - p.y;
    const float distance = dx * dx + dy * dy;
    if (distance < nearest) {
      nearest = distance;
      q.defenderCharacter = float(opponent.kind);
      q.defenderPercent = opponent.percent;
    }
  }
  q.stage = float(state.stage);
  q.frames = float(config & 31);
  q.mode = REACH_TIME;
  unsigned attacks = (config >> attacks_shift) & REACH_BOTH;
  // The joint Squall Hammer starts at Popo. A missing, distant or stunned
  // Nana leaves the slower solo version. Keep this out of saved preferences.
  if (slot < MU_REACH_PORTS && p.kind == 10) {
    const auto& nana = frame.partners[slot];
    const float dx = nana.x - p.x, dy = nana.y - p.y;
    if (nana.present && nana.kind == 11 && nana.hitlag <= 0 && nana.stun <= 0 &&
        dx * dx + dy * dy < 400.0f) attacks |= REACH_PAIRED;
  }
  q.attacks = float(attacks);
  q.port = float(port_of(slot) + 1);
  q.left = state.left; q.right = state.right;
  q.top = state.top; q.bottom = state.bottom;
  return q;
}

// The native renderers can stall on dynamic ImGui textures. Instead, sample
// the soft fill once per world unit, share mesh vertices between cells and
// let the GPU interpolate. The independent vector boundary stays sharp.
using Pixels = std::array<uint32_t, REACH_WIDTH * REACH_HEIGHT>;
using Paths = std::array<float, REACH_PATH_FLOATS>;
struct Vertex { int16_t x, y; uint32_t rgba; };
struct Map {
  std::vector<Vertex> vertices;
  std::vector<uint16_t> indices;
  std::vector<float> paths;
};

// Alpha-weighted 2x2 box filter, returning straight RGBA. A transparent
// neighbour should soften an edge without pulling its color towards black.
inline uint32_t sample(const uint32_t* p) {
  const uint32_t a = p[0], b = p[1], c = p[REACH_WIDTH], d = p[REACH_WIDTH + 1];
  if (!((a | b | c | d) >> 24)) return 0;
  if (a == b && a == c && a == d) return a;
  const unsigned sum = (a >> 24) + (b >> 24) + (c >> 24) + (d >> 24);
  auto channel = [&](unsigned shift) {
    auto contribution = [shift](uint32_t v) { return ((v >> shift) & 255) * (v >> 24); };
    return ((contribution(a) + contribution(b) + contribution(c) + contribution(d) + sum / 2) / sum) << shift;
  };
  return channel(0) | channel(8) | channel(16) | ((sum + 2) / 4 << 24);
}

inline void mesh(Map& map, const Pixels& pixels) {
  // Include a transparent ring for a soft falloff at the edge of the grid.
  constexpr int cols = REACH_WIDTH / 2 + 2, rows = REACH_HEIGHT / 2 + 2;
  static_assert(cols * rows < 65535, "Each fill fits in one 16-bit ImGui draw");
  struct Node { uint32_t color; uint16_t index; };
  Node row[2][cols]{};
  for (int y = 1; y < rows; ++y) {
    auto* above = row[1 - (y & 1)];
    auto* current = row[y & 1];
    current[0] = {};
    for (int x = 1; x < cols; ++x) {
      auto& a = above[x - 1];
      auto& b = above[x];
      auto& c = current[x];
      auto& d = current[x - 1];
      c = {};
      if (x + 1 < cols && y + 1 < rows)
        c.color = sample(&pixels[(y - 1) * 2 * REACH_WIDTH + (x - 1) * 2]);
      if (!((a.color | b.color | c.color | d.color) >> 24)) continue;
      const auto tint = std::max({a.color, b.color, c.color, d.color}) & 0xffffff;
      auto vertex = [&](Node& node, int col, int line) {
        if (!node.index) {
          map.vertices.push_back({int16_t(2 * col - 1), int16_t(2 * line - 1),
                                  node.color >> 24 ? node.color : tint});
          node.index = uint16_t(map.vertices.size());
        }
        return uint16_t(node.index - 1);
      };
      const auto i = vertex(a, x - 1, y - 1), j = vertex(b, x, y - 1);
      const auto k = vertex(c, x, y), l = vertex(d, x - 1, y);
      map.indices.insert(map.indices.end(), {i, j, k, i, k, l});
    }
  }
}

inline Map render_map(const ReachQuery& q, Pixels& pixels, Paths& paths, MuReachKnockback kb = {},
                      const Picks* picks = nullptr) {
  Map map;
  auto* rgba = reinterpret_cast<unsigned char*>(pixels.data());
  const auto id = Picks::fighter(int(q.attacker.character));
  if (picks && (id < 0 || id >= Picks::count)) return map;
  if (!reach_render_filtered(&q, rgba, nullptr, kb.x, kb.y, picks ? &picks->masks[id] : nullptr)) return map;
  const int used = reach_paint(rgba, int(q.mode), paths.data());
  if (used > 0 && used <= REACH_PATH_FLOATS) map.paths.assign(paths.begin(), paths.begin() + used);
  mesh(map, pixels);
  return map;
}

struct Projection {
  const MuReachSnapshot& s;
  float cx, cy, sx, sy;

  Projection(const MuReachSnapshot& state, float x, float y, float w, float h, float widen)
      : s(state), cx(x + w * .5f), cy(y + h * .5f), sx(0), sy(0) {
    if (s.orthographic) {
      if (!(s.ortho_right > s.ortho_left && s.ortho_top > s.ortho_bottom)) return;
      sx = w / (s.ortho_right - s.ortho_left);
      sy = -h / (s.ortho_top - s.ortho_bottom);
      cx = x - sx * s.ortho_left;
      cy = y - sy * s.ortho_top;
    } else if (s.fov > 1 && s.fov < 170 && s.aspect > 0 && widen > 0) {
      const float half = .5f / std::tan(s.fov * (3.14159265f / 360));
      sx = w * half * widen / s.aspect;
      sy = -h * half;
    }
  }

  // Melee's stage plane is z=0. Project each corner to preserve perspective
  // during pans and free camera rotation. Reject points behind the eye.
  template<class Point> bool project(float x, float y, Point& point) const {
    const auto& v = s.view;
    const float depth = s.orthographic ? 1 : -(v[2][0] * x + v[2][1] * y + v[2][3]);
    if (!(depth > .01f && sx > 0 && sy < 0)) return false;
    point.x = cx + sx * (v[0][0] * x + v[0][1] * y + v[0][3]) / depth;
    point.y = cy + sy * (v[1][0] * x + v[1][1] * y + v[1][3]) / depth;
    return std::isfinite(point.x) && std::isfinite(point.y);
  }
};

// Reuse at most one immediately preceding picture while a new map is being
// computed. A cut, a new action, a turn, a hit or a change of target breaks it.
inline bool adjacent(const ReachQuery& a, const ReachQuery& b,
                     MuReachKnockback old_kb = {}, MuReachKnockback new_kb = {}) {
  const auto& p = a.attacker;
  const auto& q = b.attacker;
  return old_kb.x == new_kb.x && old_kb.y == new_kb.y &&
      a.stage == b.stage && a.attacks == b.attacks && a.defenderCharacter == b.defenderCharacter &&
      a.defenderPercent == b.defenderPercent && p.character == q.character &&
      p.action == q.action && p.facing == q.facing && p.grounded == q.grounded &&
      p.jumps == q.jumps && p.percent == q.percent && p.hitlag == q.hitlag &&
      p.hitstun == q.hitstun && q.frame >= p.frame && q.frame <= p.frame + 2 &&
      std::abs(p.x - q.x) < 5 && std::abs(p.y - q.y) < 5;
}

}  // namespace gx::reach_overlay
