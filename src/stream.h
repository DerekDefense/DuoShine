/**
 * @file src/stream.h
 * @brief Declarations for the streaming protocols.
 */
#pragma once

// standard includes
#include <utility>

// lib includes
#include <boost/asio.hpp>

// local includes
#include "audio.h"
#include "crypto.h"
#include "video.h"

namespace stream {
  constexpr auto VIDEO_STREAM_PORT = 9;
  constexpr auto CONTROL_PORT = 10;
  constexpr auto AUDIO_STREAM_PORT = 11;

  struct session_t;

  struct config_t {
    audio::config_t audio;
    video::config_t monitor;

    int configuredKilobits;  // duoshine: the client's own number, before anything is taken off
    int packetsize;
    int minRequiredFecPackets;
    int mlFeatureFlags;
    int controlProtocolType;
    int audioQosType;
    int videoQosType;

    uint32_t encryptionFlagsEnabled;

    std::optional<int> gcmap;
  };

  namespace session {
    enum class state_e : int {
      STOPPED,  ///< The session is stopped
      STOPPING,  ///< The session is stopping
      STARTING,  ///< The session is starting
      RUNNING,  ///< The session is running
    };

    std::shared_ptr<session_t> alloc(config_t &config, rtsp_stream::launch_session_t &launch_session);
    int start(session_t &session, const std::string &addr_string);
    void stop(session_t &session);
    void join(session_t &session);
    state_e state(session_t &session);

    // duoshine: the parts of a running stream that can change
    struct live_t {
      int width;
      int height;
      int fps;
      int kilobits;  // everything sent, error correction and sound included
      int protection;  // percent
      int format;  // as in video::config_t
      bool deep;  // 10 bits
      bool full_colour;  // 4:4:4
      bool hdr;
      bool wireless = false;  // the client is connected by radio: see duoshine::pace()
    };

    live_t live(session_t &session);
    void change(session_t &session, const live_t &wanted);
    /// What the encoder would be asked for.
    video::config_t wanted_config(session_t &session, const live_t &wanted);
    /// The codec that was asked for didn't work out, and this is what is sent instead.
    void went_back(session_t &session, const video::config_t &now);
    /// When it began, as a number that goes up.
    std::uint32_t number(session_t &session);
    bool goes_to(session_t &session, const boost::asio::ip::address &address);
    /// Whether this is the stream with that ping payload, which only its device knows.
    bool is(session_t &session, const std::string &ping_payload);
    /// The device goes on from another address, as after it was plugged into a cable. For a few seconds its pings may come from there,
    /// and picture and sound follow them. The control stream finds its way by itself, as ENet follows what it can decrypt.
    void move(session_t &session, const boost::asio::ip::address &address);
  }  // namespace session
}  // namespace stream
