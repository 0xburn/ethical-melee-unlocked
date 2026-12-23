// Runs against the real CPU maps and ImGui draw lists without opening a window.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "reach_map.h"
#include "gx_core.h"
#include <imgui.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace {
using namespace gx::reach_overlay;

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #test); std::abort(); } } while (false)

MuReachFrame match() {
  MuReachFrame frame{};
  auto& s = frame.match;
  s.fov = 90; s.aspect = 2;
  s.view[0][0] = s.view[1][1] = s.view[2][2] = 1;
  s.view[2][3] = -100;
  s.stage = 31;
  s.left = -224; s.right = 224; s.top = 200; s.bottom = -108;
  s.fighters[0] = {1, 0, 1, 14, 1, -12, 0, 1, 1, 2, 0, 0, 0, 0, 0, 0};
  s.fighters[1] = {1, 1, 18, 14, 1, 18, 0, -1, 1, 2, 0, 0, 0, 87, 0, 0};
  return frame;
}

void projection() {
  auto s = match().match;
  ImVec2 p;
  auto close = [](float a, float b) { return std::abs(a - b) < .01f; };
  Projection perspective(s, 10, 20, 800, 400, 1);
  CHECK(perspective.project(10, 20, p) && close(p.x, 430) && close(p.y, 180));
  Projection wide(s, 10, 20, 1000, 400, .8f);
  CHECK(wide.project(10, 20, p) && close(p.x, 530) && close(p.y, 180));
  s.view[0][3] = 15;
  s.view[2][0] = .5f;
  CHECK(perspective.project(100, 5, p) && close(p.x, 870) && close(p.y, 200));
  CHECK(!perspective.project(200, 5, p)); // at the eye
  s = match().match;
  s.orthographic = 1;
  s.ortho_left = -100; s.ortho_top = 70; s.ortho_right = 100; s.ortho_bottom = -30;
  Projection ortho(s, 10, 20, 800, 400, .8f);
  CHECK(ortho.project(0, 0, p) && close(p.x, 410) && close(p.y, 300));
  s.ortho_left = s.ortho_right;
  CHECK(!Projection(s, 0, 0, 1, 1, 1).project(0, 0, p));
}

void inputs() {
  auto s = match();
  Options o;
  CHECK(encode(o) == 0);
  CHECK(o.frames == 11);
  o.enabled = true; o.frames = 30; o.attacks = REACH_GRABS; o.ports = 8;
  s.match.fighters[2] = s.match.fighters[1];
  s.match.fighters[2].x = -10; s.match.fighters[2].team = 0; s.match.fighters[2].percent = 19;
  const auto any = query(s, 0, encode(o));
  CHECK(any.defenderPercent == 19 && any.stage == 31 && any.attacker.jumps == 2);
  CHECK(any.mode == REACH_TIME && any.frames == 30 && any.attacks == REACH_GRABS);
  CHECK(any.left == -224 && any.bottom == -108 && query(s, 3, encode(o)).port == 4);
  s.match.teams = 1;
  const auto teams = query(s, 0, encode(o));
  CHECK(teams.defenderCharacter == 18 && teams.defenderPercent == 87);
  s.match.fighters[1].present = 0;
  const auto solo = query(s, 0, encode(o));
  CHECK(solo.defenderCharacter == -1 && solo.defenderPercent == 0);
  auto next = teams;
  ++next.attacker.frame; next.attacker.x += 2;
  CHECK(adjacent(teams, next));
  CHECK(!adjacent(teams, next, {1, 2}, {1, 1}));
  CHECK(!adjacent(teams, next, {1, 2}, {0, 2}));
  next.attacker.facing = -1; CHECK(!adjacent(teams, next));
  next = teams; next.attacker.hitlag = 1; CHECK(!adjacent(teams, next));
  next = teams; ++next.defenderPercent; CHECK(!adjacent(teams, next));
  next = teams; next.attacker.x += 50; CHECK(!adjacent(teams, next));
  next = teams; ++next.attacker.action; CHECK(!adjacent(teams, next));
}

