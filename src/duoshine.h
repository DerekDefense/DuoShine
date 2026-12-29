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
#include <cstddef>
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

  /// Called by the encoding thread after its first keyframe or a bitrate change in place.
  void encoding_started(const void *channel, encoding_t encoding);

  /// Called when a session is over.
  void encoding_ended(const void *channel);

  /// Ask a new encoder for a keyframe even if the previous one consumed the client's request.
  /// Give slow encoders time to produce it before trying again.
  struct first_picture_t {
    using clock = std::chrono::steady_clock;
    clock::time_point began;
    clock::time_point next = began;

    bool ask(clock::time_point now) {
      if (now < next) {
        return false;
      }
      next = now + std::chrono::milliseconds(250);
      return true;
    }

    bool expired(clock::time_point now) const {
      return now - began >= std::chrono::seconds(1);
    }
  };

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
    retune,  ///< change the running PyroWave encoder's frame budget before the next picture
    when_quiet,  ///< a new one, once no other wish has come for QUIET: a bitrate is often set in many small steps
    now,  ///< a new one at once
  };

  /// How long a wish for a bitrate alone has to stand before an encoder is made for it.
  constexpr std::chrono::milliseconds QUIET {400};

  /**
   * @brief Decides it. Making an encoder during a stream isn't free of risk with every graphics driver, so one stays while it
   * makes no more than the bitrate now allowed, and at least 80% of it. PyroWave can take a new limit for every frame.
   * @param running What the running encoder is using.
   * @param wanted What is wished for now.
   */
  renewal_e renewal(const video::config_t &running, const video::config_t &wanted);

  /**
   * @brief How fast the packets of a frame are sent, in bits per second.
   * @param kilobits The stream's bitrate, everything included.
   * @param wireless The client is connected by radio. A long burst then fills a queue on the way, and the end of a frame is lost.
   */
  std::int64_t pace(int kilobits, bool wireless);

  /// The three video frames at first, first + 3 and first + 6 will use a shorter interval
  /// between packet batches. Both rates are upper bounds in whole Mbps.
  struct probe_t {
    std::uint32_t first;
    int normal_mbps;
    int faster_mbps;
    int kilobits;
  };

  /// One stream, under its live settings lock. Only the paired client can ask for a sample.
  class dispersion_t {
  public:
    using clock = std::chrono::steady_clock;

    std::optional<probe_t> schedule(int requested, int kilobits, bool wireless, int fps, clock::time_point now);
    /// Called once before sending each frame. True only on the three selected frames.
    bool frame(std::uint32_t number, clock::time_point now);
    /// Forget a sample when changing settings or routes, without lifting the rate limit.
    void cancel();

  private:
    std::optional<std::uint32_t> last;
    clock::time_point seen {};
    clock::time_point next {};
    std::optional<std::uint32_t> first;
  };

  /// A sample can get at most one normal batch ahead, even for a large keyframe.
  std::chrono::nanoseconds batch_delay(std::size_t sent, std::size_t per_ms, std::size_t batch, bool tighter);

  /// A frame's packets come in at most this many blocks, each protected by itself.
  constexpr int MOST_BLOCKS = 4;

  /**
   * @brief The protection a frame gets: what is wanted, or as much of it as still fits.
   *
   * A block has at most 255 packets when it is protected, so a large frame leaves less room for protection.
   *
   * @param bytes The frame as it is cut into packets, headers included.
   * @param packet The size of one packet.
   * @param wanted Percent.
   * @param fewest The fewest packets of protection that the client asked for in a block.
   * @return Percent, at most `wanted`, and 0 when the frame only fits without.
   */
  int protection_that_fits(std::size_t bytes, std::size_t packet, int wanted, int fewest);

  /**
   * @brief The most bytes an encoder that can be told may put into one frame, with packets of this size. A frame has at most
   * MOST_BLOCKS blocks of 1023 packets, and this stays some way below.
   * @param packet_size The client's `packetSize`.
   */
  std::size_t largest_frame(int packet_size);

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
