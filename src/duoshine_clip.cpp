/**
 * @file src/duoshine_clip.cpp
 * @brief DuoShine: definitions for test clips.
 */
// standard includes
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

// lib includes
#include <boost/endian/conversion.hpp>
#include <nlohmann/json.hpp>

// local includes
#include "config.h"
#include "duoshine.h"
#include "duoshine_clip.h"
#include "globals.h"
#include "logging.h"
#include "platform/common.h"
#include "pyrowave_encode.h"
#include "video.h"
#if defined(SUNSHINE_BUILD_VULKAN)
  #include "platform/linux/vulkan_encode.h"
extern "C" {
  #include <libavutil/hwcontext_vulkan.h>
}
#endif

using namespace std::literals;

// What video.cpp does for a stream, and video.h doesn't name
namespace video {
  std::unique_ptr<platf::encode_device_t> make_encode_device(platf::display_t &disp, const encoder_t &encoder, const config_t &config);
  std::unique_ptr<encode_session_t> make_encode_session(platf::display_t *disp, const encoder_t &encoder, const config_t &config, int width, int height, std::unique_ptr<platf::encode_device_t> encode_device);
  int encode(int64_t frame_nr, encode_session_t &session, safe::mail_raw_t::queue_t<packet_t> &packets, void *channel_data, std::optional<std::chrono::steady_clock::time_point> frame_timestamp);
}  // namespace video

// And what stream.cpp does to a key frame before it is sent
namespace stream {
  std::vector<uint8_t> replace(const std::string_view &original, const std::string_view &old, const std::string_view &_new);
}  // namespace stream

namespace duoshine::clip {
  namespace {
    using nlohmann::json;
    using std::chrono::steady_clock;

    /// Takes a picture in memory to the graphics card, as the encoder for a stream would have it there.
    struct upload_t: platf::avcodec_encode_device_t {
      explicit upload_t(video::config_t config):
          config {std::move(config)} {}

      void init_codec_options(AVCodecContext *ctx, AVDictionary **) override {
        // What the devices for a stream do
        if (config::video.vk.rc_mode == 4 && ctx->pix_fmt == AV_PIX_FMT_VULKAN) {
          ctx->rc_min_rate = 0;
        }
        if (!ctx->rc_buffer_size && ctx->hw_frames_ctx) {
          ctx->rc_buffer_size = (int) (ctx->bit_rate / std::max(config.framerate, 1));
        }
      }

      void init_hwframes(AVHWFramesContext *frames) override {
#if defined(SUNSHINE_BUILD_VULKAN)
        if (frames->format == AV_PIX_FMT_VULKAN) {
          // As vk_vram_t has them
          frames->initial_pool_size = 4;
          auto vulkan = (AVVulkanFramesContext *) frames->hwctx;
          vulkan->tiling = VK_IMAGE_TILING_OPTIMAL;
          vulkan->usage = (VkImageUsageFlagBits) (VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_VIDEO_ENCODE_SRC_BIT_KHR);
        }
#endif
      }

      video::config_t config;
    };

    struct picture_t: platf::img_t {
      std::vector<std::uint8_t> memory;
    };

    /// A screen that exists only in memory.
    class memory_display_t: public platf::display_t {
    public:
      memory_display_t(const video::config_t &config, platf::mem_type_e type):
          config {config},
          type {type} {
        width = env_width = logical_width = env_logical_width = config.width;
        height = env_height = logical_height = env_logical_height = config.height;
      }

      platf::capture_e capture(const push_captured_image_cb_t &, const pull_free_image_cb_t &, bool *) override {
        return platf::capture_e::error;
      }

      std::shared_ptr<platf::img_t> alloc_img() override {
        auto img = std::make_shared<picture_t>();
        img->width = width;
        img->height = height;
        img->pixel_pitch = 4;
        img->row_pitch = width * 4;
        img->memory.resize((std::size_t) img->row_pitch * height);
        img->data = img->memory.data();
        return img;
      }

      int dummy_img(platf::img_t *) override {
        return 0;
      }

      std::unique_ptr<platf::avcodec_encode_device_t> make_avcodec_encode_device(platf::pix_fmt_e) override {
        // Windows' own encoders want pictures on a Direct3D device, which this has none of.
        if (type == platf::mem_type_e::dxgi) {
          return nullptr;
        }
        auto device = std::make_unique<upload_t>(config);
#if defined(SUNSHINE_BUILD_VULKAN)
        if (type == platf::mem_type_e::vulkan) {
          // The graphics card is picked as for a stream
          device->data = (void *) &vk::vulkan_init_avcodec_hardware_input_buffer;
          device->from_memory = true;
        }
#endif
        return device;
      }