void partners() {
  auto s = match();
  Options o;
  o.enabled = true; o.ports = 1;
  s.match.fighters[0].kind = 10; // Popo
  auto& nana = s.partners[0];
  nana = s.match.fighters[0];
  nana.kind = 11;
  nana.x = -9;
  nana.percent = 23;
  nana.jumps = 1;
  auto other = query(s, 1, encode(o));
  CHECK(other.defenderCharacter == 11 && other.defenderPercent == 23);
  // Both Climbers must target the opponent even in free-for-all.
  const auto pair = query(s, 0, encode(o));
  CHECK(pair.defenderCharacter == 18 && pair.attacks == (REACH_BOTH | REACH_PAIRED));
  nana.hitlag = 1;
  CHECK(!adjacent(pair, query(s, 0, encode(o))));
  nana.hitlag = 0;
  nana.stun = 3;
  CHECK(query(s, 0, encode(o)).attacks == REACH_BOTH);
  nana.stun = 0;
  nana.x = s.match.fighters[0].x + 12;
  nana.y = s.match.fighters[0].y + 16;
  CHECK(query(s, 0, encode(o)).attacks == REACH_BOTH); // exactly 20 units
  nana.y -= .1f;
  CHECK(query(s, 0, encode(o)).attacks == pair.attacks);
  auto partner = query(s, 4, encode(o));
  CHECK(partner.port == 1 && partner.attacker.character == 11 && partner.attacker.jumps == 1);
  CHECK(partner.attacks == REACH_BOTH);
  CHECK(partner.defenderCharacter == 18 && partner.defenderPercent == 87);
  s.match.teams = 1;
  s.match.fighters[1].team = 0;
  CHECK(query(s, 4, encode(o)).defenderCharacter == -1);
  s.match.teams = 0;
  nana.present = 0;
  CHECK(query(s, 0, encode(o)).attacks == REACH_BOTH);
  CHECK(query(s, 1, encode(o)).defenderCharacter == 10);
  // The active fighter replaces the old one on a transformation.
  s.match.fighters[1].kind = 19;
  auto zelda = query(s, 1, encode(o));
  s.match.fighters[1].kind = 7;
  CHECK(!adjacent(zelda, query(s, 1, encode(o))));
}

void mesh_samples() {
  auto pixels = std::make_unique<Pixels>();
  Map blank;
  mesh(blank, *pixels);
  CHECK(blank.vertices.empty() && blank.indices.empty());
  // A single bright pixel contributes one quarter alpha, even at a grid corner.
  (*pixels)[0] = 0xff80aaff;
  CHECK(sample(pixels->data()) == 0x4080aaff);
  Map sparse;
  mesh(sparse, *pixels);
  CHECK(sparse.vertices.size() == 9 && sparse.indices.size() == 24);
  for (auto v : sparse.vertices) CHECK((v.rgba & 0xffffff) == 0x80aaff);
  pixels->fill(0xc0665544);
  Map full;
  mesh(full, *pixels);
  CHECK(full.vertices.size() == (REACH_WIDTH / 2 + 2) * (REACH_HEIGHT / 2 + 2));
  CHECK(full.indices.size() == 6 * (REACH_WIDTH / 2 + 1) * (REACH_HEIGHT / 2 + 1));
  for (auto index : full.indices) CHECK(index < full.vertices.size());
}

int selected_move(const unsigned char* detail) {
  return detail[2] | ((detail[3] & 1) << 8) | ((detail[3] & 16) << 5);
}

