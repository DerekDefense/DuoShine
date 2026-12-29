/**
 * @file src/duoshine.cpp
 * @brief Definitions for what DuoShine adds to Sunshine.
 */
// standard includes
#include <algorithm>
#include <limits>
#include <map>
#include <mutex>

// lib includes
#include <nlohmann/json.hpp>

// local includes
#include "config.h"
#include "duoshine.h"
#include "duoshine_screen.h"
#include "globals.h"
#include "pyrowave_encode.h"
#include "logging.h"
#include "platform/common.h"
#include "rtsp.h"
#include "stream.h"

using namespace std::literals;

namespace duoshine {
  namespace {
    std::mutex mutex;
    std::map<const void *, encoding_t> encodings;

    const char *codec_name(int format) {
      switch (format) {
        case 0:
          return "h264";
        case 1:
          return "hevc";
        case 2:
          return "av1";
        case 100:
          return "pyrowave";
        default:
          return "unknown";
      }
    }

    nlohmann::json describe(const encoding_t &now) {
      return {
        {"width", now.config.width},
        {"height", now.config.height},
        {"fps", now.config.framerate},
        {"kilobits", now.config.bitrate},
        {"codec", codec_name(now.config.videoFormat)},
        {"encoder", now.encoder},
        {"hdr", now.hdr},
        {"bits", now.bits},
        {"fullColour", now.config.chromaSamplingType == 1},
        {"sourceWidth", now.source_width},
        {"sourceHeight", now.source_height},
      };
    }
  }  // namespace

  void encoding_started(const void *channel, encoding_t encoding) {
    std::lock_guard lock {mutex};
    encodings.insert_or_assign(channel, std::move(encoding));
  }

  void encoding_ended(const void *channel) {
    std::lock_guard lock {mutex};
    encodings.erase(channel);
  }

  std::uint8_t mark(const video::config_t &config) {
    return 0x80 | (config.videoFormat == pyrowave::VIDEO_FORMAT ? 3 : config.videoFormat & 7) | (config.chromaSamplingType == 1 ? 8 : 0) | (config.dynamicRange ? 16 : 0) | (config.dynamicRange && config.wantsHdr ? 32 : 0);
  }

  int picture_kilobits(int configured, int protection, int audio_channels, bool high_quality_audio) {
    auto left = (std::int64_t) configured;
    if (protection <= 80) {
      left = left * (100 - protection) / 100;
    }
    left -= std::min<std::int64_t>((high_quality_audio ? 256 : 96) * audio_channels, left / 5);
    left -= std::min<std::int64_t>(500, left / 10);
    return (int) left;
  }

  renewal_e renewal(const video::config_t &running, const video::config_t &wanted) {
    auto same = wanted;
    same.bitrate = running.bitrate;
    if (same != running) {
      return renewal_e::now;
    }
    if (wanted.bitrate == running.bitrate) {
      return renewal_e::keep;
    }
    if (wanted.videoFormat == pyrowave::VIDEO_FORMAT) {
      return renewal_e::retune;
    }
    auto near_enough = running.bitrate <= wanted.bitrate && (std::int64_t) running.bitrate * 5 >= (std::int64_t) wanted.bitrate * 4;
    return near_enough ? renewal_e::keep : renewal_e::when_quiet;
  }

  std::int64_t pace(int kilobits, bool wireless) {
    // Around 80% of a gigabit, or a quarter more than what the client asked for, if that is more: 800 Mbps can't be sent at 800 Mbps.
    auto wired = std::max<std::int64_t>(800'000'000, (std::int64_t) kilobits * 1250);
    // By radio, twice the stream's bitrate is room enough, and 300 Mbps where that is little.
    return wireless ? std::min(wired, std::max<std::int64_t>(300'000'000, (std::int64_t) kilobits * 2000)) : wired;
  }

