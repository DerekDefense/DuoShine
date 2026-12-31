/**
 * @file scripts/duoshine/try_converter.cpp
 * @brief Tries the converter that prepares pictures for VA-API beside the game: pictures of known colours go in as DMA-BUFs, as from
 *        Gamescope, and what arrives in the encoder's picture is compared with the sums done here.
 *        Needs /dev/udmabuf and a Vulkan driver, llvmpipe is enough. try_converter.sh compiles it.
 */
#include "src/logging.h"

#include <iostream>
// Boost's logging isn't needed here, only what is said.
#undef BOOST_LOG
#define BOOST_LOG(level) std::cerr << "\n    " #level ": "
#include "src/platform/linux/vulkan_encode.cpp"
#include "src/video_colorspace.cpp"

#include <fcntl.h>
#include <filesystem>
#include <linux/dma-buf.h>
#include <linux/udmabuf.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

// What the file above wants from the rest of DuoShine.
namespace config {
  video_t video {};
}

void free_frame(AVFrame *frame) {
  av_frame_free(&frame);
}

extern "C" const AVCodec *avcodec_find_encoder_by_name(const char *) {
  return nullptr;
}

extern "C" __attribute__((weak)) int vaMapBuffer2(void *, unsigned, void **, std::uint32_t) {
  return -1;  // missing in older versions of libva, and FFmpeg's library asks for it
}

namespace platf {
  std::string resolve_render_device() {
    return "0";  // the first one there is
  }
}  // namespace platf

namespace {
  struct buffer_t {
    int memory = -1;
    int fd = -1;
    std::size_t size;
    std::uint8_t *at = nullptr;

    explicit buffer_t(std::size_t bytes):
        size((bytes + 4095) & ~std::size_t {4095}) {
      memory = memfd_create("try", MFD_ALLOW_SEALING);
      if (memory < 0 || ftruncate(memory, size) || fcntl(memory, F_ADD_SEALS, F_SEAL_SHRINK) < 0) {
        std::exit((std::perror("memory"), 1));
      }
      auto device = open("/dev/udmabuf", O_RDWR);
      udmabuf_create how {(__u32) memory, UDMABUF_FLAGS_CLOEXEC, 0, size};
      fd = ioctl(device, UDMABUF_CREATE, &how);
      if (fd < 0) {
        std::exit((std::perror("/dev/udmabuf"), 1));
      }
      close(device);
      at = (std::uint8_t *) mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, memory, 0);
    }