void timing_colors() {
  auto s = match();
  auto image = std::make_unique<Pixels>();
  auto details = std::make_unique<Pixels>();
  auto* pixels = reinterpret_cast<unsigned char*>(image->data());
  auto* cells = reinterpret_cast<unsigned char*>(details->data());
  Options o;
  o.enabled = true;
  for (int mask : {REACH_STRIKES, REACH_GRABS}) {
    o.attacks = mask;
    auto q = query(s, 0, encode(o));
    CHECK(q.mode == REACH_TIME && q.frames == 11);
    CHECK(reach_render(&q, pixels, cells));
    int count = 0;
    for (size_t i = 0; i < image->size(); ++i) {
      const auto* c = pixels + 4 * i;
      const auto* d = cells + 4 * i;
      if (!d[0]) continue;
      ++count;
      const int rgb = (c[0] << 16) | (c[1] << 8) | c[2];
      CHECK(rgb == (mask == REACH_STRIKES ? 0xff7998 : 0xbe91ff));
      CHECK(d[0] == d[1]); // Earliest contact always sets the color.
      CHECK(c[3] == 240 - 208 * (d[0] - 1) / 10);
    }
    CHECK(count > 0);
  }
}

void falco_reflector() {
  // Recorded below the left edge of Final Destination on aerial shine
  // frame three. Jump on the next tick and input up air four ticks later.
  auto s = match();
  s.match.stage = 32;
  auto& falco = s.match.fighters[0];
  falco = {1, 0, 22, 365, 3, -103.19503f, -32.1699f, -1, 0, 1, -.355f, 0, 0, 0, 0, 0};
  Options o;
  o.enabled = true; o.frames = 16;
  auto image = std::make_unique<Pixels>();
  auto details = std::make_unique<Pixels>();
  auto* cells = reinterpret_cast<unsigned char*>(details->data());
  auto highest = [&]() {
    const auto q = query(s, 0, encode(o));
    CHECK(reach_render(&q, reinterpret_cast<unsigned char*>(image->data()), cells));
    for (int i = 0; i < int(details->size()); ++i) if (cells[i * 4]) return i;
    return -1;
  };
  const int index = highest();
  CHECK(index >= 0);
  const auto* tip = cells + 4 * index;
  CHECK(tip[1] == 16 && selected_move(tip) == 68);
  const float height = REACH_TOP - (index / REACH_WIDTH + .5f) * .5f;
  // Native f12 kick reaches 23.4185 above the fighter after a 38.544 rise.
  CHECK(std::abs(height - 61.9625f) <= .5f);
  falco.jumps = 0;
  CHECK(highest() == -1);
}

void puff_hitstun() {
  // Native Final Destination trace. With nine ticks of hitstun remaining,
  // Down B on +8 is ignored. On +9 Rest is active at (-97.005, 6.695).
  auto s = match();
  s.match.stage = 32;
  s.match.fighters[0] = {1, 0, 15, 87, 24, -90.394279f, 12.011514f, 1, 0, 5,
                         0, -1.3f, 0, 17, 0, 9};
  s.match.fighters[1].kind = 22;
  s.match.fighters[1].percent = 0;
  auto& kb = s.knockback[0];
  kb = {-.917941f, .886445f};
  Options o;
  o.enabled = true; o.frames = 8;
  auto image = std::make_unique<Pixels>();
  auto paths = std::make_unique<Paths>();
  CHECK(render_map(query(s, 0, encode(o)), *image, *paths, kb).paths.empty());
  o.frames = 9;
  const auto q = query(s, 0, encode(o));
  const auto map = render_map(q, *image, *paths, kb);
  CHECK(!map.paths.empty());
  CHECK(map.paths != render_map(q, *image, *paths).paths);
  auto details = std::make_unique<Pixels>();
  auto* cells = reinterpret_cast<unsigned char*>(details->data());
  CHECK(reach_render_motion(&q, reinterpret_cast<unsigned char*>(image->data()), cells, kb.x, kb.y));
  float x = 0, y = 0;
  int count = 0;
  for (int i = 0; i < int(details->size()); ++i) {
    const auto* d = cells + 4 * i;
    if (!d[0]) continue;
    CHECK(d[1] == 9 && selected_move(d) == 372);
    x += REACH_LEFT + (i % REACH_WIDTH + .5f) * .5f;
    y += REACH_TOP - (i / REACH_WIDTH + .5f) * .5f;
    ++count;
  }
  CHECK(count > 0);
  // The active volume is about 0.5 units ahead and 5 above Puff's feet.
  CHECK(std::abs(q.attacker.x + x / count - (-97.005f + .5f)) <= .5f);
  CHECK(std::abs(q.attacker.y + y / count - (6.695f + 5.f)) <= .5f);
}

