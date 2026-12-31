// Test pictures for HDR, black, sharpness and colour, shown in Gaming Mode as an HDR game shows its own: a window on Gamescope's display
// for games, with an HDR10 swapchain from Gamescope's Vulkan layer. So they take the same way to a device, or to the TV.
//   duoshine-pictures FONT [NOTES]                         shows them. What was found is added to NOTES when it ends
//   duoshine-pictures FONT --draw WIDTH HEIGHT PICTURE LEVEL [sdr]   writes one to the standard output, for the checks
#define VK_USE_PLATFORM_XLIB_KHR
#include "draw.h"

#include <chrono>
#include <csignal>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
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

  enum class press_e { none, left, right, up, down, words, leave };

  /// Controllers, read as they are. Steam puts one of its own in place of each for a game, and then only those count, as every
  /// press would come twice otherwise.
  class pads_t {
  public:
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
        while (auto entry = readdir(folder)) {
          const std::string path = std::string("/dev/input/") + entry->d_name;
          if (std::strncmp(entry->d_name, "event", 5)) {
            continue;
          }
          const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
          if (fd < 0) {
            continue;
          }
          unsigned long keys[KEY_CNT / (8 * sizeof(long)) + 1] {};
          input_id id {};
          ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
          ioctl(fd, EVIOCGID, &id);
          constexpr int bits = 8 * sizeof(long);
          if (keys[BTN_SOUTH / bits] >> BTN_SOUTH % bits & 1) {
            (id.vendor == 0x28de && id.product == 0x11ff ? steams : others).push_back(path);
          }
          close(fd);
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
      }
    }

    std::vector<press_e> read_all() {
      std::vector<press_e> all;
      for (int fd : fds) {
        input_event e;
        while (fd >= 0 && read(fd, &e, sizeof e) == sizeof e) {
          if (e.type == EV_KEY && e.value == 1) {
            switch (e.code) {
              case BTN_SOUTH:
                all.push_back(press_e::words);
                break;
              case BTN_EAST:
                all.push_back(press_e::leave);
                break;
              case BTN_TL:
              case BTN_DPAD_LEFT:
                all.push_back(press_e::left);
                break;
              case BTN_TR:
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

  private:
    std::vector<std::string> paths;
    std::vector<int> fds;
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
        drop_buffer();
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

    /// False when the window has changed meanwhile, and begin_anew() is needed.
    bool show(const std::vector<uint32_t> &px) {
      uint32_t at = 0;
      const auto got = vkAcquireNextImageKHR(device, swapchain, 1'000'000'000, taken, nullptr, &at);
      if (got == VK_ERROR_OUT_OF_DATE_KHR) {
        return false;
      }
      if (got == VK_TIMEOUT || got == VK_NOT_READY) {  // nobody looks at the moment
        return true;
      }
      check(got, "Getting a picture to draw on");
      make_buffer(px.size() * 4);
      std::memcpy(memory, px.data(), px.size() * 4);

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
      turn(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
      VkBufferImageCopy copy {};
      copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      copy.imageExtent = {size.width, size.height, 1};
      vkCmdCopyBufferToImage(commands, buffer, images[at], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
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
      const auto shown = vkQueuePresentKHR(queue, &present);
      check(vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX), "Drawing");
      check(vkResetFences(device, 1, &fence), "Drawing");
      if (shown == VK_ERROR_OUT_OF_DATE_KHR) {
        return false;
      }
      check(shown, "Showing");
      return true;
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
    VkBuffer buffer = nullptr;
    VkDeviceMemory held = nullptr;
    void *memory = nullptr;
    size_t room = 0;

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
      const char *swap = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
      VkDeviceCreateInfo info {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
      info.queueCreateInfoCount = info.enabledExtensionCount = 1;
      info.pQueueCreateInfos = &one;
      info.ppEnabledExtensionNames = &swap;
      check(vkCreateDevice(card, &info, nullptr, &device), "The graphics card");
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
      info.minImageCount = std::max(can_do.minImageCount, 3u);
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

    void drop_buffer() {
      vkDestroyBuffer(device, buffer, nullptr);
      vkFreeMemory(device, held, nullptr);
      buffer = nullptr;
      held = nullptr;
      room = 0;
    }

    void make_buffer(size_t bytes) {
      if (bytes <= room) {
        return;
      }
      drop_buffer();
      VkBufferCreateInfo info {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
      info.size = bytes;
      info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
      check(vkCreateBuffer(device, &info, nullptr, &buffer), "Memory");
      VkMemoryRequirements needs;
      vkGetBufferMemoryRequirements(device, buffer, &needs);
      VkPhysicalDeviceMemoryProperties kinds;
      vkGetPhysicalDeviceMemoryProperties(card, &kinds);
      constexpr VkMemoryPropertyFlags wanted = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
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
      check(vkMapMemory(device, held, 0, VK_WHOLE_SIZE, 0, &memory), "Memory");
      room = bytes;
    }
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

  std::string about(const screen_t &screen, int said) {
    return std::to_string(screen.size.width) + "x" + std::to_string(screen.size.height) + (screen.hdr ? ", HDR10" : ", no HDR") + (said ? ", games are told " + std::to_string(said) + " nits" : "");
  }

  void run(const pictures::font_t &font, const std::string &notes) {
    window_t window;
    screen_t screen(window);
    pads_t pads;
    pictures::show_t show;
    show.hdr = screen.hdr;
    show.said = window.nits();
    note(notes, "Shown on " + about(screen, show.said));

    std::vector<uint32_t> px;
    bool changed = true, moved = false;
    auto turned = steady::now(), shown = steady::time_point {}, asked = steady::now();
    while (!ended) {
      auto all = window.read_all();
      pads.look();
      for (auto one : pads.read_all()) {
        all.push_back(one);
      }
      for (auto one : all) {
        changed = true;
        switch (one) {
          case press_e::left:
          case press_e::right:
            show.picture = (show.picture + (one == press_e::left ? pictures::count - 1 : 1)) % pictures::count;
            show.words = true;
            turned = steady::now();
            break;
          case press_e::up:
          case press_e::down:
            if (show.picture == pictures::brightest) {
              show.level = pictures::next_level(show.level, one == press_e::up ? 1 : -1);
              moved = true;
            }
            break;
          case press_e::words:
            show.words = !show.words;
            turned = steady::now();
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
      // Going over to a device or back to the TV changes the size, or only HDR and the brightness.
      bool anew = window.width != screen.made_for[0] || window.height != screen.made_for[1];
      if (steady::now() - asked > 1s) {
        asked = steady::now();
        anew |= window.hdr() != screen.hdr;
        if (const int said = window.nits(); said != show.said) {
          show.said = said;
          changed = true;
        }
      }
      if (anew) {
        screen.begin_anew();
        show.hdr = screen.hdr;
        show.said = window.nits();
        note(notes, "Then on " + about(screen, show.said));
        changed = true;
      }
      if (changed) {
        pictures::canvas_t canvas(int(screen.size.width), int(screen.size.height), screen.hdr, font);
        pictures::draw(canvas, show);
        px = std::move(canvas.px);
      }
      if (changed || steady::now() - shown > 500ms) {
        shown = steady::now();
        changed = !screen.show(px);
        if (changed) {
          screen.begin_anew();
          show.hdr = screen.hdr;
        }
      }
      pollfd wait {ConnectionNumber(window.display), POLLIN, 0};
      poll(&wait, 1, 15);
    }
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
    show.hdr = argc < 8;
    show.said = 2000;
    pictures::canvas_t canvas(std::clamp(std::atoi(argv[3]), 1, 16384), std::clamp(std::atoi(argv[4]), 1, 16384), show.hdr, font);
    pictures::draw(canvas, show);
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