      bool is_hdr() override {
        return config.wantsHdr;
      }

      bool get_hdr_metadata(SS_HDR_METADATA &metadata) override {
        std::memset(&metadata, 0, sizeof(metadata));
        if (!config.wantsHdr) {
          return false;
        }
        // Rec. 2020, as for a captured HDR screen
        metadata.displayPrimaries[0] = {(uint16_t) (0.708 * 50000), (uint16_t) (0.292 * 50000)};
        metadata.displayPrimaries[1] = {(uint16_t) (0.170 * 50000), (uint16_t) (0.797 * 50000)};
        metadata.displayPrimaries[2] = {(uint16_t) (0.131 * 50000), (uint16_t) (0.046 * 50000)};
        metadata.whitePoint = {(uint16_t) (0.3127 * 50000), (uint16_t) (0.3290 * 50000)};
        metadata.maxDisplayLuminance = 1000;
        metadata.minDisplayLuminance = 1;
        return true;
      }

    private:
      video::config_t config;
      platf::mem_type_e type;
    };

    struct result_t {
      std::string clip;
      std::string refused;
    };

    std::atomic<unsigned> streams {0};  // goes up each time a stream starts
    std::atomic<bool> busy {false};  // a clip is being made
    std::mutex mutex;  // for the two below
    std::condition_variable finished;
    int answering = 0;  // requests that wait for their answer

    void append(std::string &to, std::uint32_t value) {
      value = boost::endian::native_to_little(value);
      to.append(reinterpret_cast<const char *>(&value), sizeof(value));
    }

    video::config_t config_for(const wish_t &wish) {
      video::config_t config {};
      // Encoders want even sizes
      config.width = wish.width & ~1;
      config.height = wish.height & ~1;
      config.framerate = wish.fps;
      config.bitrate = wish.kilobits;
      config.slicesPerFrame = 1;
      config.numRefFrames = 1;
      config.videoFormat = wish.format;
      config.dynamicRange = wish.bits == 10;
      config.chromaSamplingType = wish.full_colour;
      config.wantsHdr = wish.hdr && config.dynamicRange;
      config.encoderCscMode = (config.wantsHdr ? 2 : 1) << 1;  // BT.2020 or BT.709, narrow range
      config.largestFrame = (int) duoshine::largest_frame(1392);  // the packets of a stream at home
      return config;
    }

    std::string encode_clip(const video::config_t &config, const video::encoder_t &encoder, int frames, const std::function<const char *()> &stop, std::string &clip) {
      memory_display_t display {config, config.videoFormat == pyrowave::VIDEO_FORMAT ? platf::mem_type_e::system : encoder.platform_formats->dev_type};
      auto device = video::make_encode_device(display, encoder, config);
      if (!device) {
        return "This PC can't make a test clip with its encoder.";
      }
      auto session = video::make_encode_session(&display, encoder, config, display.width, display.height, std::move(device));
      if (!session) {
        return "The encoder couldn't be started for this clip.";
      }
      auto picture = display.alloc_img();
      // A queue of its own, so that nothing of this reaches a stream
      auto own_mail = std::make_shared<safe::mail_raw_t>();
      auto packets = own_mail->queue<video::packet_t>(mail::video_packets);

      clip = "DUOC";
      append(clip, (std::uint32_t) frames);
      std::size_t bytes = 0;
      int made = 0;
      session->request_idr_frame();
      for (int number = 0; made < frames; number++) {
        if (auto why = stop()) {
          return why;
        }
        // An encoder may hold a few back, but not this many
        if (number >= frames + 32) {
          return "The encoder handed back too few pictures.";
        }
        draw(picture->data, picture->width, picture->height, picture->row_pitch, number, config.wantsHdr);
        if (session->convert(*picture) || video::encode(number + 1, *session, packets, nullptr, {})) {
          return "The encoder failed.";
        }
        session->request_normal_frame();

        while (made < frames && packets->peek()) {
          auto packet = packets->pop();
          std::string_view payload {(const char *) packet->data(), packet->data_size()};
          std::vector<uint8_t> replaced;
          if (packet->is_idr() && packet->replacements) {
            for (auto &replacement : *packet->replacements) {
              replaced = stream::replace(payload, replacement.old, replacement._new);
              payload = {(const char *) replaced.data(), replaced.size()};
            }
          }
          if (!made && !packet->is_idr()) {
            return "The encoder didn't begin with a key frame.";
          }
          bytes += payload.size();
          if (bytes > MOST_BYTES) {
            return "The clip is too large.";
          }
          append(clip, (std::uint32_t) payload.size());
          append(clip, packet->is_idr() ? 1 : 0);
          clip.append(payload);
          ++made;
        }
      }
      return {};
    }