void sheik_boost_grab() {
  // Captured on Final Destination after 44 forward dash/run ticks.
  // Sheik can catch stationary Fox with a third-tick dash attack cancel.
  auto s = match();
  s.match.stage = 32;
  s.match.fighters[0] = {1, 0, 7, 21, .161769f, 17.399981f, .0001f, 1, 1, 2, 1.8f, 0, 1.8f, 0, 0, 0};
  s.match.fighters[1] = {1, 1, 1, 14, 1, 60, .0001f, -1, 1, 2, 0, 0, 0, 0, 0, 0};
  Options o;
  o.enabled = true; o.frames = 12; o.attacks = REACH_GRABS; o.ports = 1;
  auto image = std::make_unique<Pixels>();
  auto details = std::make_unique<Pixels>();
  auto paths = std::make_unique<Paths>();
  auto q = query(s, 0, encode(o));
  auto* cells = reinterpret_cast<unsigned char*>(details->data());
  CHECK(reach_render(&q, reinterpret_cast<unsigned char*>(image->data()), cells));
  bool last_tick = false;
  for (size_t i = 0; i < details->size(); ++i) {
    const auto* d = cells + 4 * i;
    if (d[1] == 12 && selected_move(d) == REACH_BOOST_GRAB) last_tick = true;
  }
  CHECK(last_tick);
  CHECK(!render_map(q, *image, *paths).vertices.empty());
  auto& p = s.match.fighters[0];
  p.motion = 50; p.frame = 3; p.x = 30.160522f; p.vx = p.ground_vx = 3.386422f;
  o.frames = 7;
  CHECK(render_map(query(s, 0, encode(o)), *image, *paths).paths.empty());
  o.frames = 8;
  CHECK(!render_map(query(s, 0, encode(o)), *image, *paths).paths.empty());
  p.frame = 4;
  CHECK(render_map(query(s, 0, encode(o)), *image, *paths).paths.empty());
}

void check_map(const ReachQuery& q) {
  auto image = std::make_unique<Pixels>();
  auto paths = std::make_unique<Paths>();
  const auto map = render_map(q, *image, *paths);
  CHECK(!map.paths.empty() && map.paths.size() <= REACH_PATH_FLOATS);
  for (size_t i = 0; i < map.paths.size();) {
    CHECK(i + 2 <= map.paths.size());
    const int count = int(map.paths[i + 1]);
    i += 2;
    CHECK(count >= 3 && size_t(count) <= (map.paths.size() - i) / 2);
    for (int j = 0; j < count; ++j) {
      const float x = map.paths[i++], y = map.paths[i++];
      CHECK(x >= -2 && x <= REACH_WIDTH + 2 && y >= -2 && y <= REACH_HEIGHT + 2);
    }
  }
  CHECK(map.indices.empty() == map.vertices.empty());
  CHECK(map.indices.size() % 6 == 0);
  for (auto index : map.indices) CHECK(index < map.vertices.size());
  CHECK(!map.vertices.empty());
}

MuReachFrame source = match();
int reads = 0;
int read(MuReachFrame* out) {
  ++reads;
  *out = source;
  return 2;
}

