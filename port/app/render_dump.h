// slp2mp4 support (GitHub #119): a replay rendered to <dir>/framedump0.avi (MJPEG, 60 fps) beside the sound the game
// already writes as WAV (--audio-dump <dir>/dspdump.wav), the two files slp2mp4 reads from Slippi Dolphin.
// The renderer saves each presented frame as <dir>/fd_<n>.ppm (--capture, every frame); this streamer turns each
// one into a JPEG frame of the AVI and deletes it at once, so a long replay never fills the disk.
// --dump-unpaced (the launchers' Export video): the replay runs as fast as it can be drawn instead of at 60 frames a
// second. Every frame is still drawn and saved (main.cpp draws on the game thread then), the sound is the game's own
// at console time, so both come out exactly as at normal speed; the JPEG work is spread over several threads, and the
// game waits (wait_for_room) whenever the frames saved but not yet encoded pile up.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include "stb/stb_image_write.h"

namespace render_dump {

struct Avi {
  FILE* f = nullptr;
  int w = 0, h = 0;
  uint32_t frames = 0, max_chunk = 0;
  long movi_at = 0;                       // offset of the "movi" list's size field
  std::vector<std::pair<uint32_t, uint32_t>> index;   // offset from movi's fourcc, size
};

inline void put32(FILE* f, uint32_t v) { std::fwrite(&v, 4, 1, f); }
inline void put16(FILE* f, uint16_t v) { std::fwrite(&v, 2, 1, f); }
inline void tag(FILE* f, const char* t) { std::fwrite(t, 4, 1, f); }

// RIFF AVI header for one MJPEG video stream; sizes and counts are written again at the end.
inline void write_header(Avi& a) {
  FILE* f = a.f;
  std::fseek(f, 0, SEEK_SET);
  tag(f, "RIFF"); put32(f, 0); tag(f, "AVI ");
  tag(f, "LIST"); put32(f, 4 + 64 + 8 + 116); tag(f, "hdrl");   // avih chunk 64, strl list 8 + 116
  tag(f, "avih"); put32(f, 56);
  put32(f, 16667); put32(f, 0); put32(f, 0); put32(f, 0x10);   // us per frame, max bytes/s, padding, AVIF_HASINDEX
  put32(f, a.frames); put32(f, 0); put32(f, 1); put32(f, a.max_chunk);
  put32(f, (uint32_t)a.w); put32(f, (uint32_t)a.h); put32(f, 0); put32(f, 0); put32(f, 0); put32(f, 0);
  tag(f, "LIST"); put32(f, 4 + 64 + 48); tag(f, "strl");
  tag(f, "strh"); put32(f, 56);
  tag(f, "vids"); tag(f, "MJPG"); put32(f, 0); put16(f, 0); put16(f, 0); put32(f, 0);
  put32(f, 1); put32(f, 60); put32(f, 0); put32(f, a.frames); put32(f, a.max_chunk); put32(f, 0xFFFFFFFFu); put32(f, 0);
  put16(f, 0); put16(f, 0); put16(f, (uint16_t)a.w); put16(f, (uint16_t)a.h);
  tag(f, "strf"); put32(f, 40);
  put32(f, 40); put32(f, (uint32_t)a.w); put32(f, (uint32_t)a.h); put16(f, 1); put16(f, 24); tag(f, "MJPG");
  put32(f, (uint32_t)(a.w * a.h * 3)); put32(f, 0); put32(f, 0); put32(f, 0); put32(f, 0);
  tag(f, "LIST"); a.movi_at = std::ftell(f); put32(f, 4); tag(f, "movi");
}

inline void jpg_out(void* ctx, void* data, int size) {
  auto* v = static_cast<std::vector<uint8_t>*>(ctx);
  v->insert(v->end(), (uint8_t*)data, (uint8_t*)data + size);
}

// A binary PPM (P6, 8-bit) as RGB, or false.
inline bool read_ppm(const std::filesystem::path& p, int& w, int& h, std::vector<uint8_t>& rgb) {
  FILE* f = std::fopen(p.string().c_str(), "rb");
  if (!f) return false;
  int maxv = 0;
  const bool ok = std::fscanf(f, "P6 %d %d %d", &w, &h, &maxv) == 3 && w > 0 && h > 0 && maxv == 255 && std::fgetc(f) != EOF;
  if (ok) { rgb.resize((size_t)w * h * 3); if (std::fread(rgb.data(), 1, rgb.size(), f) != rgb.size()) rgb.clear(); }
  std::fclose(f);
  return ok && !rgb.empty();
}

inline std::atomic<bool> g_on{false}, g_stop{false};
inline std::atomic<bool> g_unpaced{false};   // --dump-unpaced: faster than real time, see above
inline std::atomic<bool> g_cout{false};   // --cout: [GAME_END_FRAME] / [CURRENT_FRAME] lines on stdout
inline std::thread g_thread;
inline std::filesystem::path g_dir;
inline Avi g_avi;

// One saved frame, encoded: its size and the JPEG (empty when the PPM could not be read).
struct Encoded { int w = 0, h = 0; std::vector<uint8_t> jpg; };

inline Encoded encode(const std::filesystem::path& p) {
  Encoded e; std::vector<uint8_t> rgb;
  if (!read_ppm(p, e.w, e.h, rgb)) return e;
  stbi_write_jpg_to_func(jpg_out, &e.jpg, e.w, e.h, 3, rgb.data(), 90);
  if (e.jpg.size() & 1) e.jpg.push_back(0);
  return e;
}

inline void write_chunk(Avi& a, const std::vector<uint8_t>& jpg) {
  const long at = std::ftell(a.f);
  tag(a.f, "00dc"); put32(a.f, (uint32_t)jpg.size()); std::fwrite(jpg.data(), 1, jpg.size(), a.f);
  a.index.push_back({(uint32_t)(at - (a.movi_at + 4)), (uint32_t)jpg.size()});
  if (jpg.size() > a.max_chunk) a.max_chunk = (uint32_t)jpg.size();
  ++a.frames;
}

inline std::vector<uint8_t> jpeg(const std::vector<uint8_t>& rgb, int w, int h) {
  std::vector<uint8_t> jpg;
  stbi_write_jpg_to_func(jpg_out, &jpg, w, h, 3, rgb.data(), 90);
  if (jpg.size() & 1) jpg.push_back(0);
  return jpg;
}

// A frame of another size, stretched to w x h (bilinear).
inline std::vector<uint8_t> resize(const std::vector<uint8_t>& rgb, int sw, int sh, int w, int h) {
  std::vector<uint8_t> out((size_t)w * h * 3);
  for (int y = 0; y < h; ++y) {
    const float fy = std::max(0.0f, (y + 0.5f) * sh / h - 0.5f);
    const int y0 = std::min((int)fy, sh - 1), y1 = std::min(y0 + 1, sh - 1);
    const float ty = fy - y0;
    for (int x = 0; x < w; ++x) {
      const float fx = std::max(0.0f, (x + 0.5f) * sw / w - 0.5f);
      const int x0 = std::min((int)fx, sw - 1), x1 = std::min(x0 + 1, sw - 1);
      const float tx = fx - x0;
      for (int c = 0; c < 3; ++c) {
        const auto px = [&](int xx, int yy) { return (float)rgb[((size_t)yy * sw + xx) * 3 + c]; };
        const float top = px(x0, y0) + (px(x1, y0) - px(x0, y0)) * tx;
        const float bottom = px(x0, y1) + (px(x1, y1) - px(x0, y1)) * tx;
        out[((size_t)y * w + x) * 3 + c] = (uint8_t)std::lround(top + (bottom - top) * ty);
      }
    }
  }
  return out;
}

// The first frames may come at another size than the rest: the window opens at its default size (1280 x 960)
// and only then takes its saved size or goes full screen. A video that starts so is started again at the new size
// (its first frames become black ones, so the sound stays in step); a later resize is stretched to the video's size.
// Before 12-12 such frames were left out, and an export whose first frame came early was one frame long.
constexpr uint32_t kRestartFrames = 600;   // within the first 10 s: the window was still settling

inline bool open_avi(int w, int h) {
  Avi& a = g_avi;
  if (a.f) std::fclose(a.f);
  a = Avi{};
  a.f = std::fopen((g_dir / "framedump0.avi").string().c_str(), "wb+");
  if (!a.f) return false;
  a.w = w; a.h = h;
  write_header(a);
  return true;
}

// `rgb` is the frame's picture when the caller still has it (a frame of another size needs it); else it is read
// again from `ppm`.
inline void append_jpg(int w, int h, const std::vector<uint8_t>& jpg, const std::filesystem::path& ppm = {}) {
  Avi& a = g_avi;
  if (jpg.empty()) return;
  if (!a.f && !open_avi(w, h)) return;
  if (w != a.w || h != a.h) {
    if (a.frames < kRestartFrames) {
      const uint32_t before = a.frames;
      if (!open_avi(w, h)) return;
      const std::vector<uint8_t> black = jpeg(std::vector<uint8_t>((size_t)w * h * 3, 0), w, h);
      for (uint32_t i = 0; i < before; ++i) write_chunk(a, black);
    } else {
      int pw = 0, ph = 0; std::vector<uint8_t> rgb;
      if (ppm.empty() || !read_ppm(ppm, pw, ph, rgb) || pw != w || ph != h) return;
      write_chunk(a, jpeg(resize(rgb, w, h, a.w, a.h), a.w, a.h));
      return;
    }
  }
  write_chunk(a, jpg);
}

inline void append(const std::vector<uint8_t>& rgb, int w, int h) {
  Avi& a = g_avi;
  if (a.f && (w != a.w || h != a.h) && a.frames >= kRestartFrames) {
    write_chunk(a, jpeg(resize(rgb, w, h, a.w, a.h), a.w, a.h));
    return;
  }
  append_jpg(w, h, jpeg(rgb, w, h));
}

// Threads that encode JPEGs at once: one when paced (60 a second is easy), more when the replay runs unpaced.
inline unsigned encoders() {
  if (!g_unpaced.load()) return 1;
  const unsigned n = std::thread::hardware_concurrency();
  return n > 3 ? std::min(n - 2, 8u) : 1;
}

// Every saved frame in order, oldest first; `all` also takes the newest (the renderer is done with it).
inline void drain(bool all) {
  std::vector<std::filesystem::path> ready;
  std::error_code ec;
  for (const auto& e : std::filesystem::directory_iterator(g_dir, ec))
    if (e.path().extension() == ".ppm" && e.path().filename().string().rfind("fd_", 0) == 0) ready.push_back(e.path());
  // By frame number: the names have five digits, so past frame 99999 (27 minutes) the text order is wrong.
  const auto number = [](const std::filesystem::path& p) { return std::strtoull(p.stem().string().c_str() + 3, nullptr, 10); };
  std::sort(ready.begin(), ready.end(), [&](const auto& x, const auto& y) { return number(x) < number(y); });
  if (!all && !ready.empty()) ready.pop_back();   // the newest may still be being written
  const size_t threads = encoders();
  for (size_t at = 0; at < ready.size(); at += threads) {
    const size_t n = std::min(threads, ready.size() - at);
    std::vector<Encoded> done(n);
    if (n == 1) done[0] = encode(ready[at]);
    else {
      std::vector<std::thread> pool;
      for (size_t i = 0; i < n; ++i) pool.emplace_back([&, i] { done[i] = encode(ready[at + i]); });
      for (auto& t : pool) t.join();
    }
    for (size_t i = 0; i < n; ++i) {   // in order: the file names sort by frame
      append_jpg(done[i].w, done[i].h, done[i].jpg, ready[at + i]);
      std::filesystem::remove(ready[at + i], ec);
    }
  }
}

// The saved frames the streamer has not taken yet.
inline size_t waiting() {
  size_t n = 0;
  std::error_code ec;
  for (const auto& e : std::filesystem::directory_iterator(g_dir, ec))
    if (e.path().extension() == ".ppm" && e.path().filename().string().rfind("fd_", 0) == 0) ++n;
  return n;
}

// Game thread, once a frame (--dump-unpaced only): wait while more frames are saved than the encoders can take at
// once, so an unpaced replay never fills the disk with PPMs (a 1080p frame is 6 MB) and stays as fast as the encoding.
inline void wait_for_room() {
  if (!g_on.load() || !g_unpaced.load()) return;
  const size_t room = 3 * (size_t)encoders() + 2;
  while (waiting() > room && !g_stop.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

inline void start(const std::string& dir) {
  g_dir = std::filesystem::u8path(dir);
  g_avi = Avi{};
  g_stop = false;
  std::error_code ec;
  std::filesystem::create_directories(g_dir, ec);
  g_on = true;
  g_thread = std::thread([] {
    while (!g_stop.load()) { drain(false); std::this_thread::sleep_for(std::chrono::milliseconds(g_unpaced.load() ? 2 : 15)); }
  });
}

// At exit: the last frames, the index and the counts. framedump0.avi is complete after this.
inline void finish() {
  if (!g_on.exchange(false)) return;
  g_stop = true;
  if (g_thread.joinable()) g_thread.join();
  drain(true);
  Avi& a = g_avi;
  if (!a.f) return;
  const long movi_end = std::ftell(a.f);
  tag(a.f, "idx1"); put32(a.f, (uint32_t)(a.index.size() * 16));
  for (const auto& [off, size] : a.index) { tag(a.f, "00dc"); put32(a.f, 0x10); put32(a.f, off); put32(a.f, size); }
  const long end = std::ftell(a.f);
  write_header(a);   // the counts, now known (the header's size is fixed, so movi stays where it is)
  std::fseek(a.f, a.movi_at, SEEK_SET); put32(a.f, (uint32_t)(movi_end - (a.movi_at + 4)));
  std::fseek(a.f, 4, SEEK_SET); put32(a.f, (uint32_t)(end - 8));
  std::fclose(a.f); a.f = nullptr;
}

}  // namespace render_dump
