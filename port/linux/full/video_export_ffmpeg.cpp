// Linux: the replay video export's MP4 writer (video_export.h), through FFmpeg's libraries, which the Source Port
// already carries for its music and menu videos (linux_media.cpp). H.264 where the libraries have an encoder for it
// (libx264, then OpenH264), else MPEG-4 Part 2, which every FFmpeg build has; the sound is AAC.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_export.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace video_export {
namespace {

std::string av_text(int err) {
  char text[AV_ERROR_MAX_STRING_SIZE] = {};
  av_strerror(err, text, sizeof text);
  return text;
}

class FfmpegEncoder : public Encoder {
 public:
  ~FfmpegEncoder() override { close(); }

  bool open(const std::filesystem::path& out, int width, int height, int fps, uint32_t rate, int channels,
            std::string* error) override {
    auto fail = [&](const std::string& why) { if (error) *error = why; close(); return false; };
    int err = avformat_alloc_output_context2(&format_, nullptr, "mp4", out.string().c_str());
    if (err < 0 || !format_) return fail("cannot make an MP4 file (" + av_text(err) + ")");

    // ---- picture
    const AVCodec* codec = nullptr;
    for (const char* name : {"libx264", "libopenh264", "mpeg4"})
      if ((codec = avcodec_find_encoder_by_name(name)) != nullptr) break;
    if (!codec) return fail("this system's FFmpeg has no video encoder");
    video_stream_ = avformat_new_stream(format_, nullptr);
    video_ = avcodec_alloc_context3(codec);
    if (!video_stream_ || !video_) return fail("out of memory");
    video_->width = width;
    video_->height = height;
    video_->time_base = AVRational{1, fps};
    video_->framerate = AVRational{fps, 1};
    video_->pix_fmt = AV_PIX_FMT_YUV420P;
    video_->gop_size = fps * 2;
    if (std::string(codec->name) == "libx264") {
      av_opt_set(video_->priv_data, "preset", "veryfast", 0);
      av_opt_set(video_->priv_data, "crf", "20", 0);
    } else {
      video_->bit_rate = int64_t(width) * height * fps / 6;   // about 20 Mb/s at 1080p60: plenty for MPEG-4 Part 2
    }
    if (format_->oformat->flags & AVFMT_GLOBALHEADER) video_->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    if ((err = avcodec_open2(video_, codec, nullptr)) < 0) return fail(std::string("cannot start the ") + codec->name + " encoder (" + av_text(err) + ")");
    avcodec_parameters_from_context(video_stream_->codecpar, video_);
    video_stream_->time_base = video_->time_base;
    picture_ = av_frame_alloc();
    picture_->format = video_->pix_fmt;
    picture_->width = width;
    picture_->height = height;
    if (!picture_ || av_frame_get_buffer(picture_, 0) < 0) return fail("out of memory");
    scale_ = sws_getContext(width, height, AV_PIX_FMT_RGB24, width, height, AV_PIX_FMT_YUV420P, SWS_BICUBIC, nullptr, nullptr, nullptr);
    if (!scale_) return fail("cannot convert the picture");
    width_ = width;

    // ---- sound
    if (channels > 0 && rate > 0) {
      const AVCodec* aac = avcodec_find_encoder(AV_CODEC_ID_AAC);
      if (!aac) return fail("this system's FFmpeg has no AAC encoder");
      audio_stream_ = avformat_new_stream(format_, nullptr);
      audio_ = avcodec_alloc_context3(aac);
      if (!audio_stream_ || !audio_) return fail("out of memory");
      audio_->sample_fmt = AV_SAMPLE_FMT_FLTP;
      audio_->sample_rate = int(rate);
      av_channel_layout_default(&audio_->ch_layout, channels);
      audio_->bit_rate = 192000;
      audio_->time_base = AVRational{1, int(rate)};
      if (format_->oformat->flags & AVFMT_GLOBALHEADER) audio_->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
      if ((err = avcodec_open2(audio_, aac, nullptr)) < 0) return fail("cannot start the AAC encoder (" + av_text(err) + ")");
      avcodec_parameters_from_context(audio_stream_->codecpar, audio_);
      audio_stream_->time_base = audio_->time_base;
      AVChannelLayout in_layout;
      av_channel_layout_default(&in_layout, channels);
      if (swr_alloc_set_opts2(&resample_, &audio_->ch_layout, AV_SAMPLE_FMT_FLTP, int(rate), &in_layout, AV_SAMPLE_FMT_S16,
                              int(rate), 0, nullptr) < 0 || swr_init(resample_) < 0)
        return fail("cannot convert the sound");
      channels_ = channels;
      chunk_ = audio_->frame_size > 0 ? audio_->frame_size : 1024;
    }

    if (!(format_->oformat->flags & AVFMT_NOFILE) && (err = avio_open(&format_->pb, out.string().c_str(), AVIO_FLAG_WRITE)) < 0)
      return fail("cannot write " + out.string() + " (" + av_text(err) + ")");
    if ((err = avformat_write_header(format_, nullptr)) < 0) return fail("cannot write the MP4 header (" + av_text(err) + ")");
    return true;
  }

