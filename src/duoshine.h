/**
 * @file src/duoshine.h
 * @brief What DuoShine adds to Sunshine: changing a running stream, and telling the truth about it.
 *
 * Kept apart from Sunshine's own files as far as possible so that its updates merge easily. The hooks in them
 * are small and carry the word "duoshine".
 */
#pragma once

// standard includes
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

// lib includes
#include <boost/asio/ip/address.hpp>

// local includes
#include "video.h"

namespace stream {
  struct session_t;
}

namespace duoshine {
  /// Goes up when the messages below change.
  constexpr auto PROTOCOL = 1;

  /// What the encoder is really doing, as told by the thread that runs it.
  struct encoding_t {
    video::config_t config;
    std::string encoder;
    int source_width;
    int source_height;
    int bits;
    bool hdr;
  };

  /// Called by the encoding thread each time an encoder has been made for `channel`.
  void encoding_started(const void *channel, encoding_t encoding);

  /// Called when a session is over.
  void encoding_ended(const void *channel);

  /// Called when what a client asked for while playing can't be done, and the stream goes on with `now` instead.
  void change_failed(void *channel, const video::config_t &now);

  /**
   * @brief Which codec a frame is in, in the byte that goes along with each frame once a client has changed it while playing.
   * Bits 0 to 2: H.264, HEVC, AV1, PyroWave. Bit 3: 4:4:4. Bit 4: 10 bits. Bit 5: HDR. Bit 7 is always set.
   */
  std::uint8_t mark(const video::config_t &config);

  /**
   * @brief The share of a client's bitrate left for the picture, after error correction, sound and overhead.
   * The same sum Sunshine does when a stream starts.
   */
  int picture_kilobits(int configured, int protection, int audio_channels, bool high_quality_audio);

  /// Whether a running encoder can stay when a client wishes for other settings.
  enum class renewal_e {
    keep,  ///< it stays: what it makes is near enough
    when_quiet,  ///< a new one, once no other wish has come for QUIET: a bitrate is often set in many small steps
    now,  ///< a new one at once
  };

  /// How long a wish for a bitrate alone has to stand before an encoder is made for it.
  constexpr std::chrono::milliseconds QUIET {400};

  /**
   * @brief Decides it. Making an encoder during a stream isn't free of risk with every graphics driver, so one stays while it
   * makes no more than the bitrate now allowed, and at least 80% of it. PyroWave's are cheap to make.
   * @param running What the running encoder was made with.
   * @param wanted What is wished for now.
   */
  renewal_e renewal(const video::config_t &running, const video::config_t &wanted);

  /**
   * @brief How fast the packets of a frame are sent, in bits per second.
   * @param kilobits The stream's bitrate, everything included.
   * @param wireless The client is connected by radio. A long burst then fills a queue on the way, and the end of a frame is lost.
   */
  std::int64_t pace(int kilobits, bool wireless);

  /**
   * @brief Answers GET and POST /duoshine/stream.
   * @param address Where the request came from. Only the stream going there is looked at or changed.
   * @param body JSON with what to change, or empty to only ask.
   * @return JSON: what is true now, and what was refused with the reason.
   */
  std::string stream_request(const boost::asio::ip::address &address, const std::string &body);

  /// The same for everything that is streaming now, for the PC's own panel.
  std::string status();
}  // namespace duoshine
