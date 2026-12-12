// video_export.h / video_export.cpp: the AVI render_dump writes and the WAV host::audio writes are read back and
// handed to an encoder in step, a frame's worth of sound after each frame. No real encoder: a recording one.
// SPDX-License-Identifier: GPL-2.0-or-later
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "render_dump.h"
#include "video_export.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

static int g_failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++g_failures; } } while (0)

namespace fs = std::filesystem;

namespace {

struct Recorder : video_export::Encoder {
  int width = 0, height = 0, fps = 0, channels = 0;
  uint32_t rate = 0;
  std::vector<int64_t> pictures;
  std::vector<uint8_t> first_pixel;      // R, G, B of each picture's top-left pixel
  size_t sound = 0;                      // sample frames received
  std::vector<size_t> sound_after;       // sound received by the time each picture arrived
  bool finished = false;
  bool open(const fs::path&, int w, int h, int f, uint32_t r, int c, std::string*) override {
    width = w; height = h; fps = f; rate = r; channels = c;
    return true;
  }
  bool video(const uint8_t* rgb, int64_t frame, std::string*) override {
    pictures.push_back(frame);
    first_pixel.insert(first_pixel.end(), rgb, rgb + 3);
    sound_after.push_back(sound);
    return true;
  }
  bool audio(const int16_t*, size_t frames, int64_t first, std::string*) override {
    CHECK(size_t(first) == sound);
    sound += frames;
    return true;
  }
  bool finish(std::string*) override { finished = true; return true; }
};

// A frame like the renderer saves: a PPM, here one flat colour.
void write_ppm(const fs::path& p, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
  FILE* f = std::fopen(p.string().c_str(), "wb");
  std::fprintf(f, "P6 %d %d 255\n", w, h);
  for (int i = 0; i < w * h; ++i) { std::fputc(r, f); std::fputc(g, f); std::fputc(b, f); }
  std::fclose(f);
}

void write_wav(const fs::path& p, uint32_t rate, size_t frames, bool finalized) {
  FILE* f = std::fopen(p.string().c_str(), "wb");
  auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
  auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
  const uint32_t bytes = finalized ? uint32_t(frames * 4) : 0;
  std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVE", 1, 4, f);
  std::fwrite("fmt ", 1, 4, f); u32(16); u16(1); u16(2); u32(rate); u32(rate * 4); u16(4); u16(16);
  std::fwrite("data", 1, 4, f); u32(bytes);
  for (size_t i = 0; i < frames; ++i) { u16(uint16_t(i)); u16(uint16_t(~i)); }
  std::fclose(f);
}

}  // namespace

// Defined by the platform files in the game; the test brings its own.
std::unique_ptr<video_export::Encoder> video_export::make_encoder(std::string*) { return std::make_unique<Recorder>(); }