  std::optional<probe_t> dispersion_t::schedule(int requested, int kilobits, bool wireless, int fps, clock::time_point now) {
    if (!wireless || requested != kilobits || !last || now - seen > 250ms || now < next) {
      return std::nullopt;
    }
    // Leave around 50 ms for the reply. Do not straddle a frame counter wrap or exceed
    // the normal sender's upper bound at the highest supported bitrate.
    const auto lead = std::max(4, fps / 20);
    const auto normal = pace(kilobits, true);
    if (*last > std::numeric_limits<std::uint32_t>::max() - lead - 6 || normal > 4'000'000'000LL) {
      return std::nullopt;
    }
    first = *last + lead;
    next = now + 2s;
    return probe_t {*first, int(normal / 1'000'000), int(normal * 5 / 4 / 1'000'000), kilobits};
  }

  bool dispersion_t::frame(std::uint32_t number, clock::time_point now) {
    if (last && number <= *last) {
      first.reset();
    }
    last = number;
    seen = now;
    if (!first) {
      return false;
    }
    const auto start = *first;
    // Do not carry a trial through a stall, or substitute other frames for missing ones.
    if (now >= next - 1s || number > start + 6) {
      first.reset();
      return false;
    }
    if (number == start + 6) {
      first.reset();
    }
    return number == start || number == start + 3 || number == start + 6;
  }

  void dispersion_t::cancel() {
    first.reset();
    last.reset();
  }

  std::chrono::nanoseconds batch_delay(std::size_t sent, std::size_t per_ms, std::size_t batch, bool tighter) {
    constexpr auto unit = std::chrono::duration_cast<std::chrono::nanoseconds>(1ms);
    const auto ordinary = unit * sent / per_ms;
    return tighter ? ordinary - std::min(ordinary / 5, unit * batch / per_ms) : ordinary;
  }

  int protection_that_fits(std::size_t bytes, std::size_t packet, int wanted, int fewest) {
    for (int percent = std::clamp(wanted, 0, 255); percent > 0; percent--) {
      // As videoBroadcastThread() and fec::encode() cut it
      const std::size_t most_data = 255 * 100 / (100 + percent);
      const auto blocks = (bytes + most_data * packet - 1) / (most_data * packet);
      if (!blocks) {
        return percent;
      }
      if (blocks > MOST_BLOCKS) {
        continue;
      }
      const auto aligned = (bytes / blocks + packet - 1) / packet * packet;
      const auto largest = std::max(aligned, bytes - (blocks - 1) * aligned);
      const auto data = (largest + packet - 1) / packet;
      const auto parity = std::max<std::size_t>((data * percent + 99) / 100, fewest > 0 ? fewest : 0);
      if (data + parity <= 255) {
        return percent;
      }
    }
    return 0;
  }

  std::size_t largest_frame(int packet_size) {
    // Each packet carries packet_size - 16 bytes of the frame. 950 of 1023 in each block leaves room for headers and an encoder
    // that overshoots a little.
    return (std::size_t) MOST_BLOCKS * 950 * std::max(packet_size - 16, 256);
  }