  bool video(const uint8_t* rgb, int64_t frame, std::string* error) override {
    if (av_frame_make_writable(picture_) < 0) { if (error) *error = "out of memory"; return false; }
    const uint8_t* src[1] = {rgb};
    const int stride[1] = {width_ * 3};
    sws_scale(scale_, src, stride, 0, picture_->height, picture_->data, picture_->linesize);
    picture_->pts = frame;
    return send(video_, video_stream_, picture_, error);
  }

  bool audio(const int16_t* samples, size_t frames, int64_t, std::string* error) override {
    if (!audio_) return true;
    pending_.insert(pending_.end(), samples, samples + frames * channels_);
    return drain_audio(false, error);
  }

  bool finish(std::string* error) override {
    if (audio_ && (!drain_audio(true, error) || !send(audio_, audio_stream_, nullptr, error))) return false;
    if (!send(video_, video_stream_, nullptr, error)) return false;
    const int err = av_write_trailer(format_);
    close();
    if (err < 0) { if (error) *error = "cannot finish the MP4 file (" + av_text(err) + ")"; return false; }
    return true;
  }

 private:
  // AAC takes whole frames of chunk_ samples; the last, short one is padded with silence.
  bool drain_audio(bool last, std::string* error) {
    const size_t per = size_t(chunk_) * channels_;
    while (pending_.size() >= per || (last && !pending_.empty())) {
      const size_t take = std::min(per, pending_.size());
      std::vector<int16_t> block(pending_.begin(), pending_.begin() + take);
      block.resize(per, 0);
      pending_.erase(pending_.begin(), pending_.begin() + take);
      AVFrame* f = av_frame_alloc();
      f->format = AV_SAMPLE_FMT_FLTP;
      f->nb_samples = chunk_;
      av_channel_layout_copy(&f->ch_layout, &audio_->ch_layout);
      f->sample_rate = audio_->sample_rate;
      if (av_frame_get_buffer(f, 0) < 0) { av_frame_free(&f); if (error) *error = "out of memory"; return false; }
      const uint8_t* in[1] = {reinterpret_cast<const uint8_t*>(block.data())};
      swr_convert(resample_, f->data, chunk_, in, chunk_);
      f->pts = audio_pts_;
      audio_pts_ += chunk_;
      const bool ok = send(audio_, audio_stream_, f, error);
      av_frame_free(&f);
      if (!ok) return false;
    }
    return true;
  }

  bool send(AVCodecContext* codec, AVStream* stream, AVFrame* frame, std::string* error) {
    int err = avcodec_send_frame(codec, frame);
    if (err < 0 && err != AVERROR_EOF) { if (error) *error = "the encoder refused a frame (" + av_text(err) + ")"; return false; }
    AVPacket* packet = av_packet_alloc();
    while ((err = avcodec_receive_packet(codec, packet)) >= 0) {
      av_packet_rescale_ts(packet, codec->time_base, stream->time_base);
      packet->stream_index = stream->index;
      err = av_interleaved_write_frame(format_, packet);
      if (err < 0) { av_packet_free(&packet); if (error) *error = "cannot write the MP4 file (" + av_text(err) + ")"; return false; }
    }
    av_packet_free(&packet);
    return true;
  }

  void close() {
    if (scale_) { sws_freeContext(scale_); scale_ = nullptr; }
    if (resample_) swr_free(&resample_);
    if (picture_) av_frame_free(&picture_);
    if (video_) avcodec_free_context(&video_);
    if (audio_) avcodec_free_context(&audio_);
    if (format_) {
      if (!(format_->oformat->flags & AVFMT_NOFILE) && format_->pb) avio_closep(&format_->pb);
      avformat_free_context(format_);
      format_ = nullptr;
    }
  }

  AVFormatContext* format_ = nullptr;
  AVCodecContext *video_ = nullptr, *audio_ = nullptr;
  AVStream *video_stream_ = nullptr, *audio_stream_ = nullptr;
  AVFrame* picture_ = nullptr;
  SwsContext* scale_ = nullptr;
  SwrContext* resample_ = nullptr;
  std::vector<int16_t> pending_;
  int width_ = 0, channels_ = 0, chunk_ = 1024;
  int64_t audio_pts_ = 0;
};

}  // namespace

std::unique_ptr<Encoder> make_encoder(std::string*) { return std::make_unique<FfmpegEncoder>(); }

}  // namespace video_export
