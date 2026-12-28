/**
 * @file src/duoshine_trial.cpp
 * @brief DuoShine: definitions for the network test, and the requests for it and for clips.
 */
// standard includes
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <random>
#include <thread>
#include <vector>

// platform includes
#ifdef __linux__
  #include <ifaddrs.h>
#endif

// lib includes
#include <boost/asio.hpp>
#include <boost/endian/arithmetic.hpp>
#include <nlohmann/json.hpp>

// local includes
#include "config.h"
#include "crypto.h"
#include "duoshine.h"
#include "duoshine_clip.h"
#include "duoshine_trial.h"
#include "logging.h"
#include "network.h"
#include "platform/common.h"
#include "rtsp.h"
#include "stream.h"
#include "utility.h"

using namespace std::literals;

namespace duoshine::trial {
  namespace {
    namespace asio = boost::asio;
    using asio::ip::udp;
    using nlohmann::json;
    using std::chrono::steady_clock;

#pragma pack(push, 1)

    struct data_header_t {
      char magic[4];
      boost::endian::little_uint32_at step;
      boost::endian::little_uint32_at sequence;  // of the packet in its step
      boost::endian::little_uint32_at burst;
      boost::endian::little_uint16_at index;  // of the packet in its burst
      boost::endian::little_uint16_at count;  // of packets in the burst
      boost::endian::little_uint64_at sent;  // nanoseconds of this PC's steady clock
      boost::endian::little_uint32_at zero;
    };

    static_assert(sizeof(data_header_t) == HEADER_BYTES);

    struct end_t {
      char magic[4];
      boost::endian::little_uint32_at step;
      boost::endian::little_uint32_at packets;
      boost::endian::little_uint32_at bursts;
      boost::endian::little_uint64_at nanoseconds;  // from the first packet to the last
      boost::endian::little_uint64_at bytes;
    };

#pragma pack(pop)

    /// The one test that runs, or has just run.
    struct test_t {
      asio::io_context io;
      udp::socket sock {io};
      std::string token;
      asio::ip::address remote;  // who opened it, and may send hellos
      asio::ip::address local;  // what is sent comes from here
      std::atomic<bool> over {false};

      std::mutex way;  // guards peer
      std::optional<udp::endpoint> peer;  // where the newest hello came from

      std::mutex steps;  // guards sender
      std::thread sender;
      std::atomic<bool> sending {false};

      std::unique_ptr<platf::deinit_t> qos;
      std::thread listener;

      ~test_t() {
        over = true;
        if (listener.joinable()) {
          listener.join();
        }
      }
    };

    std::mutex mutex;  // guards test. Neither of its threads takes it.
    std::unique_ptr<test_t> test;
    std::uint64_t streams = 0;  // goes up each time a stream starts

    bool send_one(test_t &test, udp::endpoint peer, const void *data, std::size_t size) {
      auto address = peer.address();
      auto info = platf::send_info_t {nullptr, 0, (const char *) data, size, (std::uintptr_t) test.sock.native_handle(), address, peer.port(), test.local};
      return platf::send(info);
    }

    std::optional<udp::endpoint> peer_of(test_t &test) {
      std::lock_guard lock {test.way};
      return test.peer;
    }

    /// Answers hellos until the test is over, and then closes its socket.
    void listen(test_t &test) {
      platf::set_thread_name("trial::listen");
      std::array<char, HELLO_BYTES + 16> buffer;
      udp::endpoint from;
      const auto began = steady_clock::now();
      auto heard = began;

      std::function<void()> receive = [&]() {
        test.sock.async_receive_from(asio::buffer(buffer), from, [&](const boost::system::error_code &ec, std::size_t size) {
          if (ec == asio::error::operation_aborted) {
            return;
          }
          if (!ec && net::normalize_address(from.address()) == test.remote && is_hello({buffer.data(), size}, test.token)) {
            heard = steady_clock::now();
            {
              std::lock_guard lock {test.way};
              test.peer = from;
            }
            if (!test.qos) {
              auto address = from.address();
              test.qos = platf::enable_socket_qos(test.sock.native_handle(), address, from.port(), platf::qos_data_type_e::video, true);
            }
            send_one(test, from, buffer.data(), size);
          }
          receive();
        });
      };
      receive();

      while (!test.over) {
        test.io.run_for(20ms);
        auto now = steady_clock::now();
        if (now - heard > SILENCE || now - began > LONGEST) {
          break;
        }
      }
      test.over = true;
      {
        std::lock_guard lock {test.steps};
        if (test.sender.joinable()) {
          test.sender.join();
        }
      }
      test.qos.reset();
      boost::system::error_code ec;
      test.sock.close(ec);
      test.io.poll();
      BOOST_LOG(info) << "DuoShine: the network test is over"sv;
    }