  std::string stream_request(const boost::asio::ip::address &address, const std::string &body) {
    using nlohmann::json;
    json answer {{"version", PROJECT_VERSION}, {"can", {"size", "speed", "bitrate", "protection", "codec", "move", "pace", "dispersion", "trial", "clip"}}};
    json refused = json::object();
    if (screen::state() == screen::state_e::ready) {
      answer["can"].push_back("screen");
    }

    auto wish = body.empty() ? json::object() : json::parse(body, nullptr, false);
    if (!wish.is_object()) {
      refused["request"] = "Not understood.";
      wish = json::object();
    }
    // A device that has just been plugged in isn't known by its address yet, but by what only the two of them know.
    auto token = wish.contains("session") && wish["session"].is_string() ? wish["session"].get<std::string>() : ""s;
    auto session = token.empty() ? nullptr : rtsp_stream::find_session(token);
    // A probe is a status request for one particular stream. Never fall back to another
    // session at the same address, or let a mixed request move the stream or touch its encoder.
    const bool probing = wish.contains("probeKbps");
    if (probing) {
      const auto &rate = wish.at("probeKbps");
      if (wish.size() == 2 && session && stream::session::goes_to(*session, address) &&
          rate.is_number_integer() && rate >= 500 && rate <= 4'000'000) {
        if (auto sample = stream::session::probe(*session, rate.get<int>())) {
          answer["probe"] = {
            {"first", sample->first},
            {"normalMbps", sample->normal_mbps},
            {"fasterMbps", sample->faster_mbps},
            {"kilobits", sample->kilobits},
          };
        }
      }
    }
    if (!probing && session && wish.value("move", json {}) == true) {
      stream::session::move(*session, address);
      answer["moving"] = true;
    }
    if (!probing && !session) {
      session = rtsp_stream::find_session(address);
    }
    if (!probing && session && !wish.empty()) {
      auto live = stream::session::live(*session);
      try {
        auto number = [&](const char *name, int now, int low, int high) {
          if (!wish.contains(name)) {
            return now;
          }
          auto value = wish.at(name).get<int>();
          if (value < low || value > high) {
            refused[name] = "Out of range.";
            return now;
          }
          return value;
        };
        // Encoders want even sizes.
        live.width = number("width", live.width, 128, 8192) & ~1;
        live.height = number("height", live.height, 128, 8192) & ~1;
        live.fps = number("fps", live.fps, 10, 480);
        live.kilobits = number("kilobits", live.kilobits, 500, 4'000'000);
        live.protection = number("protection", live.protection, 0, 100);

        live.wireless = wish.value("wireless", live.wireless);

        if (wish.contains("codec")) {
          auto name = wish.at("codec").get<std::string>();
          for (auto format : {0, 1, 2, pyrowave::VIDEO_FORMAT}) {
            if (name == codec_name(format)) {
              live.format = format;
            }
          }
          live.deep = wish.value("bits", live.deep ? 10 : 8) > 8;
          live.full_colour = wish.value("fullColour", live.full_colour);
          live.hdr = wish.value("hdr", live.hdr) && live.deep;
          if (name != codec_name(live.format) || !video::can_encode(stream::session::wanted_config(*session, live))) {
            refused["codec"] = "This PC can't encode that.";
          }
        }
        // Another screen, or another brightness, for the game that is running. Everything else follows from there.
        // Keep an unsupported codec's bitrate, screen and colour settings out of the running stream.
        if (!refused.contains("codec") && (wish.contains("screen") || wish.contains("peak"))) {
          auto name = wish.value("screen", screen::in_use() ? "own"s : "tv"s);
          auto peak = number("peak", screen::nits() ? screen::nits() : 1000, 100, 10000);
          auto before = std::pair {screen::in_use(), screen::nits()};
          if (name != "own" && name != "tv") {
            refused["screen"] = "Not understood.";
          } else if (auto why = screen::change(name == "own", live.hdr ? peak : 0, live.width, live.height, live.fps); !why.empty()) {
            refused["screen"] = why;
          }
          // A client says it with every change
          if (before != std::pair {screen::in_use(), screen::nits()}) {
            mail::man->event<int>(mail::switch_display)->raise(-1);
          }
        }
        if (!refused.contains("codec")) {
          stream::session::change(*session, live);
        }
      } catch (const json::exception &e) {
        refused["request"] = "Not understood.";
        BOOST_LOG(warning) << "DuoShine: a change that couldn't be read: "sv << e.what();
      }
    }

    if (session) {
      auto live = stream::session::live(*session);
      std::lock_guard lock {mutex};
      if (auto it = encodings.find(session.get()); it != encodings.end()) {
        auto stream = describe(it->second);
        stream["kilobits"] = live.kilobits;
        stream["paceMbps"] = pace(live.kilobits, live.wireless) / 1'000'000;
        stream["protection"] = live.protection;
        stream["screen"] = screen::in_use() ? "own" : "tv";
        stream["capture"] = config::video.capture.empty() ? "automatic" : config::video.capture;
        answer["stream"] = stream;
      }
    }
    if (!refused.empty()) {
      answer["refused"] = refused;
    }
    return answer.dump();
  }

  std::string status() {
    nlohmann::json answer {{"version", PROJECT_VERSION}, {"pyrowave", pyrowave::available()}, {"streams", nlohmann::json::array()}};
    std::lock_guard lock {mutex};
    for (auto &[channel, now] : encodings) {
      answer["streams"].push_back(describe(now));
    }
    return answer.dump();
  }
}  // namespace duoshine