int main() {
  const fs::path dir = fs::temp_directory_path() / "mu_video_export_test";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir);

  // 30 frames of 101 x 51 (odd sides) through render_dump, as a replay export renders them.
  render_dump::start(dir.u8string());
  for (int i = 0; i < 30; ++i) {
    char name[32];
    std::snprintf(name, sizeof name, "fd_%05d.ppm", i);
    write_ppm(dir / name, 101, 51, uint8_t(i * 8), 0, 200);
  }
  render_dump::finish();
  CHECK(fs::exists(dir / "framedump0.avi"));

  {
    video_export::FileSource avi(dir / "framedump0.avi");
    video_export::AviFrames frames;
    std::string why;
    CHECK(video_export::parse_avi(avi, frames, &why));
    CHECK(frames.width == 101 && frames.height == 51);
    CHECK(frames.frames.size() == 30);
  }

  // --dump-unpaced: the game saves frames as fast as it can and waits for room; the JPEGs are encoded on several
  // threads and still land in the AVI in order, and the saved frames never pile up past the room.
  {
    const fs::path fast = dir / "unpaced";
    render_dump::g_unpaced = true;
    render_dump::start(fast.u8string());
    const size_t room = 3 * (size_t)render_dump::encoders() + 2;
    size_t most = 0;
    for (int i = 0; i < 240; ++i) {
      render_dump::wait_for_room();
      most = std::max(most, render_dump::waiting());
      char name[32];
      std::snprintf(name, sizeof name, "fd_%05d.ppm", i);
      write_ppm(fast / name, 320, 240, uint8_t((i % 30) * 8), 0, 200);
    }
    render_dump::finish();
    render_dump::g_unpaced = false;
    CHECK(most <= room);
    Recorder r;
    std::string why;
    CHECK(video_export::mux(fast, fast / "out.mp4", r, nullptr, &why));
    CHECK(r.pictures.size() == 240);
    bool in_order = r.first_pixel.size() == 240 * 3;
    for (size_t i = 0; in_order && i < 240; ++i) in_order = std::abs(int(r.first_pixel[i * 3]) - int((i % 30) * 8)) < 12;
    CHECK(in_order);
  }

  // The window opens at its default size and then takes another (12-12: the export was one frame long). Early
  // frames of the first size become black ones at the new size, so the count (and the sound's step) is kept; a
  // resize later on is stretched to the video's size. All frames are kept either way.
  {
    const fs::path sized = dir / "resized";
    render_dump::start(sized.u8string());
    int n = 0;
    const auto frame = [&](int w, int h, uint8_t red) {
      char name[32];
      std::snprintf(name, sizeof name, "fd_%05d.ppm", n++);
      write_ppm(sized / name, w, h, red, 0, 200);
    };
    for (int i = 0; i < 3; ++i) frame(64, 48, 0);            // the window as it opens
    for (int i = 0; i < 700; ++i) frame(80, 60, 160);        // its own size
    for (int i = 0; i < 5; ++i) frame(40, 30, 240);          // resized late
    render_dump::finish();
    video_export::FileSource avi(sized / "framedump0.avi");
    video_export::AviFrames frames;
    std::string why;
    CHECK(video_export::parse_avi(avi, frames, &why));
    CHECK(frames.width == 80 && frames.height == 60);
    CHECK(frames.frames.size() == 708);
    Recorder r;
    CHECK(video_export::mux(sized, sized / "out.mp4", r, nullptr, &why));
    CHECK(r.pictures.size() == 708 && r.first_pixel.size() == 708 * 3);
    if (r.first_pixel.size() == 708 * 3) {
      CHECK(r.first_pixel[0] < 16 && r.first_pixel[2] < 16);                  // black in place of the first size
      CHECK(std::abs(int(r.first_pixel[3 * 3]) - 160) < 12);                  // then the picture
      CHECK(std::abs(int(r.first_pixel[707 * 3]) - 240) < 12 && std::abs(int(r.first_pixel[707 * 3 + 2]) - 200) < 12);
    }
  }

  // Past frame 99999 the names sort by number, not as text.
  {
    const fs::path many = dir / "many";
    fs::create_directories(many);
    write_ppm(many / "fd_99999.ppm", 16, 16, 40, 0, 0);
    write_ppm(many / "fd_100000.ppm", 16, 16, 200, 0, 0);
    render_dump::start(many.u8string());
    render_dump::finish();
    Recorder r;
    std::string why;
    CHECK(video_export::mux(many, many / "out.mp4", r, nullptr, &why));
    CHECK(r.first_pixel.size() == 6 && std::abs(int(r.first_pixel[0]) - 40) < 12 && std::abs(int(r.first_pixel[3]) - 200) < 12);
  }

  // Half a second of sound at 32 kHz plus a little more than the picture runs.
  write_wav(dir / "dspdump.wav", 32000, 32000 / 2 + 400, true);
  {
    Recorder r;
    std::string why;
    CHECK(video_export::mux(dir, dir / "out.mp4", r, nullptr, &why));
    CHECK(r.width == 100 && r.height == 50);   // even sides
    CHECK(r.fps == 60 && r.rate == 32000 && r.channels == 2);
    CHECK(r.pictures.size() == 30);
    CHECK(r.finished);
    // In step: before picture i, the sound of pictures 0..i-1 has arrived.
    for (size_t i = 0; i < r.sound_after.size(); ++i) CHECK(r.sound_after[i] == i * 32000 / 60);
    CHECK(r.sound == 32000 / 2 + 400);   // the tail past the last picture too (under half a second)
    // The JPEG round trip keeps the colours close (frame 10 is red 80, blue 200).
    CHECK(r.first_pixel.size() == 90);
    CHECK(std::abs(int(r.first_pixel[30]) - 80) < 12 && std::abs(int(r.first_pixel[32]) - 200) < 12);
  }

  // A sound dump whose header was never filled in still reads to the end of the file.
  write_wav(dir / "dspdump.wav", 48000, 4800, false);
  {
    std::vector<uint8_t> bytes;
    CHECK(video_export::read_file(dir / "dspdump.wav", bytes));
    video_export::Wav wav;
    std::string why;
    CHECK(video_export::parse_wav(bytes, wav, &why));
    CHECK(wav.rate == 48000 && wav.channels == 2 && wav.frames() == 4800);
  }

  // No sound at all: the picture alone.
  fs::remove(dir / "dspdump.wav");
  {
    Recorder r;
    std::string why;
    CHECK(video_export::mux(dir, dir / "out.mp4", r, nullptr, &why));
    CHECK(r.channels == 0 && r.sound == 0 && r.pictures.size() == 30);
  }

  // An AVI cut off before render_dump::finish (no index, movi's size never written) still gives its frames.
  {
    std::vector<uint8_t> bytes;
    CHECK(video_export::read_file(dir / "framedump0.avi", bytes));
    // Find idx1 and cut it off, then zero movi's size as a running render_dump leaves it (4).
    size_t idx = 0;
    for (size_t i = 12; i + 4 <= bytes.size(); ++i) if (std::memcmp(bytes.data() + i, "idx1", 4) == 0) idx = i;
    CHECK(idx > 0);
    bytes.resize(idx);
    for (size_t i = 12; i + 4 <= bytes.size(); ++i)
      if (std::memcmp(bytes.data() + i, "movi", 4) == 0) { bytes[i - 4] = 4; bytes[i - 3] = bytes[i - 2] = bytes[i - 1] = 0; break; }
    video_export::MemorySource src(bytes);
    video_export::AviFrames frames;
    std::string why;
    CHECK(video_export::parse_avi(src, frames, &why));
    CHECK(frames.frames.size() == 30);
  }

  // Not an AVI.
  {
    video_export::MemorySource src(std::vector<uint8_t>(64, 0));
    video_export::AviFrames frames;
    std::string why;
    CHECK(!video_export::parse_avi(src, frames, &why) && !why.empty());
  }

  // The command line: the test's recorder stands in for the platform encoder.
  write_wav(dir / "dspdump.wav", 32000, 3200, true);
  CHECK(video_export::run_cli(dir.u8string().c_str(), (dir / "cli.mp4").u8string().c_str()) == 0);
  CHECK(video_export::run_cli((dir / "missing").u8string().c_str(), (dir / "cli.mp4").u8string().c_str()) != 0);

  fs::remove_all(dir, ec);
  if (g_failures) { std::printf("%d failure(s)\n", g_failures); return 1; }
  std::printf("video_export: all checks passed\n");
  return 0;
}
