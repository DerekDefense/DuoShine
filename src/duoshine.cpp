/**
 * @file src/duoshine.cpp
 * @brief Definitions for what DuoShine adds to Sunshine.
 */
// standard includes
#include <algorithm>
#include <map>
#include <mutex>

// lib includes
#include <nlohmann/json.hpp>

// local includes
#include "config.h"
#include "duoshine.h"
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

  int picture_kilobits(int configured, int protection, int audio_channels, bool high_quality_audio) {
    auto left = (std::int64_t) configured;
    if (protection <= 80) {
      left = left * (100 - protection) / 100;
    }
    left -= std::min<std::int64_t>((high_quality_audio ? 256 : 96) * audio_channels, left / 5);
    left -= std::min<std::int64_t>(500, left / 10);
    return (int) left;
  }

  std::string stream_request(const boost::asio::ip::address &address, const std::string &body) {
    using nlohmann::json;
    json answer {{"version", PROJECT_VERSION}, {"can", {"size", "speed", "bitrate", "protection"}}};
    json refused = json::object();

    auto session = rtsp_stream::find_session(address);
    if (session && !body.empty()) {
      auto live = stream::session::live(*session);
      try {
        auto wish = json::parse(body);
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
        stream::session::change(*session, live);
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
        stream["protection"] = live.protection;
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
