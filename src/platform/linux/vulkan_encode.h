/**
 * @file src/platform/linux/vulkan_encode.h
 * @brief Declarations for FFmpeg Vulkan Video encoder.
 */
#pragma once

#include "src/platform/common.h"

#include <array>
#include <memory>

extern "C" struct AVBufferRef;

namespace egl {
  struct surface_descriptor_t;
}

namespace vk {

  /**
   * @brief Initialize Vulkan hardware device for FFmpeg encoding.
   * @param encode_device The encode device (vk_t).
   * @param hw_device_buf Output hardware device buffer.
   * @return 0 on success, negative on error.
   */
  int vulkan_init_avcodec_hardware_input_buffer(platf::avcodec_encode_device_t *encode_device, AVBufferRef **hw_device_buf);

  /**
   * @brief Create a Vulkan encode device for RAM capture.
   */
  std::unique_ptr<platf::avcodec_encode_device_t> make_avcodec_encode_device_ram(int width, int height);

  /**
   * @brief Create a Vulkan encode device for VRAM capture.
   */
  std::unique_ptr<platf::avcodec_encode_device_t> make_avcodec_encode_device_vram(int width, int height, int offset_x, int offset_y);

  /**
   * @brief Check if FFmpeg Vulkan Video encoding is available.
   */
  bool validate();

  /// duoshine: converts captured pictures into one that another encoder reads, on a queue of the graphics card beside the game's.
  class converter_t {
  public:
    enum class result_e {
      done,  ///< the picture is there, and the encoder may read it
      failed,  ///< not this way. Nothing is on its way any more
      stuck,  ///< the graphics card didn't finish
    };

    virtual ~converter_t() = default;
    virtual result_e onto_target(platf::img_t &img) = 0;
  };

  /**
   * @brief duoshine: makes one.
   * @param planes The brightness and the colours of the encoder's picture, each with one plane. Their files stay the caller's.
   * @return Nothing if Vulkan can't write to it here.
   */
  std::unique_ptr<converter_t> make_converter(int width, int height, int offset_x, int offset_y, const std::array<egl::surface_descriptor_t, 2> &planes, int out_width, int out_height, bool ten_bits, const video::sunshine_colorspace_t &colorspace);

}  // namespace vk