int vertices(const Options& o, const Picture& picture, unsigned required_ports = 0, bool crowded = false) {
  ImGui::NewFrame();
  if (crowded) {
    // Simulate other overlays occupying almost all of a 16-bit draw command.
    auto* list = ImGui::GetBackgroundDrawList();
    for (int i = 0; i < 16000; ++i) list->AddRectFilled({1,1}, {2,2}, IM_COL32_WHITE);
  }
  draw(o, picture, 10, 20, 800, 400, 1);
  ImGui::Render();
  const auto* data = ImGui::GetDrawData();
  if (pending() && !o.legend && !crowded) CHECK(data->TotalVtxCount == 0);
  finish();
  CHECK(!pending());
  const auto count = data->TotalVtxCount;
  finish();
  CHECK(data->TotalVtxCount == count);
  bool offset = false;
  unsigned shown = 0;
  for (const auto* list : data->CmdLists) {
    for (const auto& vertex : list->VtxBuffer) {
      if (vertex.col == IM_COL32(255,121,152,255)) shown |= 1;
      if (vertex.col == IM_COL32(98,181,255,255)) shown |= 2;
      if (vertex.col == IM_COL32(255,219,104,255)) shown |= 4;
      if (vertex.col == IM_COL32(84,230,170,255)) shown |= 8;
    }
    for (const auto& cmd : list->CmdBuffer) {
      offset |= cmd.VtxOffset > 0;
      for (unsigned i = 0; i < cmd.ElemCount; ++i)
        CHECK(cmd.VtxOffset + list->IdxBuffer[int(cmd.IdxOffset + i)] < unsigned(list->VtxBuffer.Size));
    }
  }
  if (crowded && sizeof(ImDrawIdx) == 2) CHECK(offset);
  return (shown & required_ports) == required_ports ? data->TotalVtxCount : 0;
}

void renderer() {
  Options o;
  prepare(read);
  CHECK(!capture(read, 1, false) && !reads);
  o.enabled = true; o.legend = false;
  CHECK(!vertices(o, {}));
  CHECK(!capture(nullptr, 2, false));
  CHECK(!reads);
  gx::Frame frame;
  // Inputs change after the first draw. Discard that work at handoff.
  source.match.fighters[0].kind = 0;
  prepare(read);
  source = match();
  frame.reach = capture(read, 3, false);
  CHECK(frame.reach && reads == 2);
  // The render thread sees the captured picture even after the game changes.
  source = {};
  const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  int vtx;
  while (!(vtx = vertices(o, frame.reach, 3))) {
    CHECK(std::chrono::steady_clock::now() < until);
    std::this_thread::yield();
  }
  o.legend = true;
  CHECK(vertices(o, frame.reach) > vtx);
  o.ports = 1;
  CHECK(!vertices(o, frame.reach)); // the color gradients and contours have the same lifetime
  o.ports = 15;
  CHECK(!vertices(o, frame.reach));
  source = match();
  frame.reach = capture(read, 4, false);
  o.frames = 15;
  CHECK(!vertices(o, frame.reach)); // invalidate an in-flight picture immediately
  o.frames = 11;
  CHECK(!vertices(o, frame.reach)); // changing back must not revive it
  frame.clear();
  CHECK(!frame.reach);
  source = match();
  for (int i = 0; i < 250; ++i) {
    prepare(read);
    frame.reach = capture(read, 5 + i, i % 2 == 0);
  }
  // A skipped swap must never leak a prediction into the next picture.
  ImGui::NewFrame();
  draw(o, frame.reach, 10, 20, 800, 400, 1);
  ImGui::Render();
  CHECK(pending());
  o.enabled = false;
  CHECK(!vertices(o, frame.reach));
  CHECK(!capture(read, 255, false) && reads == 503);
}

void live_partner() {
  Options o;
  o.enabled = true; o.legend = false; o.ports = 1; o.frames = 16;
  CHECK(!vertices(o, {}));
  source = match();
  source.match.fighters[0].kind = 10;
  source.match.fighters[0].motion = 35; // helpless, no legal attack
  prepare(read);
  // A partner becomes visible between first draw and camera handoff. Only
  // Nana can produce the required P1 contour, so a stale prediction fails.
  source.partners[0] = source.match.fighters[0];
  source.partners[0].kind = 11;
  source.partners[0].motion = 14;
  const auto picture = capture(read, 260, true);
  const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (!vertices(o, picture, 1)) {
    CHECK(std::chrono::steady_clock::now() < until);
    std::this_thread::yield();
  }
  source.partners[0].present = 0;
  CHECK(!vertices(o, capture(read, 261, false)));
  o.ports = 2;
  CHECK(!vertices(o, picture));
}

