/**
 * @file src/platform/linux/gamescopegrab.cpp
 * @brief DuoShine: capture of SteamOS Gaming Mode from the picture Gamescope offers over PipeWire.
 *
 * Needs no special rights. The game is asked to draw at exactly the size the client wants, whatever the shape of the
 * PC's own screen, by setting the mode of the screen Gamescope shows to games. Gamescope offers its picture in the
 * shape of its own output, so the parts beside the game are cut off here.
 *
 * Gamescope as released offers 8-bit SDR only. With DuoShine's own patch (steamos/gamescope) it offers HDR10 as well.
 */
// standard includes
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

// platform includes
#include <unistd.h>

// lib includes
#include <pipewire/pipewire.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>

// local includes
#include "pipewire.cpp"
#include "src/duoshine_screen.h"
#include "src/pyrowave_encode.h"

namespace gamescope {
  using namespace std::literals;

  /// What the registry says about Gamescope's stream.
  struct node_t {
    uint32_t id = PW_ID_ANY;
    uint64_t serial = SPA_ID_INVALID;
  };

  /// Looks once through everything PipeWire knows for a video source called "gamescope".
  static node_t find_node() {
    struct search_t {
      pw_main_loop *loop;
      node_t found;
      int sync;
    } search {};

    pw_init(nullptr, nullptr);
    search.loop = pw_main_loop_new(nullptr);
    auto context = search.loop ? pw_context_new(pw_main_loop_get_loop(search.loop), nullptr, 0) : nullptr;
    auto core = context ? pw_context_connect(context, nullptr, 0) : nullptr;
    if (core) {
      auto registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
      spa_hook registry_hook {};
      spa_hook core_hook {};
      static const pw_registry_events registry_events = {
        .version = PW_VERSION_REGISTRY_EVENTS,
        .global = [](void *data, uint32_t id, uint32_t, const char *type, uint32_t, const spa_dict *props) {
          if (!props || strcmp(type, PW_TYPE_INTERFACE_Node) != 0) {
            return;
          }
          auto name = spa_dict_lookup(props, PW_KEY_NODE_NAME);
          auto kind = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS);
          // The name is that of Gamescope's own file, which some systems wrap in another.
          if (name && kind && strstr(name, "gamescope") && !strcmp(kind, "Video/Source")) {
            auto &found = static_cast<search_t *>(data)->found;
            found.id = id;
            if (auto serial = spa_dict_lookup(props, PW_KEY_OBJECT_SERIAL)) {
              found.serial = std::strtoull(serial, nullptr, 10);
            }
          }
        },
      };
      static const pw_core_events core_events = {
        .version = PW_VERSION_CORE_EVENTS,
        .done = [](void *data, uint32_t, int seq) {
          if (auto search = static_cast<search_t *>(data); seq == search->sync) {
            pw_main_loop_quit(search->loop);
          }
        },
      };
      pw_registry_add_listener(registry, &registry_hook, &registry_events, &search);
      pw_core_add_listener(core, &core_hook, &core_events, &search);
      search.sync = pw_core_sync(core, PW_ID_CORE, 0);
      pw_main_loop_run(search.loop);
      spa_hook_remove(&registry_hook);
      spa_hook_remove(&core_hook);
      pw_proxy_destroy(reinterpret_cast<pw_proxy *>(registry));
      pw_core_disconnect(core);
    }
    if (context) {
      pw_context_destroy(context);
    }
    if (search.loop) {
      pw_main_loop_destroy(search.loop);
    }
    return search.found;
  }

  /**
   * @brief Talks to Gamescope the way Steam does when a game's resolution is changed: through properties on its X displays.
   *
   * Gaming Mode has two of them: 0 for Steam's own screens and 1 for games. The first takes the orders for both.
   */
  class control_t {
  public:
    control_t() {
      for (auto name : {std::getenv("DISPLAY"), std::getenv("STEAM_GAME_DISPLAY_0"), const_cast<char *>(":0"), const_cast<char *>(":1"), const_cast<char *>(":2"), const_cast<char *>(":3")}) {
        auto display = name ? XOpenDisplay(name) : nullptr;
        if (!display) {
          continue;
        }
        // Only Gamescope's displays carry this, and it says which one it is.
        auto server = property(display, "GAMESCOPE_XWAYLAND_SERVER_ID");
        if (!server || *server < 0 || *server >= (long) displays.size() || displays[*server]) {
          XCloseDisplay(display);
          continue;
        }
        displays[*server] = display;
      }
    }

    ~control_t() {
      for (auto display : displays) {
        if (display) {
          XCloseDisplay(display);
        }
      }
    }

    control_t(const control_t &) = delete;

    explicit operator bool() const {
      return displays[0] != nullptr;
    }

    using size_t = std::pair<int, int>;
    using sizes_t = std::array<std::optional<size_t>, 2>;

    /// Some sessions give Steam and games a single shared Xwayland screen.
    sizes_t targets(int width, int height) const {
      size_t size {width, height};
      return {size, displays[1] ? std::optional {size} : std::nullopt};
    }

    /// The screens that Steam and games see now.
    sizes_t sizes() const {
      sizes_t result;
      for (std::size_t server = 0; server < displays.size(); ++server) {
        if (displays[server]) {
          XWindowAttributes attributes {};
          if (XGetWindowAttributes(displays[server], DefaultRootWindow(displays[server]), &attributes)) {
            result[server] = size_t {attributes.width, attributes.height};
          }
        }
      }
      return result;
    }

    /// Gives Steam and games screens of these sizes. Bigger than the PC's own is fine: Gamescope fits them.
    bool set_sizes(const sizes_t &wanted) const {
      auto now = sizes();
      for (long server : {1L, 0L}) {
        if (!wanted[server] || !now[server] || wanted[server] == now[server]) {
          continue;
        }
        std::array<long, 4> mode {server, wanted[server]->first, wanted[server]->second, 1};
        // Gamescope reads the property when it gets to it, and a second change before that would hide the first. Usually it does so
        // at once. But when its own screen changes meanwhile, as when the TV comes back, it throws the property away unread.
        for (int i = 0; i < 300 && sizes()[server] != wanted[server]; ++i) {
          if (i % 25 == 0) {
            XChangeProperty(displays[0], DefaultRootWindow(displays[0]), XInternAtom(displays[0], "GAMESCOPE_XWAYLAND_MODE_CONTROL", False), XA_CARDINAL, 32, PropModeReplace, reinterpret_cast<unsigned char *>(mode.data()), mode.size());
            XSync(displays[0], False);
          }
          std::this_thread::sleep_for(10ms);
        }
      }
      return check_sizes(wanted);
    }

    bool check_sizes(const sizes_t &wanted) const {
      auto actual = sizes();
      auto label = [](const std::optional<size_t> &size) {
        return size ? std::format("{}x{}", size->first, size->second) : "unavailable"s;
      };
      bool matched = (!wanted[0] || actual[0] == wanted[0]) && (!wanted[1] || actual[1] == wanted[1]);
      BOOST_LOG(info) << "[gamescope] Steam screen "sv << label(actual[0]) << " (requested "sv << label(wanted[0])
                      << "), game screen "sv << label(actual[1]) << " (requested "sv << label(wanted[1]) << ')';
      return matched;
    }

    /// The PC's own sizes, kept on Gamescope's display itself: they outlive DuoShine if it stops in the middle of a game,
    /// and are gone together with the Gaming Mode they belong to.
    std::optional<sizes_t> kept() const {
      std::array<std::optional<long>, 4> n;
      for (int i = 0; i < 4; ++i) {
        n[i] = property(displays[0], "DUOSHINE_OWN_SIZES", i);
      }
      if (!n[0] || !n[1] || !n[2] || !n[3]) {
        return std::nullopt;
      }
      sizes_t result;
      for (std::size_t server = 0; server < result.size(); ++server) {
        if (auto width = *n[server * 2], height = *n[server * 2 + 1]; width > 0 && height > 0) {
          result[server] = size_t {(int) width, (int) height};
        }
      }
      return result;
    }

    void keep(const sizes_t &own) const {
      std::array<long, 4> n {};
      for (std::size_t server = 0; server < own.size(); ++server) {
        if (own[server]) {
          n[server * 2] = own[server]->first;
          n[server * 2 + 1] = own[server]->second;
        }
      }
      XChangeProperty(displays[0], DefaultRootWindow(displays[0]), XInternAtom(displays[0], "DUOSHINE_OWN_SIZES", False), XA_CARDINAL, 32, PropModeReplace, reinterpret_cast<unsigned char *>(n.data()), n.size());
      XSync(displays[0], False);
    }

    /// Where Gamescope keeps the EDID of the screen in use, for games.
    std::string edid_file() const {
      return text("GAMESCOPE_DISPLAY_EDID_PATH");
    }

    /// Our virtual connector offers exactly one mode. The TV can already have the requested size.
    bool device_mode(const std::string &mode, int fps, bool hdr) const {
      return text("GAMESCOPE_DISPLAY_MODE_LIST_EXTERNAL") == mode &&
             property(displays[0], "GAMESCOPE_DISPLAY_REFRESH_RATE_FEEDBACK") == fps &&
             property(displays[0], "GAMESCOPE_DISPLAY_SUPPORTS_HDR") == int(hdr);
    }

    void forget() const {
      XDeleteProperty(displays[0], DefaultRootWindow(displays[0]), XInternAtom(displays[0], "DUOSHINE_OWN_SIZES", False));
      XSync(displays[0], False);
    }

  private:
    std::string text(const char *name) const {
      Atom type;
      int format;
      unsigned long count;
      unsigned long left;
      unsigned char *data = nullptr;
      std::string value;
      if (XGetWindowProperty(displays[0], DefaultRootWindow(displays[0]), XInternAtom(displays[0], name, False), 0, 1024, False, AnyPropertyType, &type, &format, &count, &left, &data) == Success && data) {
        if (format == 8 && count && !left) {
          value.assign(reinterpret_cast<char *>(data), count - (data[count - 1] == 0));
        }
        XFree(data);
      }
      return value;
    }

    static std::optional<long> property(Display *display, const char *name, long place = 0) {
      auto atom = XInternAtom(display, name, True);
      if (atom == None) {
        return std::nullopt;
      }
      Atom type;
      int format;
      unsigned long count = 0;
      unsigned long left;
      unsigned char *data = nullptr;
      std::optional<long> value;
      if (XGetWindowProperty(display, DefaultRootWindow(display), atom, place, 1, False, XA_CARDINAL, &type, &format, &count, &left, &data) == Success && data && count && format == 32) {
        value = *reinterpret_cast<long *>(data);
      }
      if (data) {
        XFree(data);
      }
      return value;
    }

    std::array<Display *, 2> displays {};
  };

  /// What Steam and games saw before the first stream, to give back after the last one.
  static std::mutex sizes_mutex;

  /// Where the game is in Gamescope's picture: as large as fits, in the middle.
  struct part_t {
    int x, y, width, height;
  };

  static part_t game_in(int width, int height, int game_width, int game_height) {
    auto fit = std::min((double) width / game_width, (double) height / game_height);
    part_t part {};
    part.width = std::min(width, (int) std::lround(game_width * fit)) & ~1;
    part.height = std::min(height, (int) std::lround(game_height * fit)) & ~1;
    // A pixel more or less is only the rounding of the two sizes
    if (std::abs(part.width - game_width) <= 2 && std::abs(part.height - game_height) <= 2 && game_width <= width && game_height <= height) {
      part.width = game_width;
      part.height = game_height;
    }
    part.x = (width - part.width) / 2;
    part.y = (height - part.height) / 2;
    return part;
  }

  /// The size to ask for so that the game in the picture has exactly its own size, on an output of this shape.
  static std::pair<int, int> ask_for(double shape, int game_width, int game_height) {
    auto even = [](double value) {
      return ((int) std::ceil(value - 0.01) + 1) & ~1;
    };
    return shape * game_height >= game_width ? std::pair {even(shape * game_height), game_height} : std::pair {game_width, even(game_width / shape)};
  }

  /// The shape of Gamescope's output, as last seen.
  static std::atomic<double> output_shape {16.0 / 9};

  /// Tells DuoShine's own Gamescope which screen to draw for, as "tv" or WIDTHxHEIGHT@HZ:NITS.
  static bool tell(const std::string &screen) {
    auto command = std::format("env -u LD_LIBRARY_PATH GAMESCOPE_WAYLAND_DISPLAY=\"${{GAMESCOPE_WAYLAND_DISPLAY:-gamescope-0}}\" timeout 2 gamescope/gamescopectl duoshine_screen {} >/dev/null 2>&1", screen);
    return std::system(command.c_str()) == 0;
  }

  /// How bright a screen gets by its own account, in nits, 0 if it doesn't say: the HDR block in its EDID.
  static int peak_in(const std::string &edid_file) {
    std::ifstream in {edid_file, std::ios::binary};
    std::vector<unsigned char> edid {std::istreambuf_iterator<char> {in}, {}};
    for (std::size_t block = 128; block + 128 <= edid.size(); block += 128) {
      auto b = edid.data() + block;
      if (b[0] != 2) {
        continue;
      }
      for (int i = 4; i < b[2] && b[2] < 128; i += 1 + (b[i] & 31)) {
        if (b[i] >> 5 == 7 && (b[i] & 31) >= 4 && b[i + 1] == 6 && i + 4 < b[2] && b[i + 4]) {
          return (int) std::lround(50 * std::exp2(b[i + 4] / 32.0));
        }
      }
    }
    return 0;
  }

  class gamescope_t: public pipewire::pipewire_display_t {
  public:
    explicit gamescope_t(const video::config_t &config):
        wanted_width(config.width),
        wanted_height(config.height),
        config_fps(config.framerateX100 > 0 ? config.framerateX100 / 100.0 : config.framerate) {
      // Only Gamescope with DuoShine's patch offers HDR. The encoders that read ordinary memory take 8 bits, except PyroWave.
      auto hdr = config.wantsHdr && config.dynamicRange;
      pipewire.accept_hdr(hdr, hdr && config.videoFormat == pyrowave::VIDEO_FORMAT);
    }

    int configure_stream(const std::string &, int &out_pipewire_fd, uint32_t &out_pipewire_node, uint64_t &out_pipewire_objectserial) override {
      auto node = find_node();
      if (node.id == PW_ID_ANY) {
        BOOST_LOG(error) << "[gamescope] No picture offered. Is Gaming Mode running?"sv;
        return -1;
      }
      out_pipewire_fd = -1;
      out_pipewire_node = node.id;
      out_pipewire_objectserial = node.serial;

      if (video::probing) {
        // Encoders are only being tried. Whatever is on the TV stays as it is.
      } else if (duoshine::screen::follow(wanted_width, wanted_height, std::max(1, (int) std::lround(config_fps)))) {
        output_shape = (double) wanted_width / wanted_height;
      } else if (control_t control; control) {
        {
          std::lock_guard lock {sizes_mutex};
          if (!control.kept()) {
            control.keep(control.sizes());
          }
        }
        if (!control.set_sizes(control.targets(wanted_width, wanted_height))) {
          BOOST_LOG(warning) << "[gamescope] Couldn't confirm both screen sizes"sv;
        }
      } else {
        BOOST_LOG(warning) << "[gamescope] Can't reach Gamescope's controls, so games keep the size they have"sv;
      }

      // Gamescope offers its whole output, no larger than asked for. What was offered last is only replaced with the next
      // picture, which comes when something moves, so there is no long wait for it here: if the size changes later,
      // everything is set up again.
      negotiation_ms = 600;
      offset_x = 0;
      offset_y = 0;
      std::tie(width, height) = asked = ask_for(output_shape, wanted_width, wanted_height);
      pipewire.request_size(width, height);
      return 0;
    }

    /// Gamescope offers plain, untiled memory only, so there is nothing to ask a Wayland server.
    int find_formats() override {
      static std::uint64_t linear = DRM_FORMAT_MOD_LINEAR;
      dmabuf_infos[0] = {SPA_VIDEO_FORMAT_xBGR_210LE, &linear, 1};  // HDR, for the day it is offered
      dmabuf_infos[1] = {SPA_VIDEO_FORMAT_BGRx, &linear, 1};
      n_dmabuf_infos = 2;
      return 0;
    }

    bool follows_client() override {
      return true;
    }

    void verify_and_update_display_parameters() override {
      env_width = logical_width = env_logical_width = width;
      env_height = logical_height = env_logical_height = height;
    }

    /// The first size offered shows the shape of the output. If it isn't what was thought, better ask again.
    bool size_is_final(int negotiated_width, int negotiated_height) override {
      auto right = ask_for((double) negotiated_width / negotiated_height, wanted_width, wanted_height);
      if (tries < 3 && (std::abs(right.first - asked.first) > 4 || std::abs(right.second - asked.second) > 4)) {
        ++tries;
        output_shape = (double) negotiated_width / negotiated_height;
        asked = right;
        pipewire.cleanup_stream();
        shared_state->negotiated_width.store(0);
        shared_state->negotiated_height.store(0);
        shared_state->stream_dead.store(false);
        shared_state->disconnected.store(false);
        pipewire.request_size(asked.first, asked.second);
        pipewire.ensure_stream(mem_type, asked.first, asked.second, framerate, dmabuf_infos.data(), n_dmabuf_infos, display_is_nvidia);
        return false;
      }
      // A PC's screen smaller than the client's can't offer more than itself. Once seen, there is nothing to wait for.
      static std::pair<int, int> largest;
      if (std::pair {negotiated_width, negotiated_height} == largest && negotiated_width < asked.first) {
        return true;
      }
      if (std::abs(negotiated_width - asked.first) <= 2 && std::abs(negotiated_height - asked.second) <= 2) {
        return true;
      }
      if (waited_since == std::chrono::steady_clock::time_point {}) {
        waited_since = std::chrono::steady_clock::now();
      } else if (std::chrono::steady_clock::now() - waited_since > 500ms && negotiated_width < asked.first) {
        largest = {negotiated_width, negotiated_height};
      }
      return false;
    }

    /// What games are told about the brightness, so that the device can show it as it is meant.
    int peak() override {
      if (duoshine::screen::in_use()) {
        return duoshine::screen::nits();
      }
      if (control_t control; control) {
        if (auto nits = peak_in(control.edid_file())) {
          return nits;
        }
      }
      return 1000;
    }

    /// From here on the display is the game, not the bars around it.
    void settled() override {
      auto game = game_in(width, height, wanted_width, wanted_height);
      picture_x = game.x;
      picture_y = game.y;
      picture_width = width;
      picture_height = height;
      width = env_width = logical_width = env_logical_width = game.width;
      height = env_height = logical_height = env_logical_height = game.height;
      BOOST_LOG(info) << "[gamescope] Offered "sv << picture_width << 'x' << picture_height << ", asked for "sv << asked.first << 'x' << asked.second
                      << ", capture after cropping "sv << width << 'x' << height << " at "sv << picture_x << ',' << picture_y;
    }

  private:
    int wanted_width;
    int wanted_height;
    double config_fps;
    std::pair<int, int> asked;
    int tries = 0;
    std::chrono::steady_clock::time_point waited_since;
  };
}  // namespace gamescope

