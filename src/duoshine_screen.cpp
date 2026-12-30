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
    /// A device that would have said that it leaves for good, and didn't, is starting over. The TV stays dark for that.
    constexpr auto RETURNING = 20s;

    struct screen_t {
      int width;
      int height;
      int fps;
      int nits;
      bool operator==(const screen_t &) const = default;
    };

    std::mutex mutex;
    std::optional<screen_t> now;  // the device's screen, or nothing while it is the PC's own
    int brightness = 0;  // of the device's screen, in nits
    bool owed = false;  // the PC's own screen, which Gamescope didn't take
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

    void give_back_after(std::chrono::milliseconds wait);

    bool set(const screen_t &wanted) {
      if (now == wanted) {
        return true;
      }
      watch();
      if (!platf::gamescope_set_screen(wanted.width, wanted.height, wanted.fps, wanted.nits)) {
        BOOST_LOG(warning) << "DuoShine: Gamescope didn't take the device's screen, so it stays on the PC's own"sv;
        return false;
      }
      now = wanted;
      owed = false;
      BOOST_LOG(info) << "DuoShine: Gaming Mode is on the device's screen, "sv << wanted.width << 'x' << wanted.height << '@' << wanted.fps << (wanted.nits ? ", HDR up to "s + std::to_string(wanted.nits) + " nits" : ", SDR"s);
      return true;
    }

    void unset() {
      if (now || owed) {
        now.reset();
        watch();
        owed = !platf::gamescope_own_screen() && running();
        platf::streaming_will_stop();  // Steam and games get their own sizes back too
        if (owed) {
          BOOST_LOG(warning) << "DuoShine: Gamescope didn't take the PC's own screen, so it is asked again soon"sv;
          give_back_after(5s);
        } else {
          BOOST_LOG(info) << "DuoShine: Gaming Mode is on the PC's own screen again"sv;
        }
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
    if (now) {
      give_back_after(LOST);  // in case the device never arrives
    }
  }

  void playing() {
    std::lock_guard lock {mutex};
    ++turn;
  }

  std::chrono::seconds kept_for(bool lost, bool says_leaving, bool left) {
    if (lost) {
      return LOST;
    }
    return says_leaving && !left ? RETURNING : LEFT;
  }

  void over(std::chrono::seconds wait) {
    std::lock_guard lock {mutex};
    if (now || owed) {
      give_back_after(wait);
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
      return {};
    }
    switch (state()) {
      case state_e::off:
        return "It is switched off in DuoShine's panel.";
      case state_e::restart:
        return "Gaming Mode has to start anew once.";
      case state_e::impossible:
        return "This PC can't change its screen.";
      default:
        return set({width, height, fps, nits}) ? "" : "Gaming Mode didn't take the device's screen.";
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
