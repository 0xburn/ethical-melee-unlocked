// Export a replay as a video file (Replays page > Export video). The game renders the replay with
// --output-directory (render_dump.h: framedump0.avi, MJPEG at 60 fps, beside dspdump.wav, the sound), then the
// launcher runs `melee_source --mux-video <that folder> <out.mp4>`, which joins the two into one H.264 + AAC MP4:
// Media Foundation on Windows (video_export_mf.cpp), FFmpeg's libraries on Linux (video_export_ffmpeg.cpp).
// The readers here are plain functions of the two files, so they are tested without an encoder.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace video_export {

constexpr int kFps = 60;   // render_dump writes one frame for each 1/60 s of the replay

// The frames of the AVI render_dump writes: where each JPEG is in the file and how long it is.
struct AviFrames {
  int width = 0, height = 0;
  std::vector<std::pair<uint64_t, uint32_t>> frames;   // file offset of the JPEG data, its size
};

inline uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
inline uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }

// Random access to a file (or, in the tests, to bytes in memory). A replay's AVI can be gigabytes, so it is never
// read whole: only its headers, its index and one JPEG at a time.
class Source {
 public:
  virtual ~Source() = default;
  virtual uint64_t size() const = 0;
  virtual bool read(uint64_t at, void* out, size_t bytes) = 0;
};
class MemorySource : public Source {
 public:
  explicit MemorySource(std::vector<uint8_t> d) : d_(std::move(d)) {}
  uint64_t size() const override { return d_.size(); }
  bool read(uint64_t at, void* out, size_t bytes) override {
    if (at > d_.size() || bytes > d_.size() - at) return false;
    std::memcpy(out, d_.data() + at, bytes);
    return true;
  }
 private:
  std::vector<uint8_t> d_;
};
class FileSource : public Source {
 public:
  explicit FileSource(const std::filesystem::path& path) {
#ifdef _WIN32
    f_ = _wfopen(path.wstring().c_str(), L"rb");
    if (f_ && _fseeki64(f_, 0, SEEK_END) == 0) size_ = uint64_t(_ftelli64(f_));
#else
    f_ = std::fopen(path.string().c_str(), "rb");
    if (f_ && fseeko(f_, 0, SEEK_END) == 0) size_ = uint64_t(ftello(f_));
#endif
  }
  ~FileSource() override { if (f_) std::fclose(f_); }
  bool ok() const { return f_ != nullptr; }
  uint64_t size() const override { return size_; }
  bool read(uint64_t at, void* out, size_t bytes) override {
    if (!f_ || at > size_ || bytes > size_ - at) return false;
#ifdef _WIN32
    if (_fseeki64(f_, int64_t(at), SEEK_SET) != 0) return false;
#else
    if (fseeko(f_, off_t(at), SEEK_SET) != 0) return false;
#endif
    return std::fread(out, 1, bytes, f_) == bytes;
  }
 private:
  FILE* f_ = nullptr;
  uint64_t size_ = 0;
};

inline bool read_file(const std::filesystem::path& path, std::vector<uint8_t>& out) {
  FileSource f(path);
  if (!f.ok()) return false;
  out.resize(size_t(f.size()));
  return out.empty() || f.read(0, out.data(), out.size());
}

