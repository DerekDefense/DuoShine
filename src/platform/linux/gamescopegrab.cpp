/**
 * @file src/platform/linux/gamescopegrab.cpp
 * @brief DuoShine: capture of SteamOS Gaming Mode from the picture Gamescope offers over PipeWire.
 *
 * Needs no special rights. The game is asked to draw at exactly the size the client wants, whatever the shape of the
 * PC's own screen, by setting the mode of the screen Gamescope shows to games. Gamescope offers its picture in the
 * shape of its own output, so the parts beside the game are cut off here.
 *
 * Gamescope as released offers 8-bit SDR only. If it ever offers a 10-bit HDR format, the base class takes it.
 */
// standard includes
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <optional>
#include <thread>

// lib includes
#include <pipewire/pipewire.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>

// local includes
#include "pipewire.cpp"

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
          if (name && kind && !strcmp(name, "gamescope") && !strcmp(kind, "Video/Source")) {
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

  /// Talks to Gamescope the way Steam does when a game's resolution is changed: through properties on its X display.
  class control_t {
  public:
    control_t() {
      // The first of Gamescope's X displays takes the orders. The session says which one it is, otherwise it is :0.
      for (auto name : {std::getenv("DUOSHINE_GAMESCOPE_DISPLAY"), std::getenv("DISPLAY"), const_cast<char *>(":0"), const_cast<char *>(":1")}) {
        if (!name || display) {
          continue;
        }
        display = XOpenDisplay(name);
        // Only Gamescope carries this property.
        if (display && XInternAtom(display, "GAMESCOPE_XWAYLAND_SERVER_ID", True) == None) {
          XCloseDisplay(display);
          display = nullptr;
        }
      }
    }

    ~control_t() {
      if (display) {
        XCloseDisplay(display);
      }
    }

    control_t(const control_t &) = delete;

    explicit operator bool() const {
      return display != nullptr;
    }

    /// Gives games a screen of this size. Bigger than the PC's own is fine: Gamescope fits it.
    void set_game_size(int width, int height) const {
      // Steam's own windows live on the first X display and games on the second. With only one there is no second to change.
      for (long server : {1L, 0L}) {
        std::array<long, 4> mode {server, width, height, 1};
        XChangeProperty(display, DefaultRootWindow(display), XInternAtom(display, "GAMESCOPE_XWAYLAND_MODE_CONTROL", False), XA_CARDINAL, 32, PropModeReplace, reinterpret_cast<unsigned char *>(mode.data()), mode.size());
        XSync(display, False);
        // Gamescope reads the property when it is told of the change; a second change too soon would hide the first.
        std::this_thread::sleep_for(30ms);
      }
    }

  private:
    Display *display = nullptr;
  };

  /// What games saw before the first stream, to give back after the last one.
  static std::mutex original_mutex;
  static std::optional<std::pair<int, int>> original;

  /// The screen games see now, which is the size of the second of Gamescope's X displays.
  static std::optional<std::pair<int, int>> game_size() {
    for (auto name : {std::getenv("DUOSHINE_GAMES_DISPLAY"), const_cast<char *>(":1")}) {
      if (auto display = name ? XOpenDisplay(name) : nullptr) {
        XWindowAttributes attributes {};
        XGetWindowAttributes(display, DefaultRootWindow(display), &attributes);
        XCloseDisplay(display);
        return std::pair {attributes.width, attributes.height};
      }
    }
    return std::nullopt;
  }

  /**
   * @brief The size to ask Gamescope's stream for so that the game inside it has exactly the wanted size, and where the game is.
   * @param output Gamescope's own output.
   * @param game What the client wants.
   */
  struct layout_t {
    int width, height;
    int game_x, game_y, game_width, game_height;
  };

  layout_t lay_out(int output_width, int output_height, int game_width, int game_height) {
    // Gamescope fits the game into its output, then offers the whole output, no larger than it is.
    auto fit = std::min((double) output_width / game_width, (double) output_height / game_height);
    // How much the output has to shrink for the game to come out at its own size.
    auto shrink = std::min(1.0, 1.0 / fit);
    auto even = [](double value) {
      return ((int) std::ceil(value - 0.001) + 1) & ~1;
    };
    layout_t l {};
    l.width = even(output_width * shrink);
    l.height = even(output_height * shrink);
    l.game_width = std::min(l.width, (int) std::lround(game_width * fit * shrink) & ~1);
    l.game_height = std::min(l.height, (int) std::lround(game_height * fit * shrink) & ~1);
    l.game_x = (l.width - l.game_width) / 2;
    l.game_y = (l.height - l.game_height) / 2;
    return l;
  }

  class gamescope_t: public pipewire::pipewire_display_t {
  public:
    explicit gamescope_t(const video::config_t &config):
        wanted_width(config.width),
        wanted_height(config.height) {}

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
      } else if (control_t control; control) {
        {
          std::lock_guard lock {original_mutex};
          if (!original) {
            original = game_size();
          }
        }
        control.set_game_size(wanted_width, wanted_height);
        BOOST_LOG(info) << "[gamescope] Games now see a screen of "sv << wanted_width << 'x' << wanted_height;
      } else {
        BOOST_LOG(warning) << "[gamescope] Can't reach Gamescope's controls, so games keep the size they have"sv;
      }

      // The shape and size of Gamescope's own output come first: a request larger than any screen gives exactly that.
      width = 7680;
      height = 4096;
      offset_x = 0;
      offset_y = 0;
      pipewire.request_size(16384, 16384);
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

    /// Once the first size is known it is Gamescope's whole output. From it follows what to really ask for.
    bool size_is_final(int negotiated_width, int negotiated_height) override {
      if (!layout) {
        layout = lay_out(negotiated_width, negotiated_height, wanted_width, wanted_height);
        output_width = negotiated_width;
        output_height = negotiated_height;
        if (layout->width == negotiated_width && layout->height == negotiated_height) {
          return true;
        }
        // Then the same stream again, just small enough for the game in it to come out at its own size.
        pipewire.cleanup_stream();
        shared_state->negotiated_width.store(0);
        shared_state->negotiated_height.store(0);
        shared_state->stream_dead.store(false);
        pipewire.request_size(layout->width, layout->height);
        pipewire.ensure_stream(mem_type, layout->width, layout->height, framerate, dmabuf_infos.data(), n_dmabuf_infos, display_is_nvidia);
        return false;
      }
      return std::abs(negotiated_width - layout->width) <= 2 && std::abs(negotiated_height - layout->height) <= 2;
    }

    /// From here on the display is the game, not the bars around it.
    void settled() override {
      if (!layout) {
        return;
      }
      picture_x = (width - layout->game_width) / 2;
      picture_y = (height - layout->game_height) / 2;
      picture_width = width;
      picture_height = height;
      width = env_width = logical_width = env_logical_width = layout->game_width;
      height = env_height = logical_height = env_logical_height = layout->game_height;
      BOOST_LOG(info) << "[gamescope] Output "sv << output_width << 'x' << output_height << ", offered at "sv << picture_width << 'x' << picture_height
                      << ", the game is "sv << width << 'x' << height << " at "sv << picture_x << ',' << picture_y
                      << (width < wanted_width ? ". The PC's own screen is smaller than the client's, so the game arrives smaller too"sv : ""sv);
    }

  private:
    int wanted_width;
    int wanted_height;
    int output_width = 0;
    int output_height = 0;
    std::optional<layout_t> layout;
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

  /// Gives games back the screen they had before.
  void gamescope_restore() {
    std::lock_guard lock {gamescope::original_mutex};
    if (!gamescope::original) {
      return;
    }
    if (gamescope::control_t control; control) {
      control.set_game_size(gamescope::original->first, gamescope::original->second);
      BOOST_LOG(info) << "[gamescope] Games have their own screen size back: "sv << gamescope::original->first << 'x' << gamescope::original->second;
    }
    gamescope::original.reset();
  }

  std::vector<std::string> gamescope_display_names() {
    if (gamescope::find_node().id == PW_ID_ANY) {
      return {};
    }
    return {"Gaming Mode"};
  }
}  // namespace platf
