/**
 * @file src/pyrowave_encode.h
 * @brief DuoShine: encoding with PyroWave, on any graphics card with Vulkan.
 *
 * The library is loaded when it is there. Without it, or on a card it can't use, PyroWave is simply not offered.
 */
#pragma once

// standard includes
#include <cstddef>
#include <memory>
#include <vector>

// local includes
#include "platform/common.h"
#include "video.h"

namespace pyrowave {
  /// PyroWave's number in the protocol, reserved by moonlight-common-c.
  constexpr auto VIDEO_FORMAT = 100;

  /// Whether this PC can encode PyroWave. Finds out once, by encoding something.
  bool available();

  /// Target bytes per frame, after allowing for the client's packet size.
  std::size_t frame_limit(const video::config_t &config);

  /// Only carries the colours; the session does the work.
  struct device_t: platf::encode_device_t {
    int convert(platf::img_t &) override {
      return -1;
    }
  };

  class session_t: public video::encode_session_t {
  public:
    /// Called only by the encoding thread, between frames.
    virtual void set_bitrate(const video::config_t &config) = 0;

    /// The finished frame: eight bytes of width, height, whether it is HDR and a zero, then PyroWave's own data.
    /// Empty when this one has to be left out, which harms nothing, as every frame stands alone.
    virtual bool encode(std::vector<uint8_t> &frame) = 0;
  };

  /// Returns nullptr when it can't be done, with the reason in the log.
  std::unique_ptr<session_t> make_session(platf::display_t &display, const video::config_t &config, const video::sunshine_colorspace_t &colorspace);
}  // namespace pyrowave