// The AVI's video frames, from its idx1 index (offsets counted from the "movi" fourcc, as render_dump and most
// writers put them). Without an index (a game that stopped before render_dump::finish), the movi list is walked.
inline bool parse_avi(Source& d, AviFrames& out, std::string* error) {
  out = {};
  auto fail = [&](const char* why) { if (error) *error = why; return false; };
  const uint64_t total = d.size();
  uint8_t head[12];
  if (!d.read(0, head, 12) || std::memcmp(head, "RIFF", 4) != 0 || std::memcmp(head + 8, "AVI ", 4) != 0) return fail("not an AVI file");
  uint64_t movi = 0, movi_end = 0;   // the "movi" fourcc's offset, and the end of its list
  bool have_index = false;
  std::vector<std::pair<uint64_t, uint32_t>> indexed;
  // Walk chunks, descending into LIST hdrl / strl to find the picture size. Lists nest two deep in an AVI.
  std::function<void(uint64_t, uint64_t, int)> walk = [&](uint64_t at, uint64_t end, int depth) {
    while (at + 8 <= end) {
      uint8_t c[12];
      if (!d.read(at, c, 8)) return;
      const uint32_t size = le32(c + 4);
      const uint64_t body = at + 8, next = body + size + (size & 1);
      if (std::memcmp(c, "LIST", 4) == 0 && d.read(body, c + 8, 4)) {
        const uint64_t list_end = std::min<uint64_t>(body + size, total);
        if (std::memcmp(c + 8, "movi", 4) == 0) { movi = body; movi_end = list_end; }
        else if (depth < 4) walk(body + 4, list_end, depth + 1);
      } else if (std::memcmp(c, "avih", 4) == 0 && size >= 40) {
        uint8_t h[40];
        if (!out.width && d.read(body, h, 40)) { out.width = int(le32(h + 32)); out.height = int(le32(h + 36)); }
      } else if (std::memcmp(c, "strf", 4) == 0 && size >= 12) {
        uint8_t h[12];
        if (d.read(body, h, 12)) {
          const int32_t height = int32_t(le32(h + 8));
          out.width = int(le32(h + 4));
          out.height = height < 0 ? -height : height;
        }
      } else if (std::memcmp(c, "idx1", 4) == 0) {
        have_index = true;
        const uint64_t index_end = std::min<uint64_t>(body + size, total);
        std::vector<uint8_t> index(size_t(index_end > body ? index_end - body : 0));
        if (!index.empty() && d.read(body, index.data(), index.size()))
          for (size_t e = 0; e + 16 <= index.size(); e += 16) {
            const uint8_t* entry = index.data() + e;
            if (entry[2] != 'd' || (entry[3] != 'c' && entry[3] != 'b')) continue;   // video chunks only (00dc / 00db)
            indexed.push_back({le32(entry + 8), le32(entry + 12)});
          }
      }
      if (next <= at) return;
      at = next;
    }
  };
  walk(12, total, 0);
  if (!movi) return fail("the AVI has no movi list");
  if (have_index && !indexed.empty()) {
    for (const auto& [off, size] : indexed) {
      const uint64_t data = movi + off + 8;   // the chunk's fourcc and size, then the JPEG
      if (data + size > total) break;
      out.frames.push_back({data, size});
    }
  } else {
    // render_dump writes movi's size only at the end: a list still marked 4 bytes long runs to the end of the file.
    const uint64_t end = movi_end > movi + 4 ? movi_end : total;
    for (uint64_t at = movi + 4; at + 8 <= end;) {
      uint8_t c[8];
      if (!d.read(at, c, 8)) break;
      const uint32_t size = le32(c + 4);
      if (at + 8 + size > total) break;
      if (c[2] == 'd' && (c[3] == 'c' || c[3] == 'b')) out.frames.push_back({at + 8, size});
      at += 8 + size + (size & 1);
    }
  }
  if (out.frames.empty()) return fail("the AVI has no video frames");
  return true;
}

// 16-bit PCM WAV, as host::audio writes --audio-dump. A header whose sizes were never filled in (the game stopped
// before audio_close) still reads: the data then runs to the end of the file.
struct Wav {
  uint32_t rate = 0;
  uint16_t channels = 0;
  std::vector<int16_t> samples;   // interleaved
  size_t frames() const { return channels ? samples.size() / channels : 0; }
};

inline bool parse_wav(const std::vector<uint8_t>& d, Wav& out, std::string* error) {
  out = {};
  auto fail = [&](const char* why) { if (error) *error = why; return false; };
  if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) != 0 || std::memcmp(d.data() + 8, "WAVE", 4) != 0) return fail("not a WAV file");
  uint16_t format = 0, bits = 0;
  for (size_t at = 12; at + 8 <= d.size();) {
    const uint8_t* c = d.data() + at;
    uint64_t size = le32(c + 4);
    const size_t body = at + 8;
    if (std::memcmp(c, "fmt ", 4) == 0 && size >= 16 && body + 16 <= d.size()) {
      format = le16(d.data() + body);
      out.channels = le16(d.data() + body + 2);
      out.rate = le32(d.data() + body + 4);
      bits = le16(d.data() + body + 14);
    } else if (std::memcmp(c, "data", 4) == 0) {
      if (size == 0 || body + size > d.size()) size = d.size() - body;
      if (format != 1 || bits != 16 || !out.channels || !out.rate) return fail("the sound is not 16-bit PCM");
      const size_t count = size_t(size) / 2 / out.channels * out.channels;
      out.samples.resize(count);
      std::memcpy(out.samples.data(), d.data() + body, count * 2);
      return true;
    }
    at = body + size_t(size) + (size & 1);
  }
  return fail("the WAV has no sound data");
}

// One output file. Pictures are RGB, width * 3 bytes a row, top row first; sound is 16-bit interleaved.
class Encoder {
 public:
  virtual ~Encoder() = default;
  virtual bool open(const std::filesystem::path& out, int width, int height, int fps, uint32_t rate, int channels,
                    std::string* error) = 0;
  virtual bool video(const uint8_t* rgb, int64_t frame, std::string* error) = 0;
  virtual bool audio(const int16_t* samples, size_t frames, int64_t first_frame, std::string* error) = 0;
  virtual bool finish(std::string* error) = 0;
};

// The platform's H.264 + AAC MP4 writer, or null when it cannot be made here.
std::unique_ptr<Encoder> make_encoder(std::string* error);

// Joins <dir>/framedump0.avi and <dir>/dspdump.wav into `out`. `progress` gets frames done and the total, and may
// return false to stop. False with a reason in *error.
using Progress = std::function<bool(size_t done, size_t total)>;
bool mux(const std::filesystem::path& dir, const std::filesystem::path& out, Encoder& encoder, const Progress& progress,
         std::string* error);

// `melee_source --mux-video <dir> <out.mp4>`: mux with the platform encoder. The exit code is 0 when the file was
// written; the reason is printed on stderr otherwise. Progress lines ("[MUX] done total") go to stdout.
int run_cli(const char* dir, const char* out);

}  // namespace video_export