    /**
     * @brief Sends the bursts of a step, then what was sent.
     *
     * The pacing inside a burst is that of videoBroadcastThread() for a frame, copied from there so that how streams are sent isn't
     * touched. A change to one belongs in the other.
     */
    void send_step(test_t &test, step_t step) {
      platf::set_thread_name("trial::send");
      platf::adjust_thread_priority(platf::thread_priority_e::high);
      auto done = util::fail_guard([&]() {
        test.sending = false;
      });
      auto timer = platf::create_high_precision_timer();
      if (!timer || !*timer) {
        BOOST_LOG(error) << "DuoShine: no timer for a network test"sv;
        return;
      }

      const auto count = packets_per_burst(step);
      std::vector<std::uint8_t> data(count * PACKET_BYTES);
      std::mt19937_64 random {std::random_device {}()};
      for (std::size_t i = 0; i + 8 <= data.size(); i += 8) {
        auto value = random();
        std::memcpy(&data[i], &value, 8);
      }
      std::vector<platf::buffer_descriptor_t> buffers;
      buffers.emplace_back((const char *) data.data(), data.size());

      // As for a stream: everything sent counts
      const auto wire = (int) ((std::int64_t) step.kilobits * (100 + step.protection) / 100);
      const auto per_ms = std::max<std::size_t>(1, duoshine::pace(wire, step.wireless) / 1000 / PACKET_BYTES / 8);
      const auto batch = std::min({(std::size_t) 64, 64 * 1024 / PACKET_BYTES, per_ms});
      const auto bursts = std::max<std::int64_t>(1, (std::int64_t) step.milliseconds * step.fps / 1000);
      const auto interval = std::chrono::nanoseconds {1s} / step.fps;

      std::uint32_t sequence = 0;
      std::uint32_t packets = 0;
      std::uint32_t sent_bursts = 0;
      const auto start = steady_clock::now();
      auto first = start;
      auto last = start;
      auto next_frame_start = start;

      for (std::int64_t burst = 0; burst < bursts && !test.over; burst++) {
        auto now = steady_clock::now();
        if (auto due = start + burst * interval; now < due) {
          timer->sleep_for(due - now);
          now = steady_clock::now();
        }
        // A PC that can't keep up doesn't go on for longer than it was asked for.
        if (burst && now - start > std::chrono::milliseconds {step.milliseconds}) {
          break;
        }
        const auto peer = peer_of(test);
        if (!peer) {
          break;
        }
        auto address = peer->address();
        auto frame_start = std::max(next_frame_start, now);
        std::size_t frame_sent = 0;
        std::size_t group_sent = 0;

        for (std::size_t from = 0; from < count && !test.over; from += batch) {
          const auto size = std::min(batch, count - from);
          if (step.wireless || group_sent >= per_ms || frame_sent == 0) {
            auto due = frame_start + std::chrono::duration_cast<std::chrono::nanoseconds>(1ms) * frame_sent / per_ms;
            auto now = steady_clock::now();
            if (now < due) {
              timer->sleep_for(due - now);
            } else if (step.wireless && now - due > 500us) {
              frame_start += now - due - 500us;
            }
            group_sent = 0;
          }

          const auto at = steady_clock::now();
          if (!packets) {
            first = at;
          }
          for (auto i = from; i < from + size; i++) {
            auto header = reinterpret_cast<data_header_t *>(&data[i * PACKET_BYTES]);
            std::memcpy(header->magic, "DUOT", 4);
            header->step = step.number;
            header->sequence = sequence++;
            header->burst = (std::uint32_t) burst;
            header->index = (std::uint16_t) i;
            header->count = (std::uint16_t) count;
            header->sent = (std::uint64_t) std::chrono::duration_cast<std::chrono::nanoseconds>(at.time_since_epoch()).count();
            header->zero = 0;
          }

          auto info = platf::batched_send_info_t {nullptr, 0, buffers, PACKET_BYTES, from, size, (std::uintptr_t) test.sock.native_handle(), address, peer->port(), test.local};
          if (platf::send_batch(info)) {
            packets += size;
          } else {
            for (auto i = from; i < from + size; i++) {
              packets += send_one(test, *peer, &data[i * PACKET_BYTES], PACKET_BYTES);
            }
          }
          last = steady_clock::now();
          group_sent += size;
          frame_sent += size;
        }
        next_frame_start = frame_start + std::chrono::duration_cast<std::chrono::nanoseconds>(1ms) * frame_sent / per_ms;
        ++sent_bursts;
      }

      end_t end {};
      std::memcpy(end.magic, "DUOE", 4);
      end.step = step.number;
      end.packets = packets;
      end.bursts = sent_bursts;
      end.nanoseconds = (std::uint64_t) std::chrono::duration_cast<std::chrono::nanoseconds>(last - first).count();
      end.bytes = (std::uint64_t) packets * PACKET_BYTES;
      // From here on another step may be asked for: a client does that as soon as it has one of these.
      test.sending = false;
      done.disable();
      for (int i = 0; i < 5 && !test.over; i++) {
        timer->sleep_for(10ms);
        if (auto peer = peer_of(test)) {
          send_one(test, *peer, &end, sizeof(end));
        }
      }
    }

