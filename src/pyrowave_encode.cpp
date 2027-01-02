/**
 * @file src/pyrowave_encode.cpp
 * @brief DuoShine: definitions for encoding with PyroWave.
 */
// standard includes
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <format>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

// platform includes
#ifdef _WIN32
  #include <windows.h>
#else
  #include <dlfcn.h>
  #include <drm_fourcc.h>
  #include <unistd.h>
#endif

// lib includes
#include <vulkan/vulkan.h>
#include "third-party/pyrowave/pyrowave.h"

// local includes
#include "config.h"
#include "logging.h"
#include "pyrowave_encode.h"
#ifdef __linux__
  #include "platform/linux/graphics.h"
#endif

using namespace std::literals;

namespace pyrowave {
  std::size_t frame_limit(const video::config_t &config) {
    auto limit = std::max<std::size_t>(16384, (std::size_t) config.bitrate * 125 / std::max(config.framerate, 1));
    // At a high bitrate and few frames a second, the packets may hold less than this.
    return config.largestFrame > 0 ? std::min(limit, (std::size_t) config.largestFrame) : limit;
  }

  namespace {
    /// The functions used, found by name in the library.
    struct library_t {
#define DUOSHINE_PYROWAVE(x) \
  x(pyrowave_create_default_device) \
    x(pyrowave_device_set_queue_type) \
    x(pyrowave_device_report_performance_stats) \
    x(pyrowave_device_destroy) \
      x(pyrowave_encoder_create) \
        x(pyrowave_encoder_destroy) \
          x(pyrowave_encoder_encode_cpu) \
            x(pyrowave_encoder_set_ycbcr_scaling_factor) \
            x(pyrowave_encoder_encode_gpu_scaled) \
              x(pyrowave_encoder_get_mapped_raw_bitstream) \
                x(pyrowave_encoder_packetize) \
                  x(pyrowave_image_create) \
                    x(pyrowave_image_get_image_view) \
                      x(pyrowave_image_destroy)
#define DUOSHINE_DECLARE(name) decltype(&::name) name = nullptr;
      DUOSHINE_PYROWAVE(DUOSHINE_DECLARE)
#undef DUOSHINE_DECLARE

      bool loaded = false;

