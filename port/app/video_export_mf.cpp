// Windows: the replay video export's MP4 writer (video_export.h), through Media Foundation's sink writer, which
// every Windows 10 and 11 has: H.264 from the system encoder (the graphics card's when it offers one) and AAC.
// The picture is handed over as NV12 (converted here with BT.709, the matrix the stream is marked with), so no
// colour converter has to be found; the sound is resampled to 48 kHz, since the AAC encoder takes 44.1 or 48 kHz only
// and the game mixes at 32 kHz.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_export.h"

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <codecapi.h>

#include <algorithm>
#include <cmath>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

namespace video_export {
namespace {

constexpr uint32_t kAacRate = 48000;

template <class T> void release(T*& p) { if (p) { p->Release(); p = nullptr; } }

std::string hr_text(HRESULT hr) {
  char text[16];
  std::snprintf(text, sizeof text, "0x%08lX", (unsigned long)hr);
  return text;
}

class MfEncoder : public Encoder {
 public:
  ~MfEncoder() override {
    release(writer_);
    if (mf_started_) MFShutdown();
    if (com_started_) CoUninitialize();
  }

  bool open(const std::filesystem::path& out, int width, int height, int fps, uint32_t rate, int channels,
            std::string* error) override {
    auto fail = [&](const char* what, HRESULT hr) {
      if (error) *error = std::string(what) + " (" + hr_text(hr) + ")";
      return false;
    };
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    com_started_ = SUCCEEDED(hr);
    if (FAILED(hr = MFStartup(MF_VERSION, MFSTARTUP_LITE))) return fail("Media Foundation is not available on this Windows", hr);
    mf_started_ = true;
    width_ = width;
    height_ = height;
    fps_ = fps;

    IMFAttributes* attributes = nullptr;
    MFCreateAttributes(&attributes, 3);
    attributes->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
    attributes->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
    attributes->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
    hr = MFCreateSinkWriterFromURL(out.wstring().c_str(), nullptr, attributes, &writer_);
    release(attributes);
    if (FAILED(hr)) return fail("cannot write the MP4 file", hr);

    // ---- picture: H.264 out, NV12 in
    IMFMediaType* type = nullptr;
    MFCreateMediaType(&type);
    type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
    type->SetUINT32(MF_MT_AVG_BITRATE, UINT32(std::min<int64_t>(int64_t(width) * height * fps / 6, 60000000)));
    type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    type->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
    type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
    MFSetAttributeSize(type, MF_MT_FRAME_SIZE, UINT32(width), UINT32(height));
    MFSetAttributeRatio(type, MF_MT_FRAME_RATE, UINT32(fps), 1);
    MFSetAttributeRatio(type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    hr = writer_->AddStream(type, &video_stream_);
    release(type);
    if (FAILED(hr)) return fail("this Windows has no H.264 encoder (on Windows N, install the Media Feature Pack)", hr);
    MFCreateMediaType(&type);
    type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
    type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
    type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
    type->SetUINT32(MF_MT_DEFAULT_STRIDE, UINT32(width));
    MFSetAttributeSize(type, MF_MT_FRAME_SIZE, UINT32(width), UINT32(height));
    MFSetAttributeRatio(type, MF_MT_FRAME_RATE, UINT32(fps), 1);
    MFSetAttributeRatio(type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    hr = writer_->SetInputMediaType(video_stream_, type, nullptr);
    release(type);
    if (FAILED(hr)) return fail("the H.264 encoder refused the picture size", hr);

    // ---- sound: AAC out, 16-bit PCM at 48 kHz in
    if (channels > 0 && rate > 0) {
      channels_ = std::min(channels, 2);
      in_channels_ = channels;
      in_rate_ = rate;
      MFCreateMediaType(&type);
      type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
      type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
      type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
      type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kAacRate);
      type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, UINT32(channels_));
      type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);   // 192 kb/s
      hr = writer_->AddStream(type, &audio_stream_);
      release(type);
      if (FAILED(hr)) return fail("this Windows has no AAC encoder", hr);
      MFCreateMediaType(&type);
      type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
      type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
      type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
      type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kAacRate);
      type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, UINT32(channels_));
      type->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, UINT32(channels_ * 2));
      type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, kAacRate * UINT32(channels_) * 2);
      hr = writer_->SetInputMediaType(audio_stream_, type, nullptr);
      release(type);
      if (FAILED(hr)) return fail("the AAC encoder refused the sound format", hr);
      have_audio_ = true;
    }
    if (FAILED(hr = writer_->BeginWriting())) return fail("cannot start writing the MP4 file", hr);
    nv12_.resize(size_t(width) * height * 3 / 2);
    return true;
  }

  bool video(const uint8_t* rgb, int64_t frame, std::string* error) override {
    to_nv12(rgb);
    IMFMediaBuffer* buffer = nullptr;
    HRESULT hr = MFCreateMemoryBuffer(DWORD(nv12_.size()), &buffer);
    if (FAILED(hr)) return fail(error, "out of memory", hr);
    BYTE* data = nullptr;
    buffer->Lock(&data, nullptr, nullptr);
    std::memcpy(data, nv12_.data(), nv12_.size());
    buffer->Unlock();
    buffer->SetCurrentLength(DWORD(nv12_.size()));
    const LONGLONG duration = 10000000LL / fps_;
    hr = write(video_stream_, buffer, frame * 10000000LL / fps_, duration);
    release(buffer);
    return SUCCEEDED(hr) || fail(error, "the H.264 encoder stopped", hr);
  }

  bool audio(const int16_t* samples, size_t frames, int64_t, std::string* error) override {
    if (!have_audio_) return true;
    // Linear resampling from the game's rate to 48 kHz, carried across calls.
    std::vector<int16_t> out;
    out.reserve(size_t(double(frames) * kAacRate / in_rate_ + 2) * channels_);
    const double step = double(in_rate_) / kAacRate;
    for (size_t i = 0; i < frames; ++i) {
      const int16_t* cur = samples + i * in_channels_;
      while (phase_ < 1.0) {
        for (int c = 0; c < channels_; ++c) {
          const double a = last_[c], b = cur[c];
          out.push_back(int16_t(std::lround(a + (b - a) * phase_)));
        }
        phase_ += step;
      }
      phase_ -= 1.0;
      for (int c = 0; c < channels_; ++c) last_[c] = cur[c];
    }
    if (out.empty()) return true;
    const size_t bytes = out.size() * 2;
    IMFMediaBuffer* buffer = nullptr;
    HRESULT hr = MFCreateMemoryBuffer(DWORD(bytes), &buffer);
    if (FAILED(hr)) return fail(error, "out of memory", hr);
    BYTE* data = nullptr;
    buffer->Lock(&data, nullptr, nullptr);
    std::memcpy(data, out.data(), bytes);
    buffer->Unlock();
    buffer->SetCurrentLength(DWORD(bytes));
    const int64_t count = int64_t(out.size() / channels_);
    hr = write(audio_stream_, buffer, audio_written_ * 10000000LL / kAacRate, count * 10000000LL / kAacRate);
    audio_written_ += count;
    release(buffer);
    return SUCCEEDED(hr) || fail(error, "the AAC encoder stopped", hr);
  }

  bool finish(std::string* error) override {
    const HRESULT hr = writer_->Finalize();
    release(writer_);
    return SUCCEEDED(hr) || fail(error, "cannot finish the MP4 file", hr);
  }

 private:
  static bool fail(std::string* error, const char* what, HRESULT hr) {
    if (error) *error = std::string(what) + " (" + hr_text(hr) + ")";
    return false;
  }

  HRESULT write(DWORD stream, IMFMediaBuffer* buffer, LONGLONG time, LONGLONG duration) {
    IMFSample* sample = nullptr;
    HRESULT hr = MFCreateSample(&sample);
    if (SUCCEEDED(hr)) hr = sample->AddBuffer(buffer);
    if (SUCCEEDED(hr)) hr = sample->SetSampleTime(time);
    if (SUCCEEDED(hr)) hr = sample->SetSampleDuration(duration);
    if (SUCCEEDED(hr)) hr = writer_->WriteSample(stream, sample);
    release(sample);
    return hr;
  }

  // RGB (top row first) to NV12, BT.709 limited range; chroma is the average of each 2 x 2 block.
  void to_nv12(const uint8_t* rgb) {
    const int w = width_, h = height_;
    uint8_t* y_plane = nv12_.data();
    uint8_t* uv_plane = nv12_.data() + size_t(w) * h;
    for (int y = 0; y < h; ++y) {
      const uint8_t* row = rgb + size_t(y) * w * 3;
      uint8_t* out = y_plane + size_t(y) * w;
      for (int x = 0; x < w; ++x) {
        const int r = row[x * 3], g = row[x * 3 + 1], b = row[x * 3 + 2];
        out[x] = uint8_t(16 + ((47 * r + 157 * g + 16 * b + 128) >> 8));
      }
    }
    for (int y = 0; y < h; y += 2) {
      const uint8_t* r0 = rgb + size_t(y) * w * 3;
      const uint8_t* r1 = r0 + size_t(w) * 3;
      uint8_t* out = uv_plane + size_t(y / 2) * w;
      for (int x = 0; x < w; x += 2) {
        const int r = (r0[x * 3] + r0[x * 3 + 3] + r1[x * 3] + r1[x * 3 + 3] + 2) >> 2;
        const int g = (r0[x * 3 + 1] + r0[x * 3 + 4] + r1[x * 3 + 1] + r1[x * 3 + 4] + 2) >> 2;
        const int b = (r0[x * 3 + 2] + r0[x * 3 + 5] + r1[x * 3 + 2] + r1[x * 3 + 5] + 2) >> 2;
        out[x] = uint8_t(std::clamp(128 + ((-26 * r - 87 * g + 112 * b + 128) >> 8), 16, 240));
        out[x + 1] = uint8_t(std::clamp(128 + ((112 * r - 102 * g - 10 * b + 128) >> 8), 16, 240));
      }
    }
  }

  IMFSinkWriter* writer_ = nullptr;
  DWORD video_stream_ = 0, audio_stream_ = 0;
  bool com_started_ = false, mf_started_ = false, have_audio_ = false;
  int width_ = 0, height_ = 0, fps_ = 60, channels_ = 0, in_channels_ = 0;
  uint32_t in_rate_ = 0;
  double phase_ = 0.0;
  int16_t last_[2] = {0, 0};
  int64_t audio_written_ = 0;
  std::vector<uint8_t> nv12_;
};

}  // namespace

std::unique_ptr<Encoder> make_encoder(std::string*) { return std::make_unique<MfEncoder>(); }

}  // namespace video_export
