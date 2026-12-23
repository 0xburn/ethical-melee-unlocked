// SPDX-License-Identifier: GPL-3.0-or-later
#include "reach_map.h"
#include "../host/test_env.h"
#include "pc_settings_lang.h"
#include <imgui.h>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

namespace gx::reach_overlay {
namespace {
std::atomic<bool> outdated{false};
std::atomic<uint64_t> settings{0};  // revision (high bits), packed options (low 16)
constexpr uint64_t kMask = 0xffff;

struct Layer {
  Map map;
  std::atomic<bool> ready{false};
};

struct Result {
  MuReachSnapshot state{};
  uint64_t revision = 0;
  std::array<Layer, 4> layers;
};

// Keep a long prediction for one fighter from delaying the other players.
class Worker {
  const int port;
  std::mutex mutex;
  std::condition_variable cv;
  std::shared_ptr<Result> pending;
  bool stop = false;
  std::unique_ptr<Pixels> pixels = std::make_unique<Pixels>();
  std::unique_ptr<Paths> paths = std::make_unique<Paths>();
  std::thread thread;

  void run() {
    for (;;) {
      std::shared_ptr<Result> job;
      {
        std::unique_lock<std::mutex> lock(mutex);
        cv.wait(lock, [&] { return stop || pending; });
        if (stop) return;
        job = std::move(pending);
      }
      const unsigned config = unsigned(job->revision & kMask);
      if (job->revision != settings.load(std::memory_order_acquire)) continue;
      auto& layer = job->layers[port];
      const ReachQuery q = query(job->state, port, config);
      layer.map = render_map(q, *pixels, *paths);
      layer.ready.store(true, std::memory_order_release);
    }
  }

public:
  explicit Worker(int index) : port(index), thread([this] { run(); }) {}
  ~Worker() {
    { std::lock_guard<std::mutex> lock(mutex); stop = true; }
    cv.notify_one();
    thread.join();
  }
  // One running computation and at most one waiting, even on fast-forward.
  void push(const std::shared_ptr<Result>& job) {
    { std::lock_guard<std::mutex> lock(mutex); pending = job; }
    cv.notify_one();
  }
};

Worker& worker(int port) {
  static Worker group[] = {Worker(0), Worker(1), Worker(2), Worker(3)};
  return group[port];
}

// Simulation thread only. No result holds game memory or points back to a ticket.
std::shared_ptr<const Result> pending_picture, last_picture;
uint64_t last_sequence = 0;

std::shared_ptr<const Result> submit(const MuReachSnapshot& snapshot, uint64_t key) {
  auto result = std::make_shared<Result>();
  result->state = snapshot;
  result->revision = key;
  for (int port = 0; port < 4; ++port) {
    const auto& p = snapshot.fighters[port];
    if ((key & (1u << (port + 9))) && p.present && reach_supported(p.kind)) worker(port).push(result);
  }
  return result;
}

// Camera motion only changes projection. The actual view for this picture is
// sampled at handoff, once the match camera has run, even on a cache hit.
bool same_inputs(const MuReachSnapshot& a, const MuReachSnapshot& b) {
  return a.stage == b.stage && a.teams == b.teams && a.left == b.left && a.right == b.right &&
         a.top == b.top && a.bottom == b.bottom && !std::memcmp(a.fighters, b.fighters, sizeof a.fighters);
}

uint64_t configure(const Options& options) {
  // Only the UI changes settings. Starting the workers here keeps thread
  // creation off the simulation thread and off the disabled startup path.
  uint64_t key = settings.load(std::memory_order_relaxed);
  const unsigned config = encode(options);
  if ((key & kMask) != config) {
    if (config) (void)worker(0);
    key = ((key & ~kMask) + kMask + 1) | config;
    settings.store(key, std::memory_order_release);
  }
  return key;
}

constexpr ImU32 ports[] = {IM_COL32(255,121,152,255), IM_COL32(98,181,255,255),
                           IM_COL32(255,219,104,255), IM_COL32(84,230,170,255)};
constexpr ImU32 light = IM_COL32(67,220,194,255), grab = IM_COL32(190,145,255,255);
constexpr ImU32 tumble = IM_COL32(255,181,71,255), danger = IM_COL32(255,65,78,255);

void draw_fill(ImDrawList* list, const Projection& projection, const Map& map,
               const MuReachFighter& p, int opacity) {
  if (map.vertices.empty()) return;
  const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
  const int nv = int(map.vertices.size()), ni = int(map.indices.size());
  list->PrimReserve(ni, nv);
  for (int i = 0; i < nv; ++i) {
    const auto& v = map.vertices[i];
    auto& out = list->_VtxWritePtr[i];
    if (!projection.project(p.x + REACH_LEFT + v.x * .5f, p.y + REACH_TOP - v.y * .5f, out.pos)) {
      list->PrimUnreserve(ni, nv);
      return;
    }
    out.uv = uv;
    out.col = IM_COL32(v.rgba & 255, (v.rgba >> 8) & 255, (v.rgba >> 16) & 255, (v.rgba >> 24) * opacity / 100);
  }
  const unsigned base = list->_VtxCurrentIdx;
  for (auto index : map.indices) list->PrimWriteIdx(ImDrawIdx(base + index));
  list->_VtxWritePtr += nv;
  list->_VtxCurrentIdx += nv;
}

void draw_paths(ImDrawList* list, const Projection& projection, const Map& map, const MuReachFighter& p,
                int port, float weight, int opacity, std::vector<ImVec2>& points) {
  const auto& paths = map.paths;
  for (size_t i = 0; i + 2 <= paths.size();) {
    const int kind = int(paths[i]), count = int(paths[i + 1]);
    i += 2;
    if (count < 3 || size_t(count) > (paths.size() - i) / 2) break;
    points.resize(count);
    bool visible = true;
    for (int j = 0; j < count; ++j) {
      const float x = p.x + REACH_LEFT + .5f * paths[i + j * 2];
      const float y = p.y + REACH_TOP - .5f * paths[i + j * 2 + 1];
      if (!projection.project(x, y, points[j])) { visible = false; break; }
    }
    i += count * 2;
    if (!visible) continue;
    const auto color = kind == 4 ? danger : kind == 3 ? tumble : kind == 2 ? grab : ports[port];
    const ImU32 stroke = (color & ~IM_COL32_A_MASK) | (unsigned(255 * opacity / 100) << IM_COL32_A_SHIFT);
    list->AddPolyline(points.data(), count, IM_COL32(6,9,17,146 * opacity / 100), weight + 1.6f, ImDrawFlags_Closed);
    list->AddPolyline(points.data(), count, stroke, weight, ImDrawFlags_Closed);
  }
}

void draw_legend(ImDrawList* list, const Options& o, const MuReachSnapshot& state,
                 float x, float y, float w, float h) {
  struct Swatch { ImU32 color; const char* label; };
  Swatch swatches[5];
  int count = 0;
  constexpr const char* labels[] = {"P1", "P2", "P3", "P4"};
  bool supported = false;
  char missing[32] = {};
  for (int i = 0; i < 4; ++i) {
    const auto& p = state.fighters[i];
    if (!p.present || !(o.ports & (1 << i))) continue;
    if (!reach_supported(p.kind)) {
      const size_t used = std::strlen(missing);
      std::snprintf(missing + used, sizeof missing - used, "%s%s", used ? ", " : "", labels[i]);
      continue;
    }
    supported = true;
    if (o.mode == REACH_TIME && (o.attacks & REACH_STRIKES))
      swatches[count++] = {ports[i], labels[i]};
  }
  if (!supported && !missing[0]) return;
  if (supported && (o.attacks & REACH_STRIKES) && o.mode != REACH_TIME) {
    swatches[count++] = {light, settings_lang::text("Light")};
    swatches[count++] = {tumble, settings_lang::text("Tumble")};
    swatches[count++] = {danger, settings_lang::text("KO risk")};
  }
  if (supported && (o.attacks & REACH_GRABS))
    swatches[count++] = {grab, settings_lang::text("Grab")};
  char title[96], unsupported[96];
  const char* mode = o.mode == REACH_TIME ? "Timing" : o.mode == REACH_RISK ? "Risk" : "Crouch";
  std::snprintf(title, sizeof title, "Bubble Theory   %s  %df", settings_lang::text(mode), o.frames);
  std::snprintf(unsupported, sizeof unsupported, "%s  %s", settings_lang::text("No data"), missing);
  ImFont* font = ImGui::GetFont();
  float size = std::clamp(h / 53.0f, 11.0f, 21.0f);
  auto width = [&](const char* label) { return font->CalcTextSizeA(size, FLT_MAX, 0, label).x; };
  float length = width(title);
  for (int i = 0; i < count; ++i) length += 1.65f * size + width(swatches[i].label);
  if (missing[0]) length += size + width(unsupported);
  const float scale = std::min(1.0f, w / (length + 4 * size));
  size *= scale;
  length *= scale;
  const float top = std::round(y + .95f * size);
  float cursor = std::round(x + w - length - 1.4f * size);
  list->AddRectFilled({cursor - .6f * size, top - .36f * size},
                      {cursor + length + .6f * size, top + 1.36f * size}, IM_COL32(8,11,18,151), .7f * size);
  const ImU32 white = IM_COL32(243,246,252,255);
  list->AddText(font, size, {cursor, top}, white, title);
  cursor += width(title);
  for (int i = 0; i < count; ++i) {
    cursor += 1.05f * size;
    list->AddCircleFilled({cursor, top + size * .51f}, .24f * size, swatches[i].color);
    cursor += .6f * size;
    list->AddText(font, size, {cursor, top}, white, swatches[i].label);
    cursor += width(swatches[i].label);
  }
  if (missing[0]) list->AddText(font, size, {cursor + size, top}, IM_COL32(204,211,222,255), unsupported);
}
}  // namespace

// Bound the lifetime to the corresponding submitted picture. A result never
// points to another ticket, so retaining one prior result cannot form a chain.
struct Ticket {
  MuReachSnapshot state{};
  std::shared_ptr<const Result> current, previous;
  uint64_t sequence = 0;
  bool precomputed = false;
};

void set_available(bool supported) { outdated.store(!supported, std::memory_order_relaxed); }
bool module_outdated() { return outdated.load(std::memory_order_relaxed); }

void prepare(Read read) {
  const uint64_t key = settings.load(std::memory_order_acquire);
  if (!(key & kMask) || !read) return;
  MuReachSnapshot snapshot{};
  pending_picture = read(&snapshot) > 0 ? submit(snapshot, key) : nullptr;
}

Picture capture(Read read, uint64_t sequence, bool discontinuous) {
  const uint64_t key = settings.load(std::memory_order_acquire);
  if (!(key & kMask) || !read) return {};
  auto early = std::move(pending_picture);
  MuReachSnapshot snapshot{};
  if (read(&snapshot) <= 0) return {};
  auto ticket = std::make_shared<Ticket>();
  ticket->state = snapshot;
  ticket->sequence = sequence;
  ticket->precomputed = early && early->revision == key && same_inputs(early->state, snapshot);
  ticket->current = ticket->precomputed ? std::move(early) : submit(snapshot, key);
  if (!discontinuous && last_picture && last_sequence + 1 == sequence && last_picture->revision == key)
    ticket->previous = last_picture;
  last_picture = ticket->current;
  last_sequence = sequence;
  return ticket;
}

namespace {
// Owned by the presentation thread. A skipped swap is superseded by draw()
// on the next frame, so it can never publish into a newer picture.
struct Presentation {
  Options options;
  Picture picture;
  float x, y, w, h, widen;
} queued{};
std::unique_ptr<ImDrawList> geometry;
}  // namespace

void draw(const Options& options, const Picture& picture, float x, float y, float w, float h, float widen) {
  queued.picture.reset();
  const uint64_t key = configure(options);
  if (!(key & kMask) || !picture || key != picture->current->revision || w <= 0 || h <= 0) return;
  queued = {options, picture, x, y, w, h, widen};
  if (options.legend) {
    auto* list = ImGui::GetBackgroundDrawList();
    list->PushClipRect({x, y}, {x + w, y + h}, true);
    draw_legend(list, options, picture->state, x, y, w, h);
    list->PopClipRect();
  }
}

bool pending() { return bool(queued.picture); }

void shutdown() {
  queued.picture.reset();
  geometry.reset();
}

void finish() {
  if (!pending()) return;
  const auto [options, picture, x, y, w, h, widen] = std::move(queued);
  auto* data = ImGui::GetDrawData();
  if (!data) return;
  const auto& now = *picture->current;
  const auto key = now.revision;
  if (!geometry) geometry = std::make_unique<ImDrawList>(ImGui::GetDrawListSharedData());
  auto* list = geometry.get();
  list->_ResetForNewFrame();
  list->PushTexture(ImGui::GetIO().Fonts->TexRef);
  list->PushClipRect({x, y}, {x + w, y + h}, false);
  Projection projection(picture->state, x, y, w, h, widen);
  std::array<const Map*, 4> maps{};
  unsigned active = 0, ready = 0, fallback = 0, shown = 0;
  for (int port = 0; port < 4; ++port) {
    const auto& p = now.state.fighters[port];
    if (!p.present || !(options.ports & (1 << port)) || !reach_supported(p.kind)) continue;
    active |= 1u << port;
    const auto* layer = &now.layers[port];
    if (!layer->ready.load(std::memory_order_acquire)) {
      const auto* previous = picture->previous.get();
      if (!previous || !previous->layers[port].ready.load(std::memory_order_acquire) ||
          !adjacent(query(previous->state, port, unsigned(key)), query(now.state, port, unsigned(key)))) continue;
      layer = &previous->layers[port];
      fallback |= 1u << port;
    } else ready |= 1u << port;
    maps[port] = &layer->map;
    if (!layer->map.paths.empty()) shown |= 1u << port;
    draw_fill(list, projection, layer->map, p, options.opacity);
  }
  // Put every contour above every fill, even when two players overlap.
  const auto flags = list->Flags;
  list->Flags |= ImDrawListFlags_AntiAliasedLines;
  list->Flags &= ~ImDrawListFlags_AntiAliasedLinesUseTex;
  const float weight = std::clamp(h / 405.0f, 1.45f, 2.25f);
  std::vector<ImVec2> points;
  for (int port = 0; port < 4; ++port)
    if (maps[port]) draw_paths(list, projection, *maps[port], now.state.fighters[port],
                               port, weight, options.opacity, points);
  list->Flags = flags;
  list->PopClipRect();
  list->PopTexture();
  if (list->VtxBuffer.Size) {
    // Background layer, below the legend, controls and every other overlay.
    data->AddDrawList(list);
    std::rotate(data->CmdLists.begin(), data->CmdLists.end() - 1, data->CmdLists.end());
  }
  // Optional isolated-run diagnostic. Check the first presentation against
  // the completed result on the next frame without waiting on a worker.
  static const bool trace = host::test_env::agent_copy() && host::test_env::getenv("MELEE_REACH_TRACE");
  if (trace) {
    struct Check { Picture picture; unsigned active, ready, fallback, shown; };
    static Check prior{};
    if (prior.picture && prior.picture->sequence == picture->sequence) return;
    if (prior.picture) {
      unsigned done = 0, expected = 0;
      for (int i = 0; i < 4; ++i) {
        const auto& layer = prior.picture->current->layers[i];
        if (layer.ready.load(std::memory_order_acquire)) {
          done |= 1u << i;
          if (!layer.map.paths.empty()) expected |= 1u << i;
        }
      }
      std::fprintf(stderr, "reach-check %llu %d %u %u %u %u %u %u\n",
                   (unsigned long long)prior.picture->sequence, int(prior.picture->precomputed),
                   prior.active, prior.ready, prior.fallback, prior.shown, done, expected);
    }
    prior = {picture, active, ready, fallback, shown};
  }
}

}  // namespace gx::reach_overlay
