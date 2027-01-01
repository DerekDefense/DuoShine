// Test pictures for HDR, black, sharpness, colour and motion, shown in Gaming Mode as an HDR game shows its own: a window on Gamescope's display
// for games, with an HDR10 swapchain from Gamescope's Vulkan layer. So they take the same way to a device, or to the TV.
//   duoshine-pictures FONT [NOTES]                         shows them. What was found is added to NOTES when it ends
//   duoshine-pictures FONT --draw WIDTH HEIGHT PICTURE LEVEL [sdr|NUMBER [RATE]]   writes one to the standard output, for the checks. NUMBER: which one of a
//                                                        moving one, on a screen with so many a second
#define VK_USE_PLATFORM_XLIB_KHR
#include "draw.h"

#include <chrono>
#include <csignal>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <future>
#include <iostream>
#include <linux/input.h>
#include <poll.h>
#include <stdexcept>
#include <sys/ioctl.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

using namespace std::chrono_literals;
using steady = std::chrono::steady_clock;

namespace {
  volatile std::sig_atomic_t ended = 0;

  struct trouble_t: std::runtime_error {
    using std::runtime_error::runtime_error;
  };

  void check(VkResult result, const char *what) {
    if (result < 0) {
      throw trouble_t(std::string(what) + " failed: " + std::to_string(result));
    }
  }

  template<class T, class F>
  std::vector<T> listed(F ask) {
    uint32_t n = 0;
    ask(&n, nullptr);
    std::vector<T> all(n);
    if (n) {
      ask(&n, all.data());
      all.resize(n);
    }
    return all;
  }

  enum class press_e { none, left, right, up, down, before, after, words, leave };

  /// The system's clock that input and Gamescope go by, in nanoseconds.
  uint64_t now_ns() {
    return uint64_t(steady::now().time_since_epoch() / 1ns);
  }

  /// Controllers, read as they are. Steam puts one of its own in place of each for a game, and then only those count, as every
  /// press would come twice otherwise.
  class pads_t {
  public:
    std::vector<int> fds;
    uint64_t pressed = 0;  ///< When the last press came, by `now_ns`.

    ~pads_t() {
      close_all();
    }

    void look() {
      if (steady::now() - looked < 2s) {
        return;
      }
      looked = steady::now();
      std::vector<std::string> steams, others;
      if (auto folder = opendir("/dev/input")) {
        // Nothing is opened to find out what it is: Linux waits for all processors whenever such a file is closed, which took the time
        // of many pictures.
        while (auto entry = readdir(folder)) {
          const std::string path = std::string("/dev/input/") + entry->d_name, about = std::string("/sys/class/input/") + entry->d_name + "/device/";
          if (std::strncmp(entry->d_name, "event", 5) || !has_key(about + "capabilities/key", BTN_SOUTH) || access(path.c_str(), R_OK)) {
            continue;
          }
          (word(about + "id/vendor") == "28de" && word(about + "id/product") == "11ff" ? steams : others).push_back(path);
        }
        closedir(folder);
      }
      auto &wanted = steams.empty() ? others : steams;
      std::sort(wanted.begin(), wanted.end());
      if (wanted == paths) {
        return;
      }
      close_all();
      paths = wanted;
      for (auto &path : paths) {
        fds.push_back(open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC));
        int clock = CLOCK_MONOTONIC;
        ioctl(fds.back(), EVIOCSCLOCKID, &clock);
      }
    }

    std::vector<press_e> read_all() {
      std::vector<press_e> all;
      for (int fd : fds) {
        input_event e;
        while (fd >= 0 && read(fd, &e, sizeof e) == sizeof e) {
          if (e.value) {
            pressed = uint64_t(e.input_event_sec) * 1'000'000'000 + uint64_t(e.input_event_usec) * 1000;
          }
          if (e.type == EV_KEY && e.value == 1) {
            switch (e.code) {
              case BTN_SOUTH:
                all.push_back(press_e::words);
                break;
              case BTN_EAST:
                all.push_back(press_e::leave);
                break;
              case BTN_TL:
                all.push_back(press_e::before);
                break;
              case BTN_TR:
                all.push_back(press_e::after);
                break;
              case BTN_DPAD_LEFT:
                all.push_back(press_e::left);
                break;
              case BTN_DPAD_RIGHT:
                all.push_back(press_e::right);
                break;
              case BTN_DPAD_UP:
                all.push_back(press_e::up);
                break;
              case BTN_DPAD_DOWN:
                all.push_back(press_e::down);
                break;
            }
          } else if (e.type == EV_ABS && (e.code == ABS_HAT0X || e.code == ABS_HAT0Y) && e.value) {
            all.push_back(e.code == ABS_HAT0X ? (e.value < 0 ? press_e::left : press_e::right) : (e.value < 0 ? press_e::up : press_e::down));
          }
          if ((e.type == EV_KEY && (e.code == BTN_DPAD_UP || e.code == BTN_DPAD_DOWN)) || (e.type == EV_ABS && e.code == ABS_HAT0Y)) {
            held = e.value ? all.back() : press_e::none;
            again = steady::now() + 450ms;
          }
        }
      }
      if (held != press_e::none && steady::now() > again) {  // keeps going while it is held, for the brightness
        all.push_back(held);
        again = steady::now() + 90ms;
      }
      return all;
    }

