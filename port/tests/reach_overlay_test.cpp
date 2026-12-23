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

MuReachSnapshot match() {
  MuReachSnapshot s{};
  s.fov = 90; s.aspect = 2;
  s.view[0][0] = s.view[1][1] = s.view[2][2] = 1;
  s.view[2][3] = -100;
  s.stage = 31;
  s.left = -224; s.right = 224; s.top = 200; s.bottom = -108;
  s.fighters[0] = {1, 0, 1, 14, 1, -12, 0, 1, 1, 2, 0, 0, 0, 0, 0, 0};
  s.fighters[1] = {1, 1, 18, 14, 1, 18, 0, -1, 1, 2, 0, 0, 0, 87, 0, 0};
  return s;
}

void projection() {
  auto s = match();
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
  s = match();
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
  CHECK(o.frames == 7 && o.mode == REACH_RISK);
  o.enabled = true; o.mode = REACH_CROUCH; o.frames = 30; o.attacks = REACH_GRABS; o.ports = 8;
  s.fighters[2] = s.fighters[1];
  s.fighters[2].x = -10; s.fighters[2].team = 0; s.fighters[2].percent = 19;
  const auto any = query(s, 0, encode(o));
  CHECK(any.defenderPercent == 19 && any.stage == 31 && any.attacker.jumps == 2);
  CHECK(any.mode == REACH_CROUCH && any.frames == 30 && any.attacks == REACH_GRABS);
  CHECK(any.left == -224 && any.bottom == -108 && query(s, 3, encode(o)).port == 4);
  s.teams = 1;
  const auto teams = query(s, 0, encode(o));
  CHECK(teams.defenderCharacter == 18 && teams.defenderPercent == 87);
  s.fighters[1].present = 0;
  const auto solo = query(s, 0, encode(o));
  CHECK(solo.defenderCharacter == -1 && solo.defenderPercent == 0);
  auto next = teams;
  ++next.attacker.frame; next.attacker.x += 2;
  CHECK(adjacent(teams, next));
  next.attacker.facing = -1; CHECK(!adjacent(teams, next));
  next = teams; next.attacker.hitlag = 1; CHECK(!adjacent(teams, next));
  next = teams; ++next.defenderPercent; CHECK(!adjacent(teams, next));
  next = teams; next.attacker.x += 50; CHECK(!adjacent(teams, next));
  next = teams; ++next.attacker.action; CHECK(!adjacent(teams, next));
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

void sheik_boost_grab() {
  // Captured on Final Destination after 44 forward dash/run ticks.
  // Sheik can catch stationary Fox with a third-tick dash attack cancel.
  auto s = match();
  s.stage = 32;
  s.fighters[0] = {1, 0, 7, 21, .161769f, 17.399981f, .0001f, 1, 1, 2, 1.8f, 0, 1.8f, 0, 0, 0};
  s.fighters[1] = {1, 1, 1, 14, 1, 60, .0001f, -1, 1, 2, 0, 0, 0, 0, 0, 0};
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
    if (d[1] == 12 && (d[2] | ((d[3] & 1) << 8)) == REACH_BOOST_GRAB) last_tick = true;
  }
  CHECK(last_tick);
  CHECK(!render_map(q, *image, *paths).vertices.empty());
  auto& p = s.fighters[0];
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

MuReachSnapshot source = match();
int reads = 0;
int read(MuReachSnapshot* out) {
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
  source.fighters[0].kind = 0;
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
  o.mode = REACH_TIME;
  CHECK(!vertices(o, frame.reach)); // invalidate an in-flight picture immediately
  o.mode = REACH_RISK;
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

void four_players() {
  Options o;
  o.enabled = true; o.legend = false; o.frames = 30;
  CHECK(!vertices(o, {}));
  source = match();
  for (int port = 0; port < 4; ++port) {
    source.fighters[port] = source.fighters[0];
    source.fighters[port].kind = 2;
    source.fighters[port].x = float(port * 20 - 30);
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
  inputs();
  projection();
  mesh_samples();
  sheik_boost_grab();
  Options o; o.enabled = true; o.frames = 18;
  auto s = match();
  for (int id : {1, 2, 7, 9, 15, 17, 18, 21, 22}) {
    s.fighters[0].kind = id;
    for (int mode : {REACH_RISK, REACH_TIME, REACH_CROUCH}) {
      o.mode = mode;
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
  four_players();
  shutdown();
  CHECK(!pending());
  ImGui::DestroyContext();
  std::puts("Bubble Theory tests passed.");
}