    result_t build(const wish_t &wish, unsigned streams_before) {
      const auto until = steady_clock::now() + TIME_LIMIT;
      auto stop = [&]() -> const char * {
        if (streams != streams_before) {
          return "A game is being streamed.";
        }
        if (video::encoder_wanted()) {
          return "The PC needs its encoder for itself.";
        }
        if (steady_clock::now() > until) {
          return "The clip took too long to make.";
        }
        return nullptr;
      };

      result_t result;
      auto config = config_for(wish);
      auto done = video::with_encoder([&](const video::encoder_t *chosen) {
        const bool pyrowave = config.videoFormat == pyrowave::VIDEO_FORMAT;
        if (!pyrowave && !chosen) {
          result.refused = "This PC hasn't found an encoder yet.";
        } else if (!video::can_encode(config)) {
          result.refused = "This PC can't encode that.";
        } else {
          try {
            result.refused = encode_clip(config, chosen ? *chosen : video::software, wish.frames, stop, result.clip);
          } catch (const std::exception &e) {
            BOOST_LOG(warning) << "DuoShine: a test clip failed: "sv << e.what();
            result.refused = "The clip couldn't be made.";
          }
        }
      });
      if (!done) {
        result.refused = "The PC is looking for its encoder. Try again in a moment.";
      }
      if (!result.refused.empty()) {
        result.clip.clear();
      }
      return result;
    }

    std::string refusal(const std::string &why) {
      return json {{"refused", why}}.dump();
    }
  }  // namespace

  int format_of(std::string_view name) {
    if (name == "h264") {
      return 0;
    }
    if (name == "hevc") {
      return 1;
    }
    if (name == "av1") {
      return 2;
    }
    if (name == "pyrowave") {
      return pyrowave::VIDEO_FORMAT;
    }
    return -1;
  }

  std::string wrong_with(const wish_t &wish) {
    if (wish.format < 0) {
      return "That codec isn't known.";
    }
    if (wish.width < 128 || wish.width > 8192 || wish.height < 128 || wish.height > 8192) {
      return "The size is out of range.";
    }
    if (wish.fps < 10 || wish.fps > 480) {
      return "The frame rate is out of range.";
    }
    if (wish.kilobits < 500 || wish.kilobits > 2'400'000) {
      return "The bitrate is out of range.";
    }
    if (wish.bits != 8 && wish.bits != 10) {
      return "Only 8 or 10 bits.";
    }
    if (wish.frames < 8 || wish.frames > 64) {
      return "The number of frames is out of range.";
    }
    if ((std::uint64_t) wish.frames * wish.kilobits * 125 / wish.fps > MOST_BYTES) {
      return "The clip would be too large.";
    }
    return {};
  }