    static std::string word(const std::string &path) {
      std::ifstream file(path);
      std::string one;
      file >> one;
      return one;
    }

    /// The system writes them as hexadecimal numbers of 64 keys each, the last ones first.
    static bool has_key(const std::string &path, int key) {
      std::ifstream file(path);
      std::vector<std::string> all;
      for (std::string one; file >> one;) {
        all.push_back(one);
      }
      const size_t at = key / 64;
      return at < all.size() && std::strtoull(all[all.size() - 1 - at].c_str(), nullptr, 16) >> key % 64 & 1;
    }

  private:
    std::vector<std::string> paths;
    steady::time_point looked {}, again {};
    press_e held = press_e::none;

    void close_all() {
      for (int fd : fds) {
        if (fd >= 0) {
          close(fd);
        }
      }
      fds.clear();
      held = press_e::none;
    }
  };

  class window_t {
  public:
    Display *display = XOpenDisplay(nullptr);
    Window id = 0;
    int width = 0, height = 0;

    window_t() {
      if (!display) {
        throw trouble_t("There is no display. This runs in Gaming Mode.");
      }
      width = DisplayWidth(display, DefaultScreen(display));
      height = DisplayHeight(display, DefaultScreen(display));
      id = XCreateSimpleWindow(display, root(), 0, 0, width, height, 0, 0, 0);
      XStoreName(display, id, "DuoShine test pictures");
      Atom full = atom("_NET_WM_STATE_FULLSCREEN");
      XChangeProperty(display, id, atom("_NET_WM_STATE"), XA_ATOM, 32, PropModeReplace, reinterpret_cast<unsigned char *>(&full), 1);
      closing = atom("WM_DELETE_WINDOW");
      XSetWMProtocols(display, id, &closing, 1);
      XSelectInput(display, id, StructureNotifyMask | KeyPressMask | ButtonPressMask);
      XSelectInput(display, root(), StructureNotifyMask);
      // Nothing but the picture
      char nothing[1] {};
      XColor none {};
      auto empty = XCreateBitmapFromData(display, id, nothing, 1, 1);
      XDefineCursor(display, id, XCreatePixmapCursor(display, empty, empty, &none, &none, 0, 0));
      XMapWindow(display, id);
      XSync(display, False);
    }

    Window root() const {
      return DefaultRootWindow(display);
    }

    Atom atom(const char *name) const {
      return XInternAtom(display, name, False);
    }

    /// What Gamescope says on its display, as bytes. Numbers come as `long`.
    std::string property(const char *name) const {
      Atom type;
      int format;
      unsigned long n = 0, left;
      unsigned char *data = nullptr;
      std::string out;
      if (XGetWindowProperty(display, root(), atom(name), 0, 1024, False, AnyPropertyType, &type, &format, &n, &left, &data) == Success && data) {
        out.assign(reinterpret_cast<char *>(data), n * (format == 32 ? sizeof(long) : format / 8));
        XFree(data);
      }
      return out;
    }

    bool hdr() const {
      auto said = property("GAMESCOPE_HDR_OUTPUT_FEEDBACK");
      return !said.empty() && said[0];
    }

    /// The most that this screen says it can do, in nits: where games look for it, in the HDR part of its EDID.
    int nits() const {
      std::ifstream file(property("GAMESCOPE_DISPLAY_EDID_PATH").c_str(), std::ios::binary);
      const std::vector<uint8_t> edid(std::istreambuf_iterator<char>(file), {});
      for (size_t block = 128; block + 128 <= edid.size(); block += 128) {
        if (edid[block] != 2) {
          continue;
        }
        for (size_t at = block + 4; at < block + std::min<size_t>(edid[block + 2], 127); at += (edid[at] & 31) + 1) {
          if (edid[at] >> 5 == 7 && (edid[at] & 31) >= 4 && edid[at + 1] == 6 && edid[at + 4]) {
            return int(std::lround(50 * std::pow(2, edid[at + 4] / 32.0)));
          }
        }
      }
      return 0;
    }

    std::vector<press_e> read_all() {
      std::vector<press_e> all;
      while (XPending(display)) {
        XEvent e;
        XNextEvent(display, &e);
        if (e.type == ConfigureNotify && e.xconfigure.window == root()) {
          XMoveResizeWindow(display, id, 0, 0, e.xconfigure.width, e.xconfigure.height);
        } else if (e.type == ConfigureNotify) {
          width = e.xconfigure.width;
          height = e.xconfigure.height;
        } else if (e.type == ClientMessage && Atom(e.xclient.data.l[0]) == closing) {
          all.push_back(press_e::leave);
        } else if (e.type == ButtonPress && e.xbutton.button == 1) {  // a finger or the mouse: the edges are the four directions
          const double x = e.xbutton.x / double(width), y = e.xbutton.y / double(height);
          all.push_back(x < 0.2 ? press_e::left : x > 0.8 ? press_e::right : y < 0.35 ? press_e::up : y > 0.65 ? press_e::down : press_e::words);
        } else if (e.type == KeyPress) {
          switch (XLookupKeysym(&e.xkey, 0)) {
            case XK_Left:
              all.push_back(press_e::left);
              break;
            case XK_Right:
              all.push_back(press_e::right);
              break;
            case XK_Up:
              all.push_back(press_e::up);
              break;
            case XK_Down:
              all.push_back(press_e::down);
              break;
            case XK_Prior:
              all.push_back(press_e::before);
              break;
            case XK_Next:
              all.push_back(press_e::after);
              break;
            case XK_space:
            case XK_Return:
              all.push_back(press_e::words);
              break;
            case XK_Escape:
              all.push_back(press_e::leave);
              break;
            default:
              break;
          }
        }
      }
      return all;
    }

  private:
    Atom closing = 0;
  };

  class screen_t {
  public:
    bool hdr = false;
    VkExtent2D size {};
    std::array<int, 2> made_for {};  ///< The window's size then.

    explicit screen_t(window_t &window):
        window(window) {
      const auto there = listed<VkExtensionProperties>([](uint32_t *n, VkExtensionProperties *p) {
        return vkEnumerateInstanceExtensionProperties(nullptr, n, p);
      });
      std::vector<const char *> wanted {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_XLIB_SURFACE_EXTENSION_NAME};
      if (std::any_of(there.begin(), there.end(), [](auto &e) {
            return !std::strcmp(e.extensionName, VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME);
          })) {
        wanted.push_back(VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME);
      }
      VkApplicationInfo app {VK_STRUCTURE_TYPE_APPLICATION_INFO};
      app.pApplicationName = "DuoShine test pictures";
      app.apiVersion = VK_API_VERSION_1_1;
      VkInstanceCreateInfo info {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
      info.pApplicationInfo = &app;
      info.enabledExtensionCount = uint32_t(wanted.size());
      info.ppEnabledExtensionNames = wanted.data();
      check(vkCreateInstance(&info, nullptr, &instance), "Vulkan");
      make_surface();
      choose_card();
      make_swapchain();
    }

    ~screen_t() {
      if (device) {
        vkDeviceWaitIdle(device);
        drop_swapchain();
        drop_buffers();
        vkDestroyFence(device, fence, nullptr);
        vkDestroySemaphore(device, taken, nullptr);
        vkDestroyCommandPool(device, pool, nullptr);
        vkDestroyDevice(device, nullptr);
      }
      if (surface) {
        vkDestroySurfaceKHR(instance, surface, nullptr);
      }
      if (instance) {
        vkDestroyInstance(instance, nullptr);
      }
    }

    /// After the screen has changed. Whether there is HDR belongs to the surface, so that is made anew as well.
    void begin_anew() {
      vkDeviceWaitIdle(device);
      drop_swapchain();
      vkDestroySurfaceKHR(instance, surface, nullptr);
      surface = nullptr;
      make_surface();
      make_swapchain();
    }

    /// What is shown from now on: the picture, and the pieces that lie over it.
    void take(const std::vector<uint32_t> &px, const std::vector<pictures::sprite_t> &sprites) {
      size_t bytes = px.size() * 4;
      for (auto &one : sprites) {
        bytes += one.px.size() * 4;
      }
      make_buffers(bytes);
      std::memcpy(memory, px.data(), px.size() * 4);
      size_t at = px.size() * 4;
      pieces.clear();
      for (auto &one : sprites) {
        pieces.push_back({at, one.w, one.h});
        std::memcpy(memory + at, one.px.data(), one.px.size() * 4);
        at += one.px.size() * 4;
      }
      fresh = {VkBufferCopy {0, 0, bytes}};
    }

    /// One piece anew, of the same size.
    void take(size_t which, const pictures::sprite_t &one) {
      if (which < pieces.size() && pieces[which].w == one.w && pieces[which].h == one.h) {
        std::memcpy(memory + pieces[which].at, one.px.data(), one.px.size() * 4);
        fresh.push_back({pieces[which].at, pieces[which].at, one.px.size() * 4});
      }
    }

    enum class shown_e { yes, nobody_looks, changed };

    /// Nothing waits behind it but the screen itself. `changed`: so has the window, and begin_anew() is needed.
    shown_e show(const std::vector<pictures::part_t> &parts) {
      uint32_t at = 0;
      const auto got = vkAcquireNextImageKHR(device, swapchain, 1'000'000'000, taken, nullptr, &at);
      if (got == VK_ERROR_OUT_OF_DATE_KHR) {
        return shown_e::changed;
      }
      if (got == VK_TIMEOUT || got == VK_NOT_READY) {
        return shown_e::nobody_looks;
      }
      check(got, "Getting a picture to draw on");

      VkCommandBufferBeginInfo begin {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
      begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
      check(vkBeginCommandBuffer(commands, &begin), "Recording");
      auto turn = [&](VkImageLayout from, VkImageLayout to, VkAccessFlags before, VkAccessFlags after, VkPipelineStageFlags first, VkPipelineStageFlags then) {
        VkImageMemoryBarrier b {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcAccessMask = before;
        b.dstAccessMask = after;
        b.oldLayout = from;
        b.newLayout = to;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = images[at];
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(commands, first, then, 0, 0, nullptr, 0, nullptr, 1, &b);
      };
      if (!fresh.empty()) {  // over to the card's own memory once, and from there every time
        vkCmdCopyBuffer(commands, near, far, uint32_t(fresh.size()), fresh.data());
        fresh.clear();
        VkMemoryBarrier b {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &b, 0, nullptr, 0, nullptr);
      }
      turn(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
      VkBufferImageCopy copy {};
      copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      copy.imageExtent = {size.width, size.height, 1};
      vkCmdCopyBufferToImage(commands, far, images[at], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
      if (!parts.empty()) {
        std::vector<VkBufferImageCopy> over;
        for (auto &p : parts) {
          auto &piece = pieces[p.sprite];
          copy.bufferOffset = piece.at + (size_t(p.from_y) * piece.w + p.from_x) * 4;
          copy.bufferRowLength = uint32_t(piece.w);
          copy.imageOffset = {p.x, p.y, 0};
          copy.imageExtent = {uint32_t(p.w), uint32_t(p.h), 1};
          over.push_back(copy);
        }
        turn(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        vkCmdCopyBufferToImage(commands, far, images[at], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(over.size()), over.data());
      }
      turn(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_WRITE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
      check(vkEndCommandBuffer(commands), "Recording");

      const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
      VkSubmitInfo submit {VK_STRUCTURE_TYPE_SUBMIT_INFO};
      submit.waitSemaphoreCount = submit.commandBufferCount = submit.signalSemaphoreCount = 1;
      submit.pWaitSemaphores = &taken;
      submit.pWaitDstStageMask = &stage;
      submit.pCommandBuffers = &commands;
      submit.pSignalSemaphores = &done[at];
      check(vkQueueSubmit(queue, 1, &submit, fence), "Drawing");
      VkPresentInfoKHR present {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
      present.waitSemaphoreCount = present.swapchainCount = 1;
      present.pWaitSemaphores = &done[at];
      present.pSwapchains = &swapchain;
      present.pImageIndices = &at;
      // Gamescope says later when the picture with this number went to the screen.
      const VkPresentTimeGOOGLE number {++last, 0};
      VkPresentTimesInfoGOOGLE numbers {VK_STRUCTURE_TYPE_PRESENT_TIMES_INFO_GOOGLE};
      numbers.swapchainCount = 1;
      numbers.pTimes = &number;
      if (past) {
        present.pNext = &numbers;
      }
      const auto shown = vkQueuePresentKHR(queue, &present);
      check(vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX), "Drawing");
      check(vkResetFences(device, 1, &fence), "Drawing");
      if (shown == VK_ERROR_OUT_OF_DATE_KHR) {
        return shown_e::changed;
      }
      check(shown, "Showing");
      return shown_e::yes;
    }

    /// The number of the picture that was shown last.
    uint32_t last = 0;

    /// Whether the system says when pictures were on the screen.
    bool tells() const {
      return past;
    }

    /// The numbers of pictures that have been on the screen since the last call, and when, by `now_ns`.
    std::vector<std::pair<uint32_t, uint64_t>> times() {
      std::vector<std::pair<uint32_t, uint64_t>> all;
      if (past) {
        // Never more than there are: Gamescope's layer up to 3.16.20 at least then throws away what it doesn't have, and crashes.
        for (auto &one : listed<VkPastPresentationTimingGOOGLE>([&](uint32_t *n, VkPastPresentationTimingGOOGLE *p) {
               return past(device, swapchain, n, p);
             })) {
          all.emplace_back(one.presentID, one.actualPresentTime);
        }
      }
      return all;
    }

    /// Pictures a second that the screen takes. 0 if nothing says it.
    double rate() {
      VkRefreshCycleDurationGOOGLE one {};
      return cycle && cycle(device, swapchain, &one) == VK_SUCCESS && one.refreshDuration ? 1e9 / double(one.refreshDuration) : 0;
    }

  private:
    window_t &window;
    VkInstance instance = nullptr;
    VkSurfaceKHR surface = nullptr;
    VkPhysicalDevice card = nullptr;
    uint32_t family = 0;
    VkDevice device = nullptr;
    VkQueue queue = nullptr;
    VkCommandPool pool = nullptr;
    VkCommandBuffer commands = nullptr;
    VkFence fence = nullptr;
    VkSemaphore taken = nullptr;
    VkSwapchainKHR swapchain = nullptr;
    std::vector<VkImage> images;
    std::vector<VkSemaphore> done;
    VkBuffer near = nullptr, far = nullptr;  ///< Where the processor writes, and the same in the card's own memory.
    VkDeviceMemory near_held = nullptr, far_held = nullptr;
    char *memory = nullptr;
    size_t room = 0;
    std::vector<VkBufferCopy> fresh;  ///< What is only in `near` so far.

    struct piece_t {
      size_t at;
      int w, h;
    };

    std::vector<piece_t> pieces;
    PFN_vkGetPastPresentationTimingGOOGLE past = nullptr;
    PFN_vkGetRefreshCycleDurationGOOGLE cycle = nullptr;

    void make_surface() {
      VkXlibSurfaceCreateInfoKHR info {VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR};
      info.dpy = window.display;
      info.window = window.id;
      check(vkCreateXlibSurfaceKHR(instance, &info, nullptr, &surface), "The window's surface");
    }

    void choose_card() {
      int best = -1;
      for (auto one : listed<VkPhysicalDevice>([&](uint32_t *n, VkPhysicalDevice *p) {
             return vkEnumeratePhysicalDevices(instance, n, p);
           })) {
        VkPhysicalDeviceProperties about;
        vkGetPhysicalDeviceProperties(one, &about);
        const int worth = about.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2 : about.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 1 : 0;
        const auto extensions = listed<VkExtensionProperties>([&](uint32_t *n, VkExtensionProperties *p) {
          return vkEnumerateDeviceExtensionProperties(one, nullptr, n, p);
        });
        if (worth <= best || std::none_of(extensions.begin(), extensions.end(), [](auto &e) {
              return !std::strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME);
            })) {
          continue;
        }
        uint32_t n = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(one, &n, nullptr);
        std::vector<VkQueueFamilyProperties> families(n);
        vkGetPhysicalDeviceQueueFamilyProperties(one, &n, families.data());
        for (uint32_t i = 0; i < n; ++i) {
          VkBool32 can = VK_FALSE;
          vkGetPhysicalDeviceSurfaceSupportKHR(one, i, surface, &can);
          if (can && families[i].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) {
            best = worth;
            card = one;
            family = i;
            break;
          }
        }
      }
      if (!card) {
        throw trouble_t("No graphics card can show pictures here.");
      }
      const float first = 1;
      VkDeviceQueueCreateInfo one {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
      one.queueFamilyIndex = family;
      one.queueCount = 1;
      one.pQueuePriorities = &first;
      std::vector<const char *> wanted {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
      const auto there = listed<VkExtensionProperties>([&](uint32_t *n, VkExtensionProperties *p) {
        return vkEnumerateDeviceExtensionProperties(card, nullptr, n, p);
      });
      const bool timed = std::any_of(there.begin(), there.end(), [](auto &e) {
        return !std::strcmp(e.extensionName, VK_GOOGLE_DISPLAY_TIMING_EXTENSION_NAME);
      });
      if (timed) {
        wanted.push_back(VK_GOOGLE_DISPLAY_TIMING_EXTENSION_NAME);
      }
      VkDeviceCreateInfo info {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
      info.queueCreateInfoCount = 1;
      info.pQueueCreateInfos = &one;
      info.enabledExtensionCount = uint32_t(wanted.size());
      info.ppEnabledExtensionNames = wanted.data();
      check(vkCreateDevice(card, &info, nullptr, &device), "The graphics card");
      if (timed) {
        past = reinterpret_cast<PFN_vkGetPastPresentationTimingGOOGLE>(vkGetDeviceProcAddr(device, "vkGetPastPresentationTimingGOOGLE"));
        cycle = reinterpret_cast<PFN_vkGetRefreshCycleDurationGOOGLE>(vkGetDeviceProcAddr(device, "vkGetRefreshCycleDurationGOOGLE"));
      }
      vkGetDeviceQueue(device, family, 0, &queue);
      VkCommandPoolCreateInfo p {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
      p.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
      p.queueFamilyIndex = family;
      check(vkCreateCommandPool(device, &p, nullptr, &pool), "Commands");
      VkCommandBufferAllocateInfo c {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
      c.commandPool = pool;
      c.commandBufferCount = 1;
      check(vkAllocateCommandBuffers(device, &c, &commands), "Commands");
      const VkFenceCreateInfo f {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
      check(vkCreateFence(device, &f, nullptr, &fence), "A fence");
      taken = semaphore();
    }

    VkSemaphore semaphore() {
      const VkSemaphoreCreateInfo s {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
      VkSemaphore one;
      check(vkCreateSemaphore(device, &s, nullptr, &one), "A semaphore");
      return one;
    }

    void make_swapchain() {
      VkBool32 can = VK_FALSE;
      vkGetPhysicalDeviceSurfaceSupportKHR(card, family, surface, &can);
      if (!can) {
        throw trouble_t("The graphics card can't show pictures here any more.");
      }
      const auto formats = listed<VkSurfaceFormatKHR>([&](uint32_t *n, VkSurfaceFormatKHR *p) {
        return vkGetPhysicalDeviceSurfaceFormatsKHR(card, surface, n, p);
      });
      const VkSurfaceFormatKHR *chosen = nullptr;
      hdr = false;
      for (auto &f : formats) {
        if (window.hdr() && f.colorSpace == VK_COLOR_SPACE_HDR10_ST2084_EXT && f.format == VK_FORMAT_A2B10G10R10_UNORM_PACK32) {
          chosen = &f;
          hdr = true;
          break;
        }
        if (!chosen && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR && f.format == VK_FORMAT_B8G8R8A8_UNORM) {
          chosen = &f;
        }
      }
      if (!chosen) {
        throw trouble_t("The screen has none of the usual formats.");
      }
      VkSurfaceCapabilitiesKHR can_do;
      check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(card, surface, &can_do), "What the screen can do");
      if (!(can_do.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT)) {
        throw trouble_t("The screen takes no copies.");
      }
      made_for = {window.width, window.height};
      size = can_do.currentExtent;
      if (size.width == UINT32_MAX) {
        size = {uint32_t(window.width), uint32_t(window.height)};
      }
      size.width = std::max(size.width, 1u);
      size.height = std::max(size.height, 1u);
      VkSwapchainCreateInfoKHR info {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
      info.surface = surface;
      // One more than it takes, so that a picture that is made late doesn't show.
      info.minImageCount = std::max(can_do.minImageCount + 1, 4u);
      if (can_do.maxImageCount) {
        info.minImageCount = std::min(info.minImageCount, can_do.maxImageCount);
      }
      info.imageFormat = chosen->format;
      info.imageColorSpace = chosen->colorSpace;
      info.imageExtent = size;
      info.imageArrayLayers = 1;
      info.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
      info.preTransform = can_do.currentTransform;
      info.compositeAlpha = can_do.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
      info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
      info.clipped = VK_TRUE;
      check(vkCreateSwapchainKHR(device, &info, nullptr, &swapchain), "Pictures for the screen");
      images = listed<VkImage>([&](uint32_t *n, VkImage *p) {
        return vkGetSwapchainImagesKHR(device, swapchain, n, p);
      });
      for (size_t i = 0; i < images.size(); ++i) {
        done.push_back(semaphore());
      }
    }

    void drop_swapchain() {
      for (auto one : done) {
        vkDestroySemaphore(device, one, nullptr);
      }
      done.clear();
      images.clear();
      vkDestroySwapchainKHR(device, swapchain, nullptr);
      swapchain = nullptr;
      // One that was signalled for a picture that is never drawn can't be used again.
      vkDestroySemaphore(device, taken, nullptr);
      taken = semaphore();
    }

    void drop_buffers() {
      for (auto [buffer, held] : {std::pair {&near, &near_held}, std::pair {&far, &far_held}}) {
        vkDestroyBuffer(device, *buffer, nullptr);
        vkFreeMemory(device, *held, nullptr);
        *buffer = nullptr;
        *held = nullptr;
      }
      room = 0;
    }

    void make_buffers(size_t bytes) {
      if (bytes <= room) {
        return;
      }
      drop_buffers();
      make_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, near, near_held);
      make_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, far, far_held);
      void *mapped = nullptr;
      check(vkMapMemory(device, near_held, 0, VK_WHOLE_SIZE, 0, &mapped), "Memory");
      memory = static_cast<char *>(mapped);
      room = bytes;
    }

    void make_buffer(size_t bytes, VkBufferUsageFlags usage, VkMemoryPropertyFlags wanted, VkBuffer &buffer, VkDeviceMemory &held) {
      VkBufferCreateInfo info {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
      info.size = bytes;
      info.usage = usage;
      check(vkCreateBuffer(device, &info, nullptr, &buffer), "Memory");
      VkMemoryRequirements needs;
      vkGetBufferMemoryRequirements(device, buffer, &needs);
      VkPhysicalDeviceMemoryProperties kinds;
      vkGetPhysicalDeviceMemoryProperties(card, &kinds);
      VkMemoryAllocateInfo m {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
      m.allocationSize = needs.size;
      m.memoryTypeIndex = UINT32_MAX;
      for (uint32_t i = 0; i < kinds.memoryTypeCount && m.memoryTypeIndex == UINT32_MAX; ++i) {
        if (needs.memoryTypeBits >> i & 1 && (kinds.memoryTypes[i].propertyFlags & wanted) == wanted) {
          m.memoryTypeIndex = i;
        }
      }
      check(vkAllocateMemory(device, &m, nullptr, &held), "Memory");
      check(vkBindBufferMemory(device, buffer, held, 0), "Memory");
    }
  };

  /// How evenly pictures went to the screen, by the times that Gamescope says. Without those, by when it took the next one, which is
  /// less exact.
  class pace_t {
  public:
    void begin() {
      *this = {};
      since = now_ns();
    }

    void add(uint32_t number, uint64_t at, double rate, bool exact) {
      // The first half second has the work of making the picture in it.
      if (at < since + 500'000'000) {
        return;
      }
      if (before && at > before && number == before_number + 1) {
        const double took = double(at - before) / 1e6;
        all += took;
        ++count;
        longest = std::max(longest, took);
        late += rate > 0 && took > (exact ? 1.5 : 2.5) * 1000 / rate;
      }
      before = at;
      before_number = number;
    }

    bool known() const {
      return count > 30;
    }

    /// What the program itself needed between two pictures, at most, in milliseconds.
    void add_work(double took) {
      if (now_ns() > since + 500'000'000) {
        work = std::max(work, took);
      }
    }

    double most_work() const {
      return work;
    }

    std::string words() const {
      char text[120];
      std::snprintf(text, sizeof text, "This PC: %.1f pictures a second, %d late, longest wait %.1f ms", 1000 * count / std::max(all, 0.001), late, longest);
      return text;
    }

    double seconds() const {
      return all / 1000;
    }

  private:
    uint64_t since = 0, before = 0;
    uint32_t before_number = 0;
    int count = 0, late = 0;
    double all = 0, longest = 0, work = 0;
  };

  void note(const std::string &path, const std::string &what) {
    std::cerr << what << std::endl;
    if (path.empty()) {
      return;
    }
    std::vector<std::string> lines;
    {
      std::ifstream before(path);
      for (std::string line; std::getline(before, line);) {
        lines.push_back(line);
      }
    }
    char when[32] {};
    const auto now = std::time(nullptr);
    std::strftime(when, sizeof when, "%F %R", std::localtime(&now));
    lines.push_back(std::string(when) + "  " + what);
    std::ofstream file(path);
    for (size_t i = lines.size() > 20 ? lines.size() - 20 : 0; i < lines.size(); ++i) {
      file << lines[i] << '\n';
    }
  }

  std::string about(screen_t &screen, int said) {
    const double rate = screen.rate();
    return std::to_string(screen.size.width) + "x" + std::to_string(screen.size.height) + (screen.hdr ? ", HDR10" : ", no HDR") + (rate > 0 ? ", " + pictures::number(std::round(rate * 10) / 10) + " a second" : "") + (said ? ", games are told " + std::to_string(said) + " nits" : "");
  }

  void run(const pictures::font_t &font, const std::string &notes) {
    window_t window;
    screen_t screen(window);
    pads_t pads;
    pictures::show_t show;
    pictures::scene_t scene;
    pace_t pace;
    bool changed = true, moved = false;
    uint64_t n = 0;
    auto turned = steady::now(), shown = steady::time_point {}, asked = steady::now(), said = steady::now(), lit = steady::time_point {};
    uint64_t pressed = 0;  // for `answer`, until it is known when the light was on the screen
    uint32_t light = 0;
    std::vector<double> delays;
    std::string place;
    // Writing takes longer than there is for a picture, so it is done beside the drawing.
    std::future<pictures::sprite_t> written;
    bool stale = false;
    steady::duration after {};  // what there was to do after the last picture

    auto look = [&](const char *first) {
      show.hdr = screen.hdr;
      show.said = window.nits();
      show.rate = screen.rate();
      if (const auto now = about(screen, show.said); now != place) {
        note(notes, first + now);
        place = now;
      }
      changed = true;
    };
    // What was measured goes into the notes when another picture follows.
    auto leave = [&] {
      if (pictures::moves(show.picture) && pace.known()) {
        char time[80];
        std::snprintf(time, sizeof time, ", over %.0f s. Its own work between two: %.1f ms at most", pace.seconds(), pace.most_work());
        note(notes, std::string(pictures::name(show.picture)) + ". " + pace.words() + time);
      }
      if (!delays.empty()) {
        std::sort(delays.begin(), delays.end());
        char text[100];
        std::snprintf(text, sizeof text, "Delay. This PC: %.1f ms from the press to the screen, the middle of %zu", delays[delays.size() / 2], delays.size());
        note(notes, text);
        delays.clear();
      }
      show.beat.clear();
    };
    auto turn_to = [&](int picture) {
      leave();
      show.picture = picture;
      show.words = true;
      show.lit = false;
      pressed = 0;
      turned = steady::now();
    };
    look("Shown on ");

    while (!ended) {
      const auto woken = steady::now();
      auto all = window.read_all();
      pads.look();
      const size_t from_keys = all.size();
      for (auto one : pads.read_all()) {
        all.push_back(one);
      }
      for (size_t i = 0; i < all.size(); ++i) {
        const auto one = all[i];
        switch (one) {
          case press_e::left:
          case press_e::right:
            turn_to((show.picture + (one == press_e::left ? pictures::count - 1 : 1)) % pictures::count);
            changed = true;
            break;
          case press_e::before:
          case press_e::after:
            turn_to(pictures::next_group(show.picture, one == press_e::before ? -1 : 1));
            changed = true;
            break;
          case press_e::up:
          case press_e::down:
            if (show.picture == pictures::brightest) {
              show.level = pictures::next_level(show.level, one == press_e::up ? 1 : -1);
              changed = moved = true;
            } else if (pictures::has_speed(show.picture)) {
              const int speed = std::clamp(show.speed + (one == press_e::up ? 1 : -1), 0, int(pictures::speeds.size()) - 1);
              changed |= speed != show.speed;
              show.speed = speed;
            } else if (show.picture == pictures::answer && !show.lit && (!pressed || now_ns() - pressed > 1'000'000'000)) {
              // Only the piece that lights up, as making everything anew would take longer than what is measured.
              show.lit = true;
              lit = steady::now();
              pressed = i < from_keys ? now_ns() : pads.pressed;
              light = screen.last + 1;
              scene.at = pictures::lights(int(screen.size.width), int(screen.size.height), show);
              shown = {};
            }
            break;
          case press_e::words:
            show.words = !show.words;
            turned = steady::now();
            changed = true;
            break;
          case press_e::leave:
            ended = 1;
            break;
          case press_e::none:
            break;
        }
      }
      if (show.picture == pictures::black && show.words && steady::now() - turned > 9s) {
        show.words = false;
        changed = true;
      }
      if (show.lit && steady::now() - lit > 300ms) {
        show.lit = false;
        scene.at = pictures::lights(int(screen.size.width), int(screen.size.height), show);
        shown = {};
      }
      // Going over to a device or back to the TV changes the size, or only HDR, the brightness and the rate.
      bool anew = window.width != screen.made_for[0] || window.height != screen.made_for[1];
      if (steady::now() - asked > 1s) {
        asked = steady::now();
        anew |= window.hdr() != screen.hdr;
        const int nits = window.nits();
        const double rate = screen.rate();
        if (nits != show.said || std::abs(rate - show.rate) > 0.05) {
          show.said = nits;
          show.rate = rate;
          changed = true;
        }
      }
      if (anew) {
        screen.begin_anew();
        look("Then on ");
      }
      if (changed) {
        pictures::canvas_t canvas(int(screen.size.width), int(screen.size.height), screen.hdr, font);
        pictures::draw(canvas, show);
        scene = pictures::scene(canvas, show, font);
        screen.take(canvas.px, scene.sprites);
        pace.begin();
        stale = written.valid();
      }
      const bool moving = pictures::moves(show.picture), running = pictures::runs(show.picture);
      if (moving) {
        pace.add_work(std::chrono::duration<double, std::milli>(steady::now() - woken + after).count());
      }
      if (changed || running || steady::now() - shown > 500ms) {
        const auto how = screen.show(scene.at(n));
        shown = steady::now();
        changed = how == screen_t::shown_e::changed;
        if (changed) {
          screen.begin_anew();
          look("Then on ");
        } else if (how == screen_t::shown_e::yes) {
          ++n;
          if (moving && !screen.tells()) {
            pace.add(screen.last, now_ns(), show.rate, false);
          }
        }
      }
      const auto showed = steady::now();
      for (auto [number, at] : screen.times()) {
        if (moving) {
          pace.add(number, at, show.rate, true);
        }
        if (pressed && number >= light) {
          if (at > pressed && at - pressed < 1'000'000'000) {
            delays.push_back(double(at - pressed) / 1e6);
            char text[80];
            std::snprintf(text, sizeof text, "This PC: %.1f ms from the press to the screen", delays.back());
            show.beat = text;
            said = {};
          }
          pressed = 0;
        }
      }
      if (!scene.sprites.empty() && steady::now() - said > 500ms) {
        said = steady::now();
        if (moving && pace.known()) {
          show.beat = pace.words();
        }
        if (!written.valid()) {
          written = std::async(std::launch::async, [w = int(screen.size.width), h = int(screen.size.height), show, &font] {
            return pictures::beat(w, h, show, font);
          });
        }
      }
      if (written.valid() && written.wait_for(0s) == std::future_status::ready) {
        // One that was begun for another picture, or another size, is thrown away.
        if (const auto one = written.get(); !stale) {
          screen.take(0, one);
        }
        stale = false;
        if (!moving && show.picture == pictures::answer && !show.lit) {
          shown = {};
        }
      }
      after = steady::now() - showed;
      if (!running) {  // a press wakes it at once
        std::vector<pollfd> wait {{ConnectionNumber(window.display), POLLIN, 0}};
        for (int fd : pads.fds) {
          wait.push_back({fd, POLLIN, 0});
        }
        poll(wait.data(), wait.size(), pressed ? 2 : 15);
      }
    }
    leave();
    if (moved) {
      note(notes, "Brightest was left at " + std::to_string(show.level) + " nits");
    }
  }
}  // namespace

int main(int argc, char **argv) {
  pictures::font_t font;
  if (argc < 2 || !font.load(argv[1])) {
    std::cerr << "duoshine-pictures FONT [NOTES]" << std::endl;
    return 1;
  }
  if (argc >= 7 && !std::strcmp(argv[2], "--draw")) {
    pictures::show_t show;
    show.picture = std::clamp(std::atoi(argv[5]), 0, pictures::count - 1);
    show.level = std::atoi(argv[6]);
    show.hdr = argc < 8 || std::strcmp(argv[7], "sdr");
    show.said = 2000;
    show.rate = argc > 8 ? std::atof(argv[8]) : 120;
    pictures::canvas_t canvas(std::clamp(std::atoi(argv[3]), 1, 16384), std::clamp(std::atoi(argv[4]), 1, 16384), show.hdr, font);
    pictures::draw(canvas, show);
    const auto scene = pictures::scene(canvas, show, font);
    for (auto &part : scene.at(argc < 8 ? 0 : std::strtoull(argv[7], nullptr, 10))) {
      auto &piece = scene.sprites[part.sprite];
      for (int row = 0; row < part.h; ++row) {
        std::memcpy(&canvas.px[size_t(part.y + row) * canvas.w + part.x], &piece.px[size_t(part.from_y + row) * piece.w + part.from_x], size_t(part.w) * 4);
      }
    }
    std::fwrite(canvas.px.data(), 4, canvas.px.size(), stdout);
    return 0;
  }
  const std::string notes = argc > 2 ? argv[2] : "";
  for (int one : {SIGTERM, SIGINT, SIGHUP}) {
    std::signal(one, [](int) {
      ended = 1;
    });
  }
  try {
    run(font, notes);
  } catch (const std::exception &e) {
    note(notes, std::string("They couldn't be shown. ") + e.what());
    return 1;
  }
  return 0;
}