// Public API for misc.cpp
namespace platf {
  std::shared_ptr<display_t> gamescope_display(mem_type_e hwdevice_type, const std::string &display_name, const video::config_t &config) {
    if (!pipewire::pipewire_display_t::init_pipewire_and_check_hwdevice_type(hwdevice_type)) {
      return nullptr;
    }
    auto display = std::make_shared<gamescope::gamescope_t>(config);
    return display->init(hwdevice_type, display_name, config) ? nullptr : display;
  }

  bool gamescope_set_screen(int width, int height, int fps, int nits) {
    gamescope::control_t control;
    if (!control) {
      BOOST_LOG(warning) << "[gamescope] Can't verify the screen without Gamescope's controls"sv;
      return false;
    }
    {
      std::lock_guard lock {gamescope::sizes_mutex};
      if (!control.kept()) {
        control.keep(control.sizes());
      }
    }
    auto mode = std::format("{}x{}@{}", width, height, fps);
    auto wanted = control.targets(width, height);
    if (!gamescope::tell(std::format("{}:{}", mode, nits))) {
      return false;
    }
    // Wait for the virtual output itself before setting the two X screens. Their size alone
    // can't tell a new 120 Hz screen from the old 60 Hz one at the same resolution.
    auto applied = [&] {
      return control.device_mode(mode, fps, nits > 0);
    };
    for (int i = 0; i < 150 && !applied(); ++i) {
      std::this_thread::sleep_for(10ms);
    }
    if (!applied()) {
      control.check_sizes(wanted);
      BOOST_LOG(warning) << "[gamescope] Couldn't confirm the requested virtual output "sv << mode << (nits ? " HDR"sv : " SDR"sv);
      return false;
    }
    return control.set_sizes(wanted) && applied();
  }

  bool gamescope_own_screen() {
    return gamescope::tell("tv");
  }

  /// Gives games back the screen they had before.
  void gamescope_restore() {
    std::lock_guard lock {gamescope::sizes_mutex};
    if (gamescope::control_t control; control) {
      if (auto own = control.kept()) {
        if (control.set_sizes(*own)) {
          control.forget();
          BOOST_LOG(info) << "[gamescope] Steam and games have their own screen sizes back"sv;
        } else {
          BOOST_LOG(warning) << "[gamescope] Kept the original sizes for another attempt at restoring them"sv;
        }
      }
    }
  }

  std::vector<std::string> gamescope_display_names() {
    if (gamescope::find_node().id == PW_ID_ANY) {
      return {};
    }
    return {"Gaming Mode"};
  }
}  // namespace platf
