// Replay video export: the AVI's JPEG frames and the WAV's sound, fed to the platform encoder in step
// (video_export.h). One frame's worth of sound follows each frame, so the encoder sees them interleaved.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_export.h"

#include <cstdio>
#include <cstdlib>

// stb_image's JPEG decoder, kept private to this file as the other users of stb_image keep theirs.
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

namespace video_export {

bool mux(const std::filesystem::path& dir, const std::filesystem::path& out, Encoder& encoder, const Progress& progress,
         std::string* error) {
  auto fail = [&](const std::string& why) { if (error) *error = why; return false; };
  FileSource avi(dir / "framedump0.avi");
  if (!avi.ok()) return fail("the rendered picture (framedump0.avi) is missing");
  AviFrames frames;
  std::string why;
  if (!parse_avi(avi, frames, &why)) return fail("framedump0.avi: " + why);
  Wav wav;
  {
    std::vector<uint8_t> bytes;
    // No sound is not fatal: the video is still worth having (a replay played with --volume 0 still dumps sound,
    // so this is only a game that could not open the dump).
    if (read_file(dir / "dspdump.wav", bytes) && !parse_wav(bytes, wav, &why)) return fail("dspdump.wav: " + why);
  }
  std::vector<uint8_t> jpeg, rgb;
  int width = 0, height = 0;
  bool opened = false;
  const size_t total = frames.frames.size();
  size_t sound_done = 0;
  for (size_t i = 0; i < total; ++i) {
    const auto [at, size] = frames.frames[i];
    jpeg.resize(size);
    if (!avi.read(at, jpeg.data(), size)) return fail("framedump0.avi ends early");
    int w = 0, h = 0, n = 0;
    stbi_uc* pixels = stbi_load_from_memory(jpeg.data(), int(size), &w, &h, &n, 3);
    if (!pixels) continue;   // a damaged frame is left out; the sound keeps its own clock
    if (!opened) {
      // H.264 in 4:2:0 needs even sides: the odd last row or column is left out.
      width = w & ~1;
      height = h & ~1;
      if (width < 2 || height < 2) { stbi_image_free(pixels); return fail("the rendered picture is too small"); }
      if (!encoder.open(out, width, height, kFps, wav.rate, wav.channels, &why)) { stbi_image_free(pixels); return fail(why); }
      opened = true;
      rgb.resize(size_t(width) * height * 3);
    }
    if (w < width || h < height) { stbi_image_free(pixels); continue; }   // a resize mid-replay: render_dump skips those too
    for (int y = 0; y < height; ++y) std::memcpy(rgb.data() + size_t(y) * width * 3, pixels + size_t(y) * w * 3, size_t(width) * 3);
    stbi_image_free(pixels);
    if (!encoder.video(rgb.data(), int64_t(i), &why)) return fail(why);
    if (wav.channels) {
      // The sound up to the end of this frame.
      const size_t due = std::min(wav.frames(), size_t((uint64_t(i) + 1) * wav.rate / kFps));
      if (due > sound_done) {
        if (!encoder.audio(wav.samples.data() + sound_done * wav.channels, due - sound_done, int64_t(sound_done), &why)) return fail(why);
        sound_done = due;
      }
    }
    if (progress && !progress(i + 1, total)) return fail("stopped");
  }
  if (!opened) return fail("no frame of framedump0.avi could be read");
  // Sound past the last picture (the game's sound runs a little past the last frame drawn): up to half a second.
  if (wav.channels && sound_done < wav.frames()) {
    const size_t end = std::min(wav.frames(), sound_done + wav.rate / 2);
    if (!encoder.audio(wav.samples.data() + sound_done * wav.channels, end - sound_done, int64_t(sound_done), &why)) return fail(why);
  }
  if (!encoder.finish(&why)) return fail(why);
  return true;
}

int run_cli(const char* dir, const char* out) {
  std::string why;
  auto encoder = make_encoder(&why);
  if (!encoder) { std::fprintf(stderr, "video export: %s\n", why.c_str()); return 3; }
  size_t last_percent = size_t(-1);
  const bool ok = mux(std::filesystem::u8path(dir), std::filesystem::u8path(out), *encoder,
                      [&](size_t done, size_t total) {
                        const size_t percent = total ? done * 100 / total : 100;
                        if (percent != last_percent) {
                          last_percent = percent;
                          std::printf("[MUX] %zu %zu\n", done, total);
                          std::fflush(stdout);
                        }
                        return true;
                      },
                      &why);
  if (!ok) {
    std::fprintf(stderr, "video export: %s\n", why.c_str());
    std::error_code ec;
    std::filesystem::remove(std::filesystem::u8path(out), ec);   // never leave half a file under the player's name
    return 1;
  }
  return 0;
}

}  // namespace video_export