      library_t() {
#ifdef _WIN32
        auto handle = LoadLibraryW(L"pyrowave-shared-1.dll");
        auto find = [&](const char *name) {
          return reinterpret_cast<void *>(GetProcAddress(handle, name));
        };
#else
        auto handle = dlopen("libpyrowave-shared.so.1", RTLD_NOW | RTLD_LOCAL);
        auto find = [&](const char *name) {
          return dlsym(handle, name);
        };
#endif
        if (!handle) {
          BOOST_LOG(info) << "PyroWave: the library isn't here, so it won't be offered"sv;
          return;
        }
        loaded = true;
#define DUOSHINE_LOAD(name) \
  name = reinterpret_cast<decltype(name)>(find(#name)); \
  loaded = loaded && name;
        DUOSHINE_PYROWAVE(DUOSHINE_LOAD)
#undef DUOSHINE_LOAD
        if (!loaded) {
          BOOST_LOG(warning) << "PyroWave: the library is of another version"sv;
        }
      }
    };

    library_t &library() {
      static library_t instance;
      return instance;
    }

    struct gpu_t {
      pyrowave_device device = nullptr;

      gpu_t() {
        if (!library().loaded) {
          return;
        }
        if (auto result = library().pyrowave_create_default_device(&device); result != PYROWAVE_SUCCESS) {
          BOOST_LOG(warning) << "PyroWave: no usable graphics card ("sv << result << ')';
          device = nullptr;
        } else {
          // Beside the game instead of behind it: a demanding one keeps the graphics queue busy.
          library().pyrowave_device_set_queue_type(device, VK_QUEUE_COMPUTE_BIT);
        }
      }

      ~gpu_t() {
        if (device) {
          library().pyrowave_device_destroy(device);
        }
      }

      gpu_t(const gpu_t &) = delete;
    };

    /// One device for all streams. Kept until the end, as making it compiles every shader.
    std::shared_ptr<gpu_t> gpu() {
      static auto instance = std::make_shared<gpu_t>();
      return instance;
    }

    class encoder_t: public session_t {
    public:
      encoder_t(std::shared_ptr<gpu_t> gpu, const video::sunshine_colorspace_t &colorspace):
          gpu {std::move(gpu)},
          deep {colorspace.bit_depth > 8},
          hdr {video::colorspace_is_hdr(colorspace)} {}

      ~encoder_t() override {
        forget_image();
        if (encoder) {
          library().pyrowave_encoder_destroy(encoder);
        }
      }

      bool start(platf::display_t &display, const video::config_t &config) {
        source = {display.picture_x, display.picture_y, display.width, display.height};
        // The client fits what it gets into its screen, so bars around the picture are never sent.
        auto fit = std::min({(double) config.width / source.width, (double) config.height / source.height, 1.0});
        full_colour = config.chromaSamplingType == 1;
        width = std::max(2, (int) std::lround(source.width * fit) & ~1);
        height = std::max(2, (int) std::lround(source.height * fit) & ~1);
        set_bitrate(config);

        pyrowave_encoder_create_info request {};
        request.device = gpu->device;
        request.width = width;
        request.height = height;
        request.chroma = full_colour ? PYROWAVE_CHROMA_SUBSAMPLING_444 : PYROWAVE_CHROMA_SUBSAMPLING_420;
        if (auto result = library().pyrowave_encoder_create(&request, &encoder); result != PYROWAVE_SUCCESS) {
          BOOST_LOG(error) << "PyroWave: no encoder for "sv << width << 'x' << height << " ("sv << result << ')';
          encoder = nullptr;
          return false;
        }
        planes.resize((size_t) width * height * 3);
        BOOST_LOG(info) << "PyroWave: "sv << width << 'x' << height << (full_colour ? " 4:4:4 "sv : " 4:2:0 "sv) << (deep ? "10-bit"sv : "8-bit"sv) << (hdr ? " HDR"sv : " SDR"sv) << ", at most "sv << limit / 1024 << " KB a frame"sv;
        return true;
      }

      int convert(platf::img_t &img) override {
        forget_image();
#ifdef __linux__
        if (auto shared = dynamic_cast<egl::img_descriptor_t *>(&img); shared && shared->sd.fds[0] >= 0) {
          return import(shared->sd) ? 0 : -1;
        }
#endif
        if (!img.data) {
          std::fill(planes.begin(), planes.begin() + (size_t) width * height, black());
          std::fill(planes.begin() + (size_t) width * height, planes.end(), middle());
          return 0;
        }
        convert_in_memory(img);
        return 0;
      }

      // Every frame stands alone, so there is nothing to ask for or to repair.
      void request_idr_frame() override {}

      void request_normal_frame() override {}

      void invalidate_ref_frames(int64_t, int64_t) override {}

      void set_bitrate(const video::config_t &config) override {
        limit = frame_limit(config);
      }

      bool encode(std::vector<uint8_t> &frame) override {
        const auto began = std::chrono::steady_clock::now();
        pyrowave_rate_control rate {limit};
        auto result = image ? encode_shared(rate) : encode_planes(rate);
        if (result != PYROWAVE_SUCCESS) {
          BOOST_LOG(error) << "PyroWave: a frame failed ("sv << result << ')';
          return false;
        }
        // The library packs without looking how much room it has, so the size has to be known before.
        ++frames;
        auto size = finished_size();
        add_time(began);
        if (!size) {
          frame.clear();
          // The first ones, and then now and then, so that the log says how often it happens.
          if (++left_out <= 5 || left_out % 100 == 0) {
            BOOST_LOG(warning) << "PyroWave: the graphics card handed over something that isn't a frame. It's left out, as "sv << left_out << " of this stream, frame "sv << frames << ": "sv << what_is_wrong;
          }
          ++unusable;
          return unusable < 30;
        }
        unusable = 0;
        if (*size > limit + 4096 && !std::exchange(told_large, true)) {
          BOOST_LOG(warning) << "PyroWave: a frame came out at "sv << *size / 1024 << " KB. It is whole, and is sent."sv;
        }
        // One packet that holds it all: the network layer splits it and repairs small losses.
        pyrowave_packet packet {};
        size_t count = 0;
        frame.resize(8 + *size);
        result = library().pyrowave_encoder_packetize(encoder, &packet, SIZE_MAX / 2, &count, frame.data() + 8, *size);
        if (result != PYROWAVE_SUCCESS || count != 1 || packet.offset != 0 || packet.size > *size) {
          BOOST_LOG(error) << "PyroWave: a frame couldn't be packed ("sv << result << ')';
          return false;
        }
        frame.resize(8 + packet.size);
        std::array<uint16_t, 4> head {(uint16_t) width, (uint16_t) height, (uint16_t) (hdr ? 1 : 0), 0};
        std::memcpy(frame.data(), head.data(), 8);
        return true;
      }

    private:
      /// Adds up how long a frame takes, and writes it to the log now and then, with the graphics card's own time for each step.
      void add_time(std::chrono::steady_clock::time_point began) {
        using milliseconds = std::chrono::duration<double, std::milli>;
        const auto now = std::chrono::steady_clock::now();
        if (now - timed_last > 2s) {
          // The first one, or the first after a pause. What was measured before doesn't belong to these.
          timed_since = now;
          timed = 0;
          time_taken = {};
          library().pyrowave_device_report_performance_stats(gpu->device, [](void *, const char *) {}, nullptr, true);
        }
        timed_last = now;
        time_taken += now - began;
        ++timed;
        if (now - timed_since < 20s) {
          return;
        }
        std::string steps;
        library().pyrowave_device_report_performance_stats(gpu->device, [](void *to, const char *line) {
          // It also tells about the memory.
          if (std::string_view {line}.ends_with("ms per frame")) {
            auto &all = *static_cast<std::string *>(to);
            all += (all.empty() ? "" : ", ") + std::string {line, std::strlen(line) - " per frame"sv.size()};
          }
        }, &steps, true);
        BOOST_LOG(info) << "PyroWave: "sv << std::format("{}x{}, {:.1f} frames a second, {:.2f} ms each until done. On the graphics card: {}", width, height, timed / std::chrono::duration<double>(now - timed_since).count(), milliseconds(time_taken).count() / timed, steps.empty() ? "unknown" : steps);
        timed_since = now;
        timed = 0;
        time_taken = {};
      }

      /// Whether a block says of itself what the list says of it, and is as long as what it holds. A client that reads on from a wrong
      /// length finds nonsense, and one that trusts it reads past the end.
      static bool is_whole(const uint32_t *block, uint32_t words, uint32_t index) {
        // The parts of 8x8 in it, its length, three bits that count the frames, and one that only a frame's own header has.
        if (words < 2 || (block[0] >> 16 & 0xfff) != words || block[0] >> 31 || block[1] >> 8 != index) {
          return false;
        }
        // The planes of every part follow from its two code words, as in PyroWave's wavelet_dequant.comp.
        const auto parts = (uint32_t) std::popcount(block[0] & 0xffff);
        size_t needed = 8 + 3 * parts;
        if (needed > words * 4) {
          return false;
        }
        const auto codes = reinterpret_cast<const uint8_t *>(block + 2);
        for (uint32_t i = 0; i < parts; i++) {
          const uint32_t code = codes[2 * i] | codes[2 * i + 1] << 8;
          needed += std::popcount(code & 0x5555) + 2 * std::popcount(code & 0xaaaa) + 8 * (codes[2 * parts + i] & 0xf);
        }
        return needed <= words * 4;
      }

      /// Waits for the frame and adds up its blocks. Nothing when they can't be right, as when the card was reset under it.
      std::optional<size_t> finished_size() {
        struct block_t {
          uint32_t offset;
          uint32_t words;
        };

        const void *words = nullptr;
        const void *blocks = nullptr;
        size_t words_size = 0;
        size_t blocks_size = 0;
        if (library().pyrowave_encoder_get_mapped_raw_bitstream(encoder, &words, &words_size, &blocks, &blocks_size) != PYROWAVE_SUCCESS || !words || !blocks) {
          what_is_wrong = "nothing to read";
          return std::nullopt;
        }
        size_t total = 0;
        what_is_wrong.clear();
        uint32_t coded = 0;
        uint32_t wrong = 0;
        const std::span list {static_cast<const block_t *>(blocks), blocks_size / sizeof(block_t)};
        for (uint32_t i = 0; i < list.size(); i++) {
          if (!list[i].words) {
            continue;
          }
          ++coded;
          total += (size_t) list[i].words * 4;
          const bool outside = ((uint64_t) list[i].offset + list[i].words) * 4 > words_size;
          const auto block = static_cast<const uint32_t *>(words) + list[i].offset;
          if ((outside || !is_whole(block, list[i].words, i)) && ++wrong == 1) {
            what_is_wrong = std::format("block {} at {} with {} words ", i, list[i].offset, list[i].words) + (outside ? "is outside" : std::format("begins with {:08x} {:08x}", block[0], block[1]));
          }
        }
        if (wrong || total > words_size) {
          what_is_wrong += std::format("{}{} of {} blocks are wrong, {} KB, {} allowed, room for {}", wrong ? ", " : "", wrong, coded, total / 1024, limit / 1024, words_size / 1024);
          return std::nullopt;
        }
        return 8 + total;  // with PyroWave's own header
      }

      uint16_t black() const {
        return deep ? 64 : 16;
      }

      uint16_t middle() const {
        return deep ? 512 : 128;
      }

      void forget_image() {
        if (image) {
          library().pyrowave_image_destroy(image);
          image = nullptr;
        }
      }

      pyrowave_result encode_shared(const pyrowave_rate_control &rate) {
        pyrowave_scaled_encode_info request {};
        if (auto result = library().pyrowave_image_get_image_view(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_USAGE_SAMPLED_BIT, &request.view); result != PYROWAVE_SUCCESS) {
          return result;
        }
        request.input_color_space = request.output_color_space = hdr ? VK_COLOR_SPACE_HDR10_ST2084_EXT : VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        request.intermediate_plane_format = deep ? VK_FORMAT_R16_UNORM : VK_FORMAT_R8_UNORM;
        request.ycbcr_chroma_midpoint = deep ? 512.f / 1023.f : 128.f / 255.f;
        request.ycbcr_range = VK_SAMPLER_YCBCR_RANGE_ITU_NARROW;
        request.ycbcr_range_bit_depth = deep ? 10 : 8;
        VkRect2D crop {{source.x, source.y}, {(uint32_t) source.width, (uint32_t) source.height}};
        request.crop_rect = &crop;

        // The picture belongs to another program. It is borrowed for the time of the encoding.
        pyrowave_gpu_external_reference reference {image, VK_QUEUE_FAMILY_FOREIGN_EXT};
        pyrowave_gpu_sync_operation borrow {&reference, 1, {}};
        // A 10-bit picture from memory, as the blank one at the start, leaves the encoder scaling up what a shared one doesn't need.
        library().pyrowave_encoder_set_ycbcr_scaling_factor(encoder, 1.0f);
        return library().pyrowave_encoder_encode_gpu_scaled(encoder, &borrow, &borrow, &request, &rate);
      }

      pyrowave_result encode_planes(const pyrowave_rate_control &rate) {
        auto chroma_width = full_colour ? width : width / 2;
        auto chroma_height = full_colour ? height : height / 2;
        auto luma_size = (size_t) width * height;
        auto chroma_size = (size_t) chroma_width * chroma_height;
        pyrowave_cpu_buffer buffer {};
        buffer.width = width;
        buffer.height = height;
        std::array<uint16_t *, 3> from {planes.data(), planes.data() + luma_size, planes.data() + luma_size * 2};
        for (int i = 0; i < 3; i++) {
          auto size = i == 0 ? luma_size : chroma_size;
          auto row = (size_t) (i == 0 ? width : chroma_width);
          if (deep) {
            buffer.data[i] = from[i];
            buffer.row_stride_in_bytes[i] = row * 2;
            buffer.plane_size_in_bytes[i] = size * 2;
          } else {
            narrow[i].resize(size);
            std::transform(from[i], from[i] + size, narrow[i].begin(), [](uint16_t v) {
              return (uint8_t) v;
            });
            buffer.data[i] = narrow[i].data();
            buffer.row_stride_in_bytes[i] = row;
            buffer.plane_size_in_bytes[i] = size;
          }
        }
        buffer.format = full_colour ? (deep ? PYROWAVE_CPU_BUFFER_FORMAT_YUV444P10 : PYROWAVE_CPU_BUFFER_FORMAT_YUV444P) : (deep ? PYROWAVE_CPU_BUFFER_FORMAT_YUV420P10 : PYROWAVE_CPU_BUFFER_FORMAT_YUV420P);
        return library().pyrowave_encoder_encode_cpu(encoder, &buffer, &rate);
      }

      /// For pictures that arrive in ordinary memory. Slow, and only used where nothing better is offered.
      void convert_in_memory(const platf::img_t &img) {
        // BT.709 or, for HDR, BT.2020, in the narrow range everything else uses too.
        const float kr = hdr ? 0.2627f : 0.2126f;
        const float kb = hdr ? 0.0593f : 0.0722f;
        const float kg = 1 - kr - kb;
        const float step = deep ? 4 : 1;
#ifdef __linux__
        const auto described = dynamic_cast<const egl::img_descriptor_t *>(&img);
        const bool ten_bits = described && described->sd.fourcc == DRM_FORMAT_XBGR2101010;
#else
        const bool ten_bits = false;
#endif
        auto luma = planes.data();
        auto cb = luma + (size_t) width * height;
        auto cr = cb + (size_t) width * height;
        auto pixel = [&](int x, int y) {
          auto sx = std::min((int) (((int64_t) x * 2 + 1) * source.width / (width * 2)), img.width - 1);
          auto sy = std::min((int) (((int64_t) y * 2 + 1) * source.height / (height * 2)), img.height - 1);
          auto p = img.data + (size_t) sy * img.row_pitch + (size_t) sx * img.pixel_pitch;
          if (ten_bits) {
            uint32_t v;
            std::memcpy(&v, p, 4);
            return std::array<float, 3> {(v & 1023) / 1023.f, (v >> 10 & 1023) / 1023.f, (v >> 20 & 1023) / 1023.f};
          }
          return std::array<float, 3> {p[2] / 255.f, p[1] / 255.f, p[0] / 255.f};
        };
        for (int y = 0; y < height; y++) {
          for (int x = 0; x < width; x++) {
            auto [r, g, b] = pixel(x, y);
            auto light = kr * r + kg * g + kb * b;
            luma[(size_t) y * width + x] = (uint16_t) std::lround((16 + 219 * light) * step);
            if (full_colour) {
              cb[(size_t) y * width + x] = (uint16_t) std::lround((128 + 224 * (b - light) / (2 * (1 - kb))) * step);
              cr[(size_t) y * width + x] = (uint16_t) std::lround((128 + 224 * (r - light) / (2 * (1 - kr))) * step);
            }
          }
        }
        if (!full_colour) {
          for (int y = 0; y < height / 2; y++) {
            for (int x = 0; x < width / 2; x++) {
              float r = 0;
              float g = 0;
              float b = 0;
              for (int i = 0; i < 4; i++) {
                auto p = pixel(x * 2 + (i & 1), y * 2 + (i >> 1));
                r += p[0] / 4;
                g += p[1] / 4;
                b += p[2] / 4;
              }
              auto light = kr * r + kg * g + kb * b;
              cb[(size_t) y * (width / 2) + x] = (uint16_t) std::lround((128 + 224 * (b - light) / (2 * (1 - kb))) * step);
              cr[(size_t) y * (width / 2) + x] = (uint16_t) std::lround((128 + 224 * (r - light) / (2 * (1 - kr))) * step);
            }
          }
        }
      }

#ifdef __linux__
      static VkFormat format_of(uint32_t fourcc) {
        switch (fourcc) {
          case DRM_FORMAT_XRGB8888:
          case DRM_FORMAT_ARGB8888:
            return VK_FORMAT_B8G8R8A8_UNORM;
          case DRM_FORMAT_XBGR8888:
          case DRM_FORMAT_ABGR8888:
            return VK_FORMAT_R8G8B8A8_UNORM;
          case DRM_FORMAT_XRGB2101010:
          case DRM_FORMAT_ARGB2101010:
            return VK_FORMAT_A2R10G10B10_UNORM_PACK32;
          case DRM_FORMAT_XBGR2101010:
          case DRM_FORMAT_ABGR2101010:
            return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
          case DRM_FORMAT_XBGR16161616F:
          case DRM_FORMAT_ABGR16161616F:
            return VK_FORMAT_R16G16B16A16_SFLOAT;
          default:
            return VK_FORMAT_UNDEFINED;
        }
      }

      /// Uses the captured picture where it is, without a copy.
      bool import(const egl::surface_descriptor_t &surface) {
        std::array<VkSubresourceLayout, 4> layouts {};
        uint32_t planes_used = 0;
        for (; planes_used < 4 && (planes_used == 0 || surface.pitches[planes_used]); planes_used++) {
          layouts[planes_used].offset = surface.offsets[planes_used];
          layouts[planes_used].rowPitch = surface.pitches[planes_used];
        }
        VkImageDrmFormatModifierExplicitCreateInfoEXT modifier {VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_EXPLICIT_CREATE_INFO_EXT};
        modifier.drmFormatModifier = surface.modifier == DRM_FORMAT_MOD_INVALID ? DRM_FORMAT_MOD_LINEAR : surface.modifier;
        modifier.drmFormatModifierPlaneCount = planes_used;
        modifier.pPlaneLayouts = layouts.data();

        VkImageCreateInfo create {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &modifier};
        create.imageType = VK_IMAGE_TYPE_2D;
        create.format = format_of(surface.fourcc);
        create.extent = {(uint32_t) surface.width, (uint32_t) surface.height, 1};
        create.mipLevels = 1;
        create.arrayLayers = 1;
        create.samples = VK_SAMPLE_COUNT_1_BIT;
        create.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
        create.usage = VK_IMAGE_USAGE_SAMPLED_BIT;
        if (create.format == VK_FORMAT_UNDEFINED) {
          BOOST_LOG(error) << "PyroWave: an unknown picture format ("sv << surface.fourcc << ')';
          return false;
        }

        // The library takes the handle over when it succeeds.
        auto handle = dup(surface.fds[0]);
        pyrowave_image_create_info request {gpu->device, (pyrowave_os_handle) handle, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, &create};
        if (auto result = library().pyrowave_image_create(&request, &image); result != PYROWAVE_SUCCESS) {
          BOOST_LOG(error) << "PyroWave: the captured picture can't be shared ("sv << result << ')';
          close(handle);
          image = nullptr;
          return false;
        }
        return true;
      }
#endif

      struct rect_t {
        int x, y, width, height;
      };

      std::shared_ptr<gpu_t> gpu;
      pyrowave_encoder encoder = nullptr;
      pyrowave_image image = nullptr;
      rect_t source {};
      int width = 0;
      int height = 0;
      size_t limit = 0;
      int unusable = 0;  ///< frames in a row that couldn't be used
      int left_out = 0;  ///< and all of them
      uint64_t frames = 0;
      std::chrono::steady_clock::time_point timed_since {};
      std::chrono::steady_clock::time_point timed_last {};
      std::chrono::steady_clock::duration time_taken {};
      int timed = 0;
      std::string what_is_wrong;  ///< with the last one that was left out
      bool told_large = false;
      bool deep;
      bool hdr;
      bool full_colour = false;
      std::vector<uint16_t> planes;
      std::array<std::vector<uint8_t>, 3> narrow;
    };
  }  // namespace

  std::unique_ptr<session_t> make_session(platf::display_t &display, const video::config_t &config, const video::sunshine_colorspace_t &colorspace) {
    if (!gpu()->device) {
      return nullptr;
    }
    auto session = std::make_unique<encoder_t>(gpu(), colorspace);
    return session->start(display, config) ? std::move(session) : nullptr;
  }

  bool available() {
    static bool works = [] {
      if (!gpu()->device) {
        return false;
      }
      pyrowave_encoder encoder = nullptr;
      pyrowave_encoder_create_info request {gpu()->device, 256, 256, PYROWAVE_CHROMA_SUBSAMPLING_444};
      auto result = library().pyrowave_encoder_create(&request, &encoder);
      if (result == PYROWAVE_SUCCESS) {
        library().pyrowave_encoder_destroy(encoder);
      }
      BOOST_LOG(info) << (result == PYROWAVE_SUCCESS ? "PyroWave: ready"sv : "PyroWave: this graphics card can't encode it"sv);
      return result == PYROWAVE_SUCCESS;
    }();
    return works;
  }
}  // namespace pyrowave