  void draw(std::uint8_t *pixels, int width, int height, std::size_t stride, int number, bool hdr) {
    auto mix = [](std::uint32_t a, std::uint32_t b) {
      auto h = a * 0x9E3779B1u ^ b * 0x85EBCA77u;
      h = (h ^ h >> 15) * 0x2C1B3C6Du;
      return h ^ h >> 13;
    };
    // Where the noise is: a sixth of the picture, going across it
    const int noise_width = width * 2 / 5;
    const int noise_height = height * 2 / 5;
    const int noise_x = (int) ((std::int64_t) number * 23 % std::max(1, width - noise_width));
    const int noise_y = (int) ((std::int64_t) number * 17 % std::max(1, height - noise_height));
    // PQ 0.58 is about the brightness of white without HDR
    const std::uint32_t light = hdr ? 148 : 256;

    for (int y = 0; y < height; y++) {
      auto row = pixels + y * stride;
      // The picture behind is larger than the screen, and this much of it has gone by
      const auto Y = (std::uint32_t) y + (std::uint32_t) number * 3;
      const bool text = Y / 16 % 9 < 3;
      const bool noisy_row = y >= noise_y && y < noise_y + noise_height;
      auto noise = mix((std::uint32_t) number + 1, (std::uint32_t) y) | 1;
      for (int x = 0; x < width; x++) {
        const auto X = (std::uint32_t) x + (std::uint32_t) number * 7;
        std::uint32_t r;
        std::uint32_t g;
        std::uint32_t b;
        if (noisy_row && x >= noise_x && x < noise_x + noise_width) {
          noise ^= noise << 13;
          noise ^= noise >> 17;
          noise ^= noise << 5;
          r = noise & 255;
          g = noise >> 8 & 255;
          b = noise >> 16 & 255;
        } else if (text && X / 512 % 2 == 0) {
          // Small letters, light on dark: dots of 2x2 in cells of 12x16
          const auto column = X % 12;
          const auto line = Y % 16;
          const bool dot = column < 10 && line >= 2 && line < 14 && mix(X / 12, Y / 16) >> ((line / 2 * 5 + column / 2) % 31) & 1;
          r = g = b = dot ? 230 : 24;
        } else {
          const auto block = mix(X / 48, Y / 40);
          const auto grain = mix(X / 2, Y / 2) & 31;
          r = (block & 127) + (X >> 2 & 63) + grain;
          g = (block >> 8 & 127) + (Y >> 2 & 63) + grain;
          b = (block >> 16 & 127) + ((X + Y) >> 3 & 63) + grain;
        }
        // Thin lines of strong colour, over everything
        if ((X + 2 * Y) % 181 == 0) {
          r = 255;
          g = b = 0;
        } else if ((3 * X + 251 * 4096 - Y) % 251 == 0) {
          g = b = 255;
          r = 0;
        } else if (Y % 127 == 0) {
          r = g = 255;
          b = 0;
        }
        row[x * 4] = (std::uint8_t) (b * light >> 8);
        row[x * 4 + 1] = (std::uint8_t) (g * light >> 8);
        row[x * 4 + 2] = (std::uint8_t) (r * light >> 8);
        row[x * 4 + 3] = 255;
      }
    }
  }

  void make(const wish_t &wish, std::function<void(const std::string &type, const std::string &body)> answer) {
    if (auto why = wrong_with(wish); !why.empty()) {
      answer("application/json", refusal(why));
      return;
    }
    if (busy.exchange(true)) {
      answer("application/json", refusal("The PC is still busy with another clip."));
      return;
    }
    {
      std::lock_guard lock {mutex};
      ++answering;
    }
    // The server that asked has one thread for everything, so it is answered from another one.
    std::thread {[wish, answer = std::move(answer), before = streams.load()]() mutable {
      auto job = std::make_shared<std::promise<result_t>>();
      auto made = job->get_future();
      // Its own thread, so that there is an answer even when the graphics driver never returns
      std::thread {[job, wish, before]() {
        platf::set_thread_name("trial::clip");
        BOOST_LOG(info) << "DuoShine: making a test clip, "sv << wish.width << 'x' << wish.height << '@' << wish.fps << ' ' << wish.kilobits << " Kbps"sv;
        result_t result;
        try {
          result = build(wish, before);
        } catch (const std::exception &e) {
          result.refused = "The clip couldn't be made.";
          BOOST_LOG(warning) << "DuoShine: a test clip failed: "sv << e.what();
        }
        busy = false;
        job->set_value(std::move(result));
      }}.detach();

      if (made.wait_for(TIME_LIMIT + 1s) != std::future_status::ready) {
        BOOST_LOG(error) << "DuoShine: the encoder doesn't come back from a test clip"sv;
        answer("application/json", refusal("The clip took too long to make."));
      } else if (auto result = made.get(); result.refused.empty()) {
        BOOST_LOG(info) << "DuoShine: the test clip has "sv << result.clip.size() / 1024 << " KB"sv;
        answer("application/octet-stream", result.clip);
      } else {
        BOOST_LOG(info) << "DuoShine: no test clip: "sv << result.refused;
        answer("application/json", refusal(result.refused));
      }
      answer = nullptr;  // sends it
      std::lock_guard lock {mutex};
      --answering;
      finished.notify_all();
    }}.detach();
  }

  void make_way() {
    ++streams;
  }

  void end_all() {
    std::unique_lock lock {mutex};
    finished.wait_for(lock, 3s, []() {
      return !busy && !answering;
    });
  }
}  // namespace duoshine::clip
