/**
 * @file src/rtsp.h
 * @brief Declarations for RTSP streaming.
 */
#pragma once

// standard includes
#include <atomic>

// local includes
#include "crypto.h"
#include "thread_safe.h"

namespace stream {
  struct session_t;  // duoshine
}

namespace rtsp_stream {
  constexpr auto RTSP_SETUP_PORT = 21;

  struct launch_session_t {
    uint32_t id;

    crypto::aes_t gcm_key;
    crypto::aes_t iv;

    std::string av_ping_payload;
    uint32_t control_connect_data;

    bool host_audio;
    std::string unique_id;
    std::string address;  // duoshine: where the request came from
    bool own_screen = false;  // duoshine: the client wants a screen made for it
    int peak = 0;  // duoshine: how bright the client's screen gets, in nits
    bool wireless = false;  // duoshine: the client is connected by radio
    bool says_leaving = false;  // duoshine: the client says when it leaves for good
    int width;
    int height;
    int fps;
    int gcmap;
    int appid;
    int surround_info;
    std::string surround_params;
    bool continuous_audio;
    bool enable_hdr;
    bool enable_sops;

    std::optional<crypto::cipher::gcm_t> rtsp_cipher;
    std::string rtsp_url_scheme;
    uint32_t rtsp_iv_counter;
  };

  void launch_session_raise(std::shared_ptr<launch_session_t> launch_session);

  /**
   * @brief Clear state for the specified launch session.
   * @param launch_session_id The ID of the session to clear.
   */
  void launch_session_clear(uint32_t launch_session_id);

  /**
   * @brief Get the number of active sessions.
   * @return Count of active sessions.
   */
  int session_count();

  /// duoshine: whether a client has asked to start and its stream isn't through yet.
  bool launching();

  /**
   * @brief Terminates all running streaming sessions.
   */
  void terminate_sessions();

  /**
   * @brief duoshine: the running stream that goes to an address, if there is one.
   */
  std::shared_ptr<stream::session_t> find_session(const boost::asio::ip::address &address);

  /**
   * @brief duoshine: the running stream with this ping payload, wherever it goes.
   */
  std::shared_ptr<stream::session_t> find_session(const std::string &ping_payload);

  /**
   * @brief Runs the RTSP server loop.
   */
  void start();
}  // namespace rtsp_stream
