// The test pictures themselves, as numbers. Nothing here knows of a window or a graphics card, so they can be checked without either.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace pictures {
  /// SMPTE ST 2084: how HDR10 writes down light. 0 to 10,000 nits become 0 to 1.
  inline double pq(double nits) {
    double y = std::pow(std::clamp(nits / 10000, 0.0, 1.0), 2610.0 / 16384);
    return nits <= 0 ? 0 : std::pow((3424.0 / 4096 + 2413.0 / 128 * y) / (1 + 2392.0 / 128 * y), 2523.0 / 32);
  }

  struct light_t {
    double r, g, b;  ///< Nits of each, with the primaries of an ordinary (BT.709) screen.
  };

  inline light_t grey(double nits) {
    return {nits, nits, nits};
  }

  /// What is on show, and what is known about the screen.
  struct show_t {
    int picture = 0;
    int level = 400;  ///< For `brightest`, in nits.
    bool words = true;
    bool hdr = true;
    int said = 0;  ///< The most that the screen says it can do, in nits, which is what games go by. 0 if it doesn't.
  };

  inline const std::vector<int> &levels() {
    static const std::vector<int> all = [] {
      std::vector<int> v;
      for (int n = 100; n < 1000; n += 50) {
        v.push_back(n);
      }
      for (int n = 1000; n < 5000; n += 100) {
        v.push_back(n);
      }
      for (int n = 5000; n <= 10000; n += 500) {
        v.push_back(n);
      }
      return v;
    }();
    return all;
  }

  /// The next level up (1) or down (-1).
  inline int next_level(int now, int way) {
    auto &all = levels();
    auto at = std::lower_bound(all.begin(), all.end(), now) - all.begin() + way;
    return all[std::clamp<long>(at, 0, (long) all.size() - 1)];
  }

  class font_t {
  public:
    struct letter_t {
      int width;
      const uint8_t *pixels;
    };

    int height = 0, size = 0;

    bool load(const std::string &path) {
      std::ifstream file(path, std::ios::binary);
      bytes.assign(std::istreambuf_iterator<char>(file), {});
      if (bytes.size() < 10 || std::memcmp(bytes.data(), "DUOF", 4)) {
        return false;
      }
      auto two = [&](size_t at) {
        return bytes[at] | bytes[at + 1] << 8;
      };
      const int count = two(4);
      height = two(6);
      size = two(8);
      size_t pixels = 10 + size_t(count) * 6;
      for (int i = 0; i < count; ++i) {
        const size_t at = 10 + size_t(i) * 6;
        if (at + 6 > bytes.size()) {
          return false;
        }
        const int width = two(at + 4);
        if (pixels + size_t(width) * height > bytes.size()) {
          return false;
        }
        letters[two(at) | two(at + 2) << 16] = {width, bytes.data() + pixels};
        pixels += size_t(width) * height;
      }
      return height > 0 && size > 0;
    }

    const letter_t *find(uint32_t code) const {
      auto it = letters.find(code);
      return it == letters.end() ? nullptr : &it->second;
    }

  private:
    std::vector<uint8_t> bytes;
    std::map<uint32_t, letter_t> letters;
  };

  /// A picture of 10 bits a colour in PQ with the primaries of BT.2020, red in the lowest bits. Without HDR 8 bits for an ordinary
  /// screen, blue in the lowest bits.
  class canvas_t {
  public:
    canvas_t(int width, int height, bool hdr, const font_t &font):
        w(width),
        h(height),
        hdr(hdr),
        px(size_t(width) * height),
        font(font) {
      fill(0, 0, w, h, code(grey(0)));
    }

    const int w, h;
    const bool hdr;
    std::vector<uint32_t> px;

    uint32_t raw(int r, int g, int b) const {
      return hdr ? 3u << 30 | uint32_t(b) << 20 | uint32_t(g) << 10 | uint32_t(r) : 255u << 24 | uint32_t(r) << 16 | uint32_t(g) << 8 | uint32_t(b);
    }

    uint32_t code(light_t c) const {
      if (!hdr) {  // where white is what 203 nits are in HDR
        auto one = [](double n) {
          return int(std::lround(std::pow(std::clamp(n / 203, 0.0, 1.0), 1 / 2.2) * 255));
        };
        return raw(one(c.r), one(c.g), one(c.b));
      }
      auto one = [](double n) {
        return int(std::lround(pq(n) * 1023));
      };
      return raw(one(0.6274 * c.r + 0.3293 * c.g + 0.0433 * c.b), one(0.0691 * c.r + 0.9195 * c.g + 0.0114 * c.b), one(0.0164 * c.r + 0.0880 * c.g + 0.8956 * c.b));
    }

    void fill(int x, int y, int width, int height, uint32_t what) {
      for (int row = std::max(y, 0); row < std::min(y + height, h); ++row) {
        auto line = px.begin() + size_t(row) * w;
        const int from = std::clamp(x, 0, w), to = std::clamp(x + width, from, w);
        std::fill(line + from, line + to, what);
      }
    }

    template<class F>
    void each(int x, int y, int width, int height, F what) {
      for (int row = std::max(y, 0); row < std::min(y + height, h); ++row) {
        for (int at = std::max(x, 0); at < std::min(x + width, w); ++at) {
          px[size_t(row) * w + at] = what(at - x, row - y);
        }
      }
    }

    static std::vector<uint32_t> codes(const std::string &text) {
      std::vector<uint32_t> all;
      for (size_t i = 0; i < text.size();) {
        const uint8_t c = text[i];
        const int more = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
        uint32_t code = more ? c & (0x3F >> more) : c;
        for (int k = 1; k <= more && i + k < text.size(); ++k) {
          code = code << 6 | (text[i + k] & 0x3F);
        }
        all.push_back(code);
        i += more + 1;
      }
      return all;
    }

    double width_of(const std::string &text, double size) const {
      double sum = 0;
      for (auto c : codes(text)) {
        if (auto letter = font.find(c)) {
          sum += letter->width * size / font.size;
        }
      }
      return sum;
    }

    /// Text whose upper left corner is at x, y. Each pixel is the mean of what it covers in the letter.
    void write(double x, double y, double size, const std::string &text, uint32_t colour) {
      const double step = font.size / size;
      for (auto c : codes(text)) {
        auto letter = font.find(c);
        if (!letter) {
          continue;
        }
        const double wide = letter->width / step;
        for (int row = int(y); row < y + font.height / step; ++row) {
          for (int at = int(x); at < x + wide; ++at) {
            if (row < 0 || at < 0 || row >= h || at >= w) {
              continue;
            }
            constexpr int N = 3;
            int sum = 0;
            for (int i = 0; i < N * N; ++i) {
              const int u = int(std::floor((at + (i % N + 0.5) / N - x) * step)), v = int(std::floor((row + (i / N + 0.5) / N - y) * step));
              if (u >= 0 && v >= 0 && u < letter->width && v < font.height) {
                sum += letter->pixels[v * letter->width + u];
              }
            }
            if (sum) {
              auto &p = px[size_t(row) * w + at];
              p = mix(p, colour, double(sum) / (N * N * 255));
            }
          }
        }
        x += wide;
      }
    }

    /// In as many lines as it takes. Returns where the next one would begin.
    double paragraph(double x, double y, double wide, double size, const std::string &text, uint32_t colour) {
      std::string line;
      auto out = [&] {
        write(x, y, size, line, colour);
        y += size * 1.45;
        line.clear();
      };
      for (size_t at = 0; at < text.size();) {
        const auto end = std::min(text.find(' ', at), text.size());
        const auto word = text.substr(at, end - at);
        if (!line.empty() && width_of(line + " " + word, size) > wide) {
          out();
        }
        line += (line.empty() ? "" : " ") + word;
        at = end + 1;
      }
      out();
      return y;
    }

  private:
    const font_t &font;

    uint32_t mix(uint32_t a, uint32_t b, double part) const {
      const int bits = hdr ? 10 : 8;
      uint32_t out = a >> (3 * bits) << (3 * bits);
      for (int i = 0; i < 3; ++i) {
        const int shift = i * bits, mask = (1 << bits) - 1;
        const int from = a >> shift & mask, to = b >> shift & mask;
        out |= uint32_t(std::lround(from + (to - from) * part)) << shift;
      }
      return out;
    }
  };

  enum { black, dark, brightest, steps, lines, shades, count };

  inline const char *name(int picture) {
    static const char *const all[] = {"Black", "Dark steps", "Brightest", "Bright steps", "Fine lines", "Smooth shades"};
    return all[picture];
  }

  inline std::string explained(const show_t &s) {
    switch (s.picture) {
      case black:
        return "These words go away in a moment, and everything is black. In a dark room the screen should then look switched off. If it glows grey, black isn’t black any more on the way to it: often one side sends limited RGB and the other expects full.";
      case dark:
        return "Eight squares on black, each with its light in nits. The first ones can be too dark for a bright room. If those up to 0.5 can’t be told from black in a dark one, dark parts are lost on the way.";
      case brightest:
        return "The frame is as bright as HDR10 goes. Change the inner square with ▲ and ▼ until it can’t be told from the frame. That is where this screen ends, and it should be the same number by HDMI and on a device that shows it on this screen.";
      case steps:
        return "Each square is brighter than the one before, up to where the screen ends. From there on they look the same. Compare it with the same picture on the same screen by HDMI.";
      case lines:
        return "Lines and checks of a single pixel. Every field should be even, without waves. In the lower ones, red and blue lines and the letters stay apart only with 4:4:4. With 4:2:0 they run into each other.";
      default:
        return "From dark to bright without edges. The second strip has only 8 bits, to compare: if the first one shows the same bands, 10 bits don’t arrive.";
    }
  }

  inline std::string number(double n) {
    char text[32];
    std::snprintf(text, sizeof text, "%g", n);
    return text;
  }

  inline void draw(canvas_t &c, const show_t &s) {
    const int w = c.w, h = c.h;
    const double u = std::min(w / 1920.0, h / 1080.0);  // so that everything has the same place and size on every screen
    const int middle = int(h * 0.40);
    const double light = s.picture == dark ? 8 : 100;
    const auto ink = c.code(grey(light)), quiet = c.code(grey(light * 0.4));
    auto label = [&](double x, double y, const std::string &text, double size = 24) {
      c.write(x - c.width_of(text, size * u) / 2, y, size * u, text, ink);
    };
    auto row = [&](const std::vector<double> &nits, double most) {
      const int n = int(nits.size());
      const double gap = 24 * u, side = std::min(most * u, (w - 160 * u - gap * (n - 1)) / n), left = (w - side * n - gap * (n - 1)) / 2;
      for (int i = 0; i < n; ++i) {
        const double x = left + i * (side + gap);
        c.fill(int(x), int(middle - side / 2), int(side), int(side), c.code(grey(nits[i])));
        label(x + side / 2, middle + side / 2 + 14 * u, number(nits[i]));
      }
    };

    switch (s.picture) {
      case dark:
        row({0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2}, 180);
        break;
      case brightest:
        {
          // A tenth of the picture: OLED screens dim themselves when more than that is bright.
          const int side = int(std::sqrt(w * double(h) * 0.10)), inner = side / 2;
          c.fill((w - side) / 2, middle - side / 2, side, side, c.code(grey(10000)));
          c.fill((w - inner) / 2, middle - inner / 2, inner, inner, c.code(grey(s.level)));
          if (s.words) {
            label(w / 2.0, middle + side / 2 + 14 * u, std::to_string(s.level) + " nits", 44);
          }
          break;
        }
      case steps:
        row({100, 203, 400, 600, 800, 1000, 1500, 2000, 3000, 4000, 10000}, 130);
        break;
      case lines:
        {
          const auto white = c.code(grey(150)), none = c.code(grey(0)), red = c.code({150, 0, 0}), blue = c.code({0, 0, 150}), green = c.code({0, 110, 0}), pink = c.code({150, 0, 150});
          const int wide = int(440 * u), high = int(270 * u), gap = int(40 * u), left = (w - 3 * wide - 2 * gap) / 2, top = middle - high - gap / 2;
          auto at = [&](int i) {
            return std::array {left + i % 3 * (wide + gap), top + i / 3 * (high + gap)};
          };
          auto field = [&](int i, auto what) {
            c.each(at(i)[0], at(i)[1], wide, high, what);
          };
          field(0, [&](int x, int) { return x & 1 ? white : none; });
          field(1, [&](int, int y) { return y & 1 ? white : none; });
          field(2, [&](int x, int y) { return (x + y) & 1 ? white : none; });
          field(3, [&](int x, int) { return x & 1 ? red : blue; });
          field(4, [&](int x, int y) { return (x + y) & 1 ? green : pink; });
          field(5, [&](int, int) { return blue; });
          double y = at(5)[1] + 16 * u;
          for (double size : {14.0, 16.0, 19.0, 23.0, 26.0}) {
            c.write(at(5)[0] + 16 * u, y, size * u, "Red letters on blue, in colour", red);
            y += size * 1.6 * u;
          }
          break;
        }
      case shades:
        {
          const int wide = int(1600 * u), high = int(84 * u), gap = int(18 * u), left = (w - wide) / 2, top = middle - 3 * high - 5 * gap / 2;
          const int most = c.hdr ? int(std::lround(pq(1000) * 1023)) : 255, darkest = c.hdr ? int(std::lround(pq(5) * 1023)) : 90;
          for (int i = 0; i < 6; ++i) {
            c.each(left, top + i * (high + gap), wide, high, [&](int x, int) {
              int v = int(x * double((i == 2 ? darkest : most) + 1) / wide);
              if (i == 1) {
                v = v / 4 * 4;
              }
              return i < 3 ? c.raw(v, v, v) : c.raw(i == 3 ? v : 0, i == 4 ? v : 0, i == 5 ? v : 0);
            });
          }
          break;
        }
      default:
        break;
    }

    if (!s.words) {
      return;
    }
    const double left = 90 * u;
    double y = h * 0.745;
    c.write(left, y, 40 * u, name(s.picture), ink);
    y = c.paragraph(left, y + 58 * u, std::min(w - 2 * left, 1500 * u), 24 * u, explained(s), ink);
    auto screen = std::to_string(w) + " × " + std::to_string(h) + (s.hdr ? ", HDR10" : ", no HDR: turn it on in Steam’s Settings, Display, and open this again");
    if (s.hdr) {
      screen += s.said ? ". Games are told: up to " + std::to_string(s.said) + " nits" : ". Games aren’t told how bright the screen gets";
    }
    c.write(left, h - 108 * u, 20 * u, screen, quiet);
    c.write(left, h - 70 * u, 20 * u, "◀ ▶  picture " + std::to_string(s.picture + 1) + " of " + std::to_string(count) + (s.picture == brightest ? "      ▲ ▼  brightness" : "") + "      A  words on or off      B  leave", quiet);
  }
}  // namespace pictures
