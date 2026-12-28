/**
 * @file src/duoshine_trial.h
 * @brief DuoShine: what a paired device asks for to find out what its network carries, and what it can decode.
 *
 * `POST /duoshine/trial`, with JSON. A network test sends bursts of packets as a stream would, at the address that asked, and says
 * how many it sent: the device counts what arrives. Clips for a test of the decoder are in duoshine_clip.h.
 */
#pragma once

// standard includes
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

// lib includes
#include <boost/asio/ip/address.hpp>

namespace duoshine::trial {
  /// The largest bitrate a test sends at.
  constexpr int MOST_KILOBITS = 2'400'000;
  /// The longest step.
  constexpr int MOST_MILLISECONDS = 15'000;
  /// A packet of a test, header included: as large as a video packet of a stream.
  constexpr std::size_t PACKET_BYTES = 1408;
  /// Its header.
  constexpr std::size_t HEADER_BYTES = 32;
  /// What a client sends to say where the packets go, and gets back.
  constexpr std::size_t HELLO_BYTES = 48;
  /// A test ends without a hello for this long.
  constexpr std::chrono::seconds SILENCE {1};
  /// And at the latest after this.
  constexpr std::chrono::minutes LONGEST {3};

  /// One step of a test.
  struct step_t {
    std::uint32_t number;
    int kilobits;  ///< without protection
    int fps;  ///< bursts a second
    int milliseconds;
    bool wireless;
    int protection;  ///< percent of packets on top
  };

  /// Why a step can't be done as asked, or nothing.
  std::string wrong_with(const step_t &step);

  /// How many packets one burst of a step has.
  std::size_t packets_per_burst(const step_t &step);

  /// Whether these bytes are a hello of the test with this token.
  bool is_hello(std::string_view data, std::string_view token);

  /**
   * @brief How fast a network card is, in Mbps.
   * @param sys_class_net Where Linux describes the network interfaces.
   * @param interface The name of one. Only a card of its own counts: not a bond, a bridge or a VPN, which have no device.
   */
  std::optional<int> link_mbps(const std::filesystem::path &sys_class_net, std::string_view interface);

  /// Takes the answer to a request: its content type and what it says.
  using answer_t = std::function<void(const std::string &type, const std::string &body)>;

  /**
   * @brief Answers POST /duoshine/trial.
   * @param local The address of this PC that the request came to.
   * @param remote Where it came from.
   * @param body The request.
   * @param answer Called once: at once, or for a clip from another thread when it is made.
   */
  void request(const boost::asio::ip::address &local, const boost::asio::ip::address &remote, const std::string &body, answer_t answer);

  /// A stream starts, and it always wins: a test ends, with its port free on return, and a clip is dropped.
  void make_way();

  /// DuoShine stops.
  void end_all();
}  // namespace duoshine::trial