    std::optional<std::string> interface_of(const asio::ip::address &local) {
#ifdef __linux__
      ifaddrs *list = nullptr;
      if (getifaddrs(&list)) {
        return std::nullopt;
      }
      auto done = util::fail_guard([&]() {
        freeifaddrs(list);
      });
      for (auto one = list; one; one = one->ifa_next) {
        if (!one->ifa_addr || (one->ifa_addr->sa_family != AF_INET && one->ifa_addr->sa_family != AF_INET6)) {
          continue;
        }
        boost::system::error_code ec;
        auto address = asio::ip::make_address(platf::from_sockaddr(one->ifa_addr), ec);
        if (!ec && net::normalize_address(address) == net::normalize_address(local)) {
          return one->ifa_name;
        }
      }
#endif
      return std::nullopt;
    }

    json refusal(const std::string &why) {
      return {{"refused", why}};
    }

    bool streaming() {
      return rtsp_stream::session_count() > 0 || rtsp_stream::launching();
    }

    json open(const asio::ip::address &local, const asio::ip::address &remote) {
      std::uint64_t before;
      {
        std::lock_guard lock {mutex};
        before = streams;
      }
      // Asked without the lock: finding out can wait for a stream to end, and a stream that starts waits for the lock.
      if (streaming()) {
        return refusal("A game is being streamed.");
      }

      std::lock_guard lock {mutex};
      if (before != streams) {
        return refusal("A game is being streamed.");
      }
      if (test && !test->over && test->remote != remote) {
        return refusal("Another network test is running.");
      }
      test.reset();

      auto next = std::make_unique<test_t>();
      auto family = net::af_from_enum_string(config::sunshine.address_family);
      auto port = net::map_port(stream::VIDEO_STREAM_PORT);
      boost::system::error_code ec;
      next->sock.open(family == net::IPV4 ? udp::v4() : udp::v6(), ec);
      if (!ec) {
        boost::system::error_code too_small;
        next->sock.set_option(asio::socket_base::send_buffer_size(1024 * 1024), too_small);  // as for a stream
        auto bind = asio::ip::make_address(net::get_bind_address(family), ec);
        if (!ec) {
          next->sock.bind(udp::endpoint {bind, port}, ec);
        }
      }
      if (ec) {
        BOOST_LOG(warning) << "DuoShine: no port for a network test: "sv << ec.message();
        return refusal("The port for the test is in use.");
      }
      next->token = util::hex_vec(crypto::rand(16));
      next->remote = remote;
      next->local = local;
      next->listener = std::thread {listen, std::ref(*next)};

      json answer {{"port", port}, {"token", next->token}, {"most", MOST_KILOBITS}};
      if (auto name = interface_of(local)) {
        if (auto link = link_mbps("/sys/class/net", *name)) {
          answer["link"] = *link;
        }
      }
      test = std::move(next);
      BOOST_LOG(info) << "DuoShine: a network test begins"sv;
      return answer;
    }