void custom_hitboxes() {
  Options o;
  o.enabled = true; o.legend = false; o.custom = true;
  o.picks = Picks::load("9:51206 7:1047559 10:51206 99:53 9:999999");
  CHECK(o.picks->kinds(9) == REACH_STRIKES && o.picks->kinds(7) == REACH_GRABS);
  CHECK(o.picks->kinds(10) == o.picks->kinds(11));
  CHECK(o.picks->kinds(18) == 0);
  CHECK(o.picks->save().find("999999") == std::string::npos);
  CHECK(o.picks->save() == Picks::load(o.picks->save())->save());
  CHECK(encode(o) & custom_bit);
  CHECK(!vertices(o, {}));
  source = match();
  auto& p = source.match.fighters[0];
  p.kind = 9; p.motion = 50; p.frame = 4;
  auto early = capture(read, 278, true);
  CHECK(first_fighter(early, 1) == 9 && first_fighter(early, 2) == 18);
  const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (!vertices(o, early, 1)) {
    CHECK(std::chrono::steady_clock::now() < until);
    std::this_thread::yield();
  }
  CHECK(!vertices(o, early, 2));
  // Same mode, port, frame and game state. An edit must still evict the old map.
  o.picks = Picks::load("9:51209");
  CHECK(!vertices(o, early));
  p.frame = 8;
  auto late = capture(read, 279, false);
  while (!vertices(o, late, 1)) {
    CHECK(std::chrono::steady_clock::now() < until);
    std::this_thread::yield();
  }
  Pixels pixels{};
  Paths paths{};
  const auto q = query(source, 0, encode(o));
  CHECK(!render_map(q, pixels, paths, {}, o.picks.get()).paths.empty());
  o.picks = Picks::load("9:51206");
  CHECK(render_map(q, pixels, paths, {}, o.picks.get()).paths.empty());
  CHECK(!vertices(o, early) && !vertices(o, late));
  o.custom = false;
  CHECK(!(encode(o) & custom_bit));
  CHECK(!vertices(o, early));
}

void four_players() {
  Options o;
  o.enabled = true; o.legend = false; o.frames = 30;
  CHECK(!vertices(o, {}));
  source = match();
  for (int port = 0; port < 4; ++port) {
    source.match.fighters[port] = source.match.fighters[0];
    source.match.fighters[port].kind = 2;
    source.match.fighters[port].x = float(port * 20 - 30);
  }
  const auto picture = capture(read, 300, true);
  const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (!vertices(o, picture, 15)) {
    CHECK(std::chrono::steady_clock::now() < until);
    std::this_thread::yield();
  }
  CHECK(vertices(o, picture, 15, true) > 65535);
  const auto* data = ImGui::GetDrawData();
  CHECK(data->CmdListsCount == 2);
  CHECK(data->CmdLists[0]->VtxBuffer.Size > 65535);
  CHECK(data->CmdLists[1]->VtxBuffer.Size == 64000);
  // Closing an active renderer also discards a prepared, unpresented map.
  ImGui::NewFrame();
  draw(o, picture, 10, 20, 800, 400, 1);
  ImGui::Render();
  CHECK(pending());
}
} // namespace

int main() {
  static_assert(sizeof(MuReachSnapshot) == 356, "native snapshot layout");
  static_assert(sizeof(MuReachFrame) == 676, "native frame with four partners and knockback");
  inputs();
  partners();
  projection();
  mesh_samples();
  timing_colors();
  sheik_boost_grab();
  falco_reflector();
  puff_hitstun();
  Options o; o.enabled = true; o.frames = 18;
  auto s = match();
  for (int id = 0; id <= 26; ++id) { // Popo and Nana are separate entities.
    CHECK(reach_supported(id));
    s.match.fighters[0].kind = id;
    for (int attacks : {REACH_BOTH, REACH_STRIKES, REACH_GRABS}) {
      o.attacks = attacks;
      check_map(query(s, 0, encode(o)));
    }
  }
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  auto& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = ImVec2(900, 500);
  io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;
  io.Fonts->Build();
  renderer();
  live_partner();
  custom_hitboxes();
  four_players();
  shutdown();
  CHECK(!pending());
  ImGui::DestroyContext();
  std::puts("Bubble Theory tests passed.");
}