    ~buffer_t() {
      munmap(at, size);
      close(fd);
      close(memory);
    }
  };

  struct picture_t: egl::img_descriptor_t {
    std::unique_ptr<buffer_t> buffer;
  };

  using colour_t = std::array<double, 3>;

  /// Smooth colours with a different picture for each number, so that an old one would be noticed.
  colour_t colour(int x, int y, int width, int height, int number) {
    return {(double) x / width, (double) y / height, std::fmod((x + y) / 400.0 + number * 0.17, 1.0) < 0.5 ? 0.25 : 0.75};
  }

  std::unique_ptr<picture_t> make_picture(int width, int height, int number) {
    auto picture = std::make_unique<picture_t>();
    auto pitch = (width * 4 + 255) & ~255;
    picture->buffer = std::make_unique<buffer_t>((std::size_t) pitch * height);
    for (int y = 0; y < height; ++y) {
      auto line = (std::uint32_t *) (picture->buffer->at + (std::size_t) pitch * y);
      for (int x = 0; x < width; ++x) {
        auto c = colour(x, y, width, height, number);
        auto ten = [](double v) {
          return (std::uint32_t) std::lround(v * 1023);
        };
        line[x] = 3u << 30 | ten(c[0]) << 20 | ten(c[1]) << 10 | ten(c[2]);  // XR30
      }
    }
    picture->sd = {width, height, {dup(picture->buffer->fd), -1, -1, -1}, DRM_FORMAT_XRGB2101010, DRM_FORMAT_MOD_LINEAR, {(std::uint32_t) pitch}, {}};
    picture->width = width;
    picture->height = height;
    picture->data = nullptr;
    picture->sequence = number;
    return picture;
  }

  int failed = 0;

  void check(bool good, const std::string &what) {
    std::cout << (good ? "  good: " : "  BAD:  ") << what << std::endl;
    failed += !good;
  }

  void run(const std::string &name, int width, int height, int off_x, int off_y, int out_width, int out_height, bool ten_bits, video::sunshine_colorspace_t colorspace, int frames) {
    std::cout << name << std::endl;
    auto bytes = ten_bits ? 2 : 1;
    auto surface_height = (out_height + 15) & ~15;  // an encoder's picture is a little larger
    auto surface_width = (out_width + 15) & ~15;
    auto pitch = (surface_width * bytes + 255) & ~255;
    auto uv_begins = (std::size_t) pitch * surface_height;
    buffer_t target {uv_begins + uv_begins / 2};
    std::memset(target.at, 0x5a, target.size);
    std::array<egl::surface_descriptor_t, 2> planes {{
      {surface_width, surface_height, {target.fd, -1, -1, -1}, (std::uint32_t) (ten_bits ? DRM_FORMAT_R16 : DRM_FORMAT_R8), DRM_FORMAT_MOD_LINEAR, {(std::uint32_t) pitch}, {}},
      {surface_width / 2, surface_height / 2, {target.fd, -1, -1, -1}, (std::uint32_t) (ten_bits ? DRM_FORMAT_GR1616 : DRM_FORMAT_GR88), DRM_FORMAT_MOD_LINEAR, {(std::uint32_t) pitch}, {(std::uint32_t) uv_begins}},
    }};
    auto began = std::chrono::steady_clock::now();
    auto converter = vk::make_converter(width, height, off_x, off_y, planes, out_width, out_height, ten_bits, colorspace);
    std::cout << "  made in " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count() << " ms" << std::endl;
    if (!converter) {
      return check(false, "there is a converter");
    }

    std::vector<std::unique_ptr<picture_t>> pictures;
    for (int i = 0; i < 3; ++i) {
      pictures.push_back(make_picture(width + 2 * off_x, height + 2 * off_y, i + 1));
    }
    auto vectors = video::color_vectors_from_colorspace(colorspace, true);
    auto fit = std::min((double) out_width / width, (double) out_height / height);
    int inner_width = std::min(out_width, ((int) std::lround(width * fit) + 1) & ~1);
    int inner_height = std::min(out_height, ((int) std::lround(height * fit) + 1) & ~1);
    int left = ((out_width - inner_width) / 2) & ~1;
    int top = ((out_height - inner_height) / 2) & ~1;
    double worst = 0;
    double worst_uv = 0;
    int far_off = 0;
    int checked = 0;
    for (int n = 0; n < frames; ++n) {
      auto &picture = *pictures[n % 3];
      picture.sequence = n + 1;
      auto started = std::chrono::steady_clock::now();
      if (converter->onto_target(picture) != vk::converter_t::result_e::done) {
        return check(false, "picture " + std::to_string(n + 1) + " is converted");
      }
      std::cout << (n ? ", " : "  converted in ") << std::lround(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count()) << " ms" << (n + 1 == frames ? "\n" : "");
      auto value = [&](std::size_t at) {
        return ten_bits ? *(std::uint16_t *) (target.at + at) / 65535.0 : target.at[at] / 255.0;
      };
      auto sum = [](const float *v, const colour_t &c) {
        return v[0] * c[0] + v[1] * c[1] + v[2] * c[2] + v[3];
      };
      for (int y = 0; y < out_height; y += 2) {
        for (int x = 0; x < out_width; x += 2) {
          auto inside = x >= left && y >= top && x < left + inner_width && y < top + inner_height;
          auto from = [&](double dx, double dy) {
            return colour(std::lround(off_x + (x - left + dx) * width / inner_width - 0.5), std::lround(off_y + (y - top + dy) * height / inner_height - 0.5), picture.width, picture.height, n % 3 + 1);
          };
          auto c = inside ? from(0.5, 0.5) : colour_t {};
          // Hard edges are for the eye, sums are compared where the four pixels are alike.
          if (inside && (from(-3, -3)[2] != from(4, 4)[2])) {
            continue;
          }
          auto four = inside ? from(1, 1) : colour_t {};
          auto off = std::abs(value((std::size_t) y * pitch + x * bytes) - (sum(vectors->color_vec_y, c) * vectors->range_y[0] + vectors->range_y[1]));
          auto uv = uv_begins + (std::size_t) (y / 2) * pitch + x * bytes;
          auto off_uv = std::max(std::abs(value(uv) - (sum(vectors->color_vec_u, four) * vectors->range_uv[0] + vectors->range_uv[1])), std::abs(value(uv + bytes) - (sum(vectors->color_vec_v, four) * vectors->range_uv[0] + vectors->range_uv[1])));
          worst = std::max(worst, off);
          worst_uv = std::max(worst_uv, off_uv);
          far_off += off > 3 / 255.0 || off_uv > 3 / 255.0;
          ++checked;
        }
      }
    }
    check(checked > out_width * out_height / 8 * frames && far_off == 0, std::to_string(frames) + " pictures, " + std::to_string(checked) + " places compared, brightness off by " + std::to_string(worst * 255) + " of 255 at most, colour by " + std::to_string(worst_uv * 255));
    bool untouched = out_height == surface_height || target.at[(std::size_t) pitch * (surface_height - 1)] == 0x5a;
    check(untouched, "nothing is written below the picture");
  }
}  // namespace

int main() {
  using enum video::colorspace_e;
  run("SDR, 8 bits", 640, 440, 0, 0, 640, 440, false, {rec709, false, 8}, 6);
  run("HDR, 10 bits", 640, 440, 0, 0, 640, 440, true, {bt2020, false, 10}, 6);
  run("The game out of a larger picture", 640, 440, 64, 20, 640, 440, true, {rec709, true, 10}, 3);
  run("16:9 onto a 3:2 screen, with bars", 640, 360, 0, 0, 604, 416, true, {bt2020, false, 10}, 3);
  // An encoder can be made many times in one stream.
  auto open_files = [] {
    return std::distance(std::filesystem::directory_iterator("/proc/self/fd"), {});
  };
  auto before = open_files();
  for (int i = 0; i < 3; ++i) {
    run("Again", 320, 200, 0, 0, 320, 208, true, {bt2020, false, 10}, 6);
  }
  check(open_files() == before, "no files stay open");
  std::cout << (failed ? "FAILED" : "All good") << std::endl;
  return failed != 0;
}