    json begin_step(const asio::ip::address &remote, const json &wish) {
      step_t step {
        wish.at("step").get<std::uint32_t>(),
        wish.at("kilobits").get<int>(),
        wish.at("fps").get<int>(),
        wish.at("milliseconds").get<int>(),
        wish.value("wireless", false),
        wish.value("protection", 0),
      };
      auto token = wish.at("token").get<std::string>();

      std::lock_guard lock {mutex};
      if (!test || test->over || test->token != token || test->remote != remote) {
        return refusal("No such test. It may have ended.");
      }
      if (auto why = wrong_with(step); !why.empty()) {
        return refusal(why);
      }
      if (!peer_of(*test)) {
        return refusal("No hello has arrived yet.");
      }
      std::lock_guard steps {test->steps};
      if (test->over) {
        return refusal("No such test. It may have ended.");
      }
      if (test->sending) {
        return refusal("The step before is still being sent.");
      }
      if (test->sender.joinable()) {
        test->sender.join();
      }
      test->sending = true;
      test->sender = std::thread {send_step, std::ref(*test), step};
      BOOST_LOG(info) << "DuoShine: network test, step "sv << step.number << ": "sv << step.kilobits << " Kbps at "sv << step.fps << " for "sv << step.milliseconds << " ms, "sv << step.protection << "% protection, "sv << (step.wireless ? "by radio"sv : "by cable"sv);
      return {{"started", true}};
    }

    json close(const asio::ip::address &remote, const json &wish) {
      auto token = wish.at("token").get<std::string>();
      std::lock_guard lock {mutex};
      if (!test || test->token != token || test->remote != remote) {
        return refusal("No such test. It may have ended.");
      }
      test.reset();
      return {{"closed", true}};
    }
  }  // namespace

  std::string wrong_with(const step_t &step) {
    if (step.kilobits < 1 || step.kilobits > MOST_KILOBITS) {
      return "The bitrate is out of range.";
    }
    if (step.fps < 10 || step.fps > 480) {
      return "The frame rate is out of range.";
    }
    if (step.milliseconds < 1 || step.milliseconds > MOST_MILLISECONDS) {
      return "The time is out of range.";
    }
    if (step.protection < 0 || step.protection > 100) {
      return "The protection is out of range.";
    }
    return {};
  }

  std::size_t packets_per_burst(const step_t &step) {
    auto bytes = (std::uint64_t) step.kilobits * 125 * (100 + step.protection) / 100 / step.fps;
    return std::max<std::size_t>(1, (bytes + PACKET_BYTES - 1) / PACKET_BYTES);
  }

  bool is_hello(std::string_view data, std::string_view token) {
    return data.size() == HELLO_BYTES && data.starts_with("DUOH"sv) && token.size() == 32 && data.substr(8, 32) == token;
  }

  std::optional<int> link_mbps(const std::filesystem::path &sys_class_net, std::string_view interface) {
    auto at = sys_class_net / interface;
    std::error_code ec;
    if (interface.empty() || !std::filesystem::exists(at / "device", ec)) {
      return std::nullopt;
    }
    // Not for every card, and -1 without a cable
    std::ifstream in {at / "speed"};
    int speed = 0;
    if (!(in >> speed) || speed <= 0) {
      return std::nullopt;
    }
    return speed;
  }

  void request(const boost::asio::ip::address &local, const boost::asio::ip::address &remote, const std::string &body, answer_t answer) {
    auto say = [&](const json &what) {
      answer("application/json", what.dump());
    };
    auto wish = json::parse(body, nullptr, false);
    if (!wish.is_object()) {
      say(refusal("Not understood."));
      return;
    }
    const auto who = net::normalize_address(remote);
    try {
      auto action = wish.value("action", ""s);
      if (action == "open") {
        say(open(local, who));
      } else if (action == "step") {
        say(begin_step(who, wish));
      } else if (action == "close") {
        say(close(who, wish));
      } else if (action == "clip") {
        clip::wish_t clip {
          clip::format_of(wish.at("codec").get<std::string>()),
          wish.at("width").get<int>(),
          wish.at("height").get<int>(),
          wish.at("fps").get<int>(),
          wish.at("kilobits").get<int>(),
          wish.value("bits", 8),
          wish.value("fullColour", false),
          wish.value("hdr", false),
          wish.value("frames", 32),
        };
        if (streaming()) {
          say(refusal("A game is being streamed."));
        } else {
          clip::make(clip, std::move(answer));
        }
      } else {
        say(refusal("Not understood."));
      }
    } catch (const json::exception &e) {
      BOOST_LOG(warning) << "DuoShine: a request for a test that couldn't be read: "sv << e.what();
      say(refusal("Not understood."));
    }
  }

  void make_way() {
    clip::make_way();
    std::lock_guard lock {mutex};
    ++streams;
    test.reset();
  }

  void end_all() {
    make_way();
    clip::end_all();
  }
}  // namespace duoshine::trial
