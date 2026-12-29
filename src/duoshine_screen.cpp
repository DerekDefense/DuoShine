/**
 * @file src/duoshine_screen.cpp
 * @brief Definitions for the screen that is made for the device.
 */
// standard includes
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>

// local includes
#include "config.h"
#include "duoshine_screen.h"
#include "globals.h"
#include "logging.h"
#include "platform/common.h"
#include "rtsp.h"

using namespace std::literals;

#ifdef SUNSHINE_BUILD_GAMESCOPE
namespace platf {
  /// Tells Gamescope to draw for a screen like this, or for the PC's own. In gamescopegrab.cpp.
  bool gamescope_set_screen(int width, int height, int fps, int nits);
  bool gamescope_own_screen();
}  // namespace platf
#endif

namespace duoshine::screen {
  namespace {
    /// How long a device that was lost can take to come back before the TV shows the game again.
    constexpr auto LOST = 60s;
    /// A device that leaves may only be starting over, with another setting. So this isn't quite at once.
    constexpr auto LEFT = 2s;

    struct screen_t {
      int width;
      int height;
      int fps;
      int nits;
      bool operator==(const screen_t &) const = default;
    };

    std::mutex mutex;
    std::optional<screen_t> now;  // only a screen that Gamescope confirmed
    bool needs_restore = false;  // a partial switch can still leave the TV off
    int brightness = 0;  // of the device's screen, in nits
    std::uint64_t turn = 0;  // goes up whenever a wait for giving the screen back is pointless

#ifdef SUNSHINE_BUILD_GAMESCOPE
    std::filesystem::path allowed() {
      return platf::appdata().parent_path() / "device-screen";  // beside DuoShine's other switches
    }

    /// Whether Gaming Mode runs on DuoShine's Gamescope: its number is written down by the script that starts it.
    bool running() {
      auto folder = std::getenv("XDG_RUNTIME_DIR");
      std::string number;
      std::string name;
      return folder && std::getline(std::ifstream {std::filesystem::path {folder} / "duoshine-gamescope"}, number) && !number.empty() &&
             std::ranges::all_of(number, [](unsigned char c) {
               return std::isdigit(c);
             }) &&
             std::getline(std::ifstream {"/proc/" + number + "/comm"}, name) && name.starts_with("gamescope");
    }

    std::filesystem::path mark() {
      return allowed() += ".switching";
    }

    /// If Gamescope should end over a change, its next start finds this mark and leaves Gaming Mode to SteamOS's own.
    void watch() {
      static std::atomic<std::uint64_t> changes {0};
      auto mine = ++changes;
      std::ofstream {mark()} << "";
      task_pool.pushDelayed([mine] {
        if (std::error_code ignored; mine == changes && running()) {
          std::filesystem::remove(mark(), ignored);
        }
      },
                            10s);
    }

    bool set(const screen_t &wanted) {
      if (now == wanted) {
        return true;
      }
      watch();
      needs_restore = true;
      if (!platf::gamescope_set_screen(wanted.width, wanted.height, wanted.fps, wanted.nits)) {
        now.reset();
        BOOST_LOG(warning) << "DuoShine: Gamescope didn't confirm the device's screen"sv;
        return false;
      }
      now = wanted;
      BOOST_LOG(info) << "DuoShine: Gaming Mode is on the device's screen, "sv << wanted.width << 'x' << wanted.height << '@' << wanted.fps << (wanted.nits ? ", HDR up to "s + std::to_string(wanted.nits) + " nits" : ", SDR"s);
      return true;
    }

    void unset() {
      if (needs_restore) {
        now.reset();
        watch();
        needs_restore = !platf::gamescope_own_screen();
        if (needs_restore) {
          BOOST_LOG(warning) << "DuoShine: Gamescope didn't accept the return to the PC's own screen"sv;
        }
        platf::streaming_will_stop();  // Steam and games get their own sizes back too
      }
    }
#else
    bool set(const screen_t &) {
      return false;
    }

    void unset() {}
#endif

    void give_back_after(std::chrono::milliseconds wait) {
      auto mine = ++turn;
      task_pool.pushDelayed([mine] {
        std::lock_guard lock {mutex};
        if (turn == mine) {
          unset();
        }
      },
                            wait);
    }
  }  // namespace

  state_e state() {
#ifdef SUNSHINE_BUILD_GAMESCOPE
    std::error_code ignored;
    if (config::video.capture != "gamescope" || !std::filesystem::exists("gamescope/gamescopectl", ignored)) {
      return state_e::impossible;
    }
    if (!std::filesystem::exists(allowed(), ignored)) {
      return state_e::off;
    }
    return running() ? state_e::ready : state_e::restart;
#else
    return state_e::impossible;
#endif
  }

  std::string state_name() {
    switch (state()) {
      case state_e::off:
        return "off";
      case state_e::restart:
        return "restart";
      case state_e::ready:
        return "ready";
      default:
        return "";
    }
  }

  void prepare(const rtsp_stream::launch_session_t &session) {
    std::lock_guard lock {mutex};
    brightness = session.enable_hdr ? session.peak : 0;
    if (session.own_screen && state() == state_e::ready && session.width >= 128 && session.height >= 128 && session.fps > 0) {
      set({session.width & ~1, session.height & ~1, std::clamp(session.fps, 10, 480), brightness});
    } else {
      unset();
    }
    if (needs_restore) {
      give_back_after(LOST);  // in case the device never arrives
    }
  }

  void playing() {
    std::lock_guard lock {mutex};
    ++turn;
  }

  void over(bool lost) {
    std::lock_guard lock {mutex};
    if (needs_restore) {
      give_back_after(lost ? LOST : LEFT);
    } else {
      platf::streaming_will_stop();
    }
  }

  void give_back() {
    std::lock_guard lock {mutex};
    ++turn;
    unset();
  }

  void reset() {
    std::lock_guard lock {mutex};
#ifdef SUNSHINE_BUILD_GAMESCOPE
    if (state() == state_e::ready) {
      std::error_code ignored;
      std::filesystem::remove(mark(), ignored);
      platf::gamescope_own_screen();
    }
#endif
    platf::streaming_will_stop();
  }

  std::string change(bool own, int nits, int width, int height, int fps) {
    std::lock_guard lock {mutex};
    brightness = nits;
    if (!own) {
      unset();
      return needs_restore ? "Gaming Mode didn't accept the PC's own screen." : "";
    }
    switch (state()) {
      case state_e::off:
        return "It is switched off in DuoShine's panel.";
      case state_e::restart:
        return "Gaming Mode has to start anew once.";
      case state_e::impossible:
        return "This PC can't change its screen.";
      default:
        return set({width, height, fps, nits}) ? "" : "Gaming Mode didn't confirm the device's screen.";
    }
  }

  bool follow(int width, int height, int fps) {
    std::lock_guard lock {mutex};
    return now && set({width, height, fps, now->nits});
  }

  bool in_use() {
    std::lock_guard lock {mutex};
    return now.has_value();
  }

  int nits() {
    std::lock_guard lock {mutex};
    return brightness;
  }
}  // namespace duoshine::screen
