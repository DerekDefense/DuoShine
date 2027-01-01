// The test pictures themselves, as numbers. Nothing here knows of a window or a graphics card, so they can be checked without either.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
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

  /// And back to nits.
  inline double from_pq(double code) {
    const double p = std::pow(std::clamp(code, 0.0, 1.0), 32 / 2523.0);
    return 10000 * std::pow(std::max(p - 3424.0 / 4096, 0.0) / (2413.0 / 128 - 2392.0 / 128 * p), 16384 / 2610.0);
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
    double rate = 0;  ///< Pictures a second that the screen takes. 0 if nothing says it.
    int speed = 1;  ///< For what moves. One of `speeds`.
    bool lit = false;  ///< For `answer`, while it answers.
    std::string beat;  ///< What was measured, for those that move and for `answer`.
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

  /// How far something moves in a second, on a screen of 1920 x 1080.
  inline constexpr std::array speeds {480, 960, 1440, 1920, 2880};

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

    /// Where a word in the middle of a field of this size covers the pixels.
    std::vector<bool> mask(int width, int height, double size, const std::string &text) const {
      canvas_t field(width, height, false, font);
      field.write((width - width_of(text, size)) / 2, (height - size * 1.17) / 2, size, text, field.raw(255, 255, 255));
      std::vector<bool> all(field.px.size());
      for (size_t i = 0; i < all.size(); ++i) {
        all[i] = (field.px[i] & 255) > 127;
      }
      return all;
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

  enum { black, dark, brightest, steps, shades, edges, lines, colour, detail, motion, missed, answer, count };

  /// Where light, sharpness and motion begin.
  inline constexpr std::array groups {int(black), int(edges), int(motion)};

  /// The first picture of the next group (1), or of the one before (-1).
  inline int next_group(int now, int way) {
    int at = 0;
    while (at + 1 < int(groups.size()) && groups[at + 1] <= now) {
      ++at;
    }
    return groups[(at + way + groups.size()) % groups.size()];
  }

  inline const char *name(int picture) {
    static const char *const all[] = {"Black", "Dark steps", "Brightest", "Bright steps", "Smooth shades", "Edges and size", "Fine lines", "Full colour", "Moving detail", "Smooth motion", "Missed pictures", "Delay"};
    return all[picture];
  }

  /// Whether it is another picture each time the screen takes one.
  inline bool moves(int picture) {
    return picture == detail || picture == motion || picture == missed;
  }

  /// Whether it is shown with every refresh, as a game's is. Only `answer` isn't, as nothing may stand in line before its light.
  inline bool runs(int picture) {
    return picture != answer;
  }

  /// Whether ▲ and ▼ change how fast it goes.
  inline bool has_speed(int picture) {
    return picture == detail || picture == motion;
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
      case colour:
        return "Look from where you usually sit. With full colour, 4:4:4, the words FULL stand out and the words HALVED nearly disappear. With 4:2:0 it is the other way around, in both rows. If only the upper row says HALVED, it is 4:2:2. Compare it by HDMI first: some TVs halve the colour themselves unless the input is set up for a PC or for games.";
      case edges:
        return "A line of one pixel goes all around. Where it is missing, that edge is cut off. The large circle is round. The numbers say how many pixels wide each line is: those of 1 are even, without waves. The rings have one middle. If you see more of them around it, the picture is made larger or smaller on the way.";
      case detail:
        return "The same picture twice: the upper one stands still, the lower one moves. Follow it with your eyes. If it turns soft or blocky only while it moves, the codec has too little bitrate for it.";
      case motion:
        return "Follow each one with your eyes. The upper one moves with every picture, the next with every second, the last with every fourth. The upper one should be the sharpest and never jerk. If it looks like the second, every other picture is lost on the way.";
      case missed:
        return s.rate && s.rate < 85 ? "One field lights up at a time, in order. In a slow-motion film made with a phone, none of them is left out. The word above needs a screen with at least 90 pictures a second." : "The bar hides a word, and every picture turns its light around. As long as none is missed, it is an even grey. Each time the word flashes, a picture was shown twice or not at all. Below, one field lights up at a time: in a slow-motion film, none is left out.";
      case answer:
        return "Press ▲ or ▼, and the square lights up. Film the controller and the screen together in slow motion, and count the time from the press to the light: that is the whole delay. The PC’s own part of it is shown here.";
      default:
        return "From dark to bright without edges. The second strip has only 8 bits, to compare: if the first one shows the same bands, 10 bits don’t arrive.";
    }
  }

  inline std::string number(double n) {
    char text[32];
    std::snprintf(text, sizeof text, "%g", n);
    return text;
  }

  /// A piece that lies over the picture, in a place of its own each time.
  struct sprite_t {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
  };

  /// Which part of which sprite goes where.
  struct part_t {
    int sprite, from_x, from_y, x, y, w, h;
  };

  /// What moves in a picture: the pieces, and where they are in the nth one. What they don't cover stays as `draw` made it.
  struct scene_t {
    std::vector<sprite_t> sprites;
    std::function<std::vector<part_t>(uint64_t)> at = [](uint64_t) {
      return std::vector<part_t> {};
    };
  };

  /// What was measured, as a piece of its own, as it changes while the rest goes on.
  inline sprite_t beat(int w, int h, const show_t &s, const font_t &font) {
    const double u = std::min(w / 1920.0, h / 1080.0);
    canvas_t piece(std::max(int(1000 * u), 1), std::max(int(44 * u), 1), s.hdr, font);
    piece.write(piece.w - piece.width_of(s.beat, 26 * u), 4 * u, 26 * u, s.beat, piece.code(grey(100)));
    return {piece.w, piece.h, std::move(piece.px)};
  }

  /// Where the one that `beat` makes lies.
  inline std::vector<part_t> beats(int w, int h, const show_t &s) {
    const double u = std::min(w / 1920.0, h / 1080.0);
    const int wide = std::max(int(1000 * u), 1);
    return s.words ? std::vector<part_t> {{0, 0, 0, w - int(90 * u) - wide, int(h * 0.745 + 6 * u), wide, std::max(int(44 * u), 1)}} : std::vector<part_t> {};
  }

  /// For `answer`: the square, if it is lit.
  inline std::function<std::vector<part_t>(uint64_t)> lights(int w, int h, const show_t &s) {
    auto all = beats(w, h, s);
    const int side = int(300 * std::min(w / 1920.0, h / 1080.0));
    if (s.lit && side) {
      all.push_back({1, 0, 0, (w - side) / 2, int(h * 0.38) - side / 2, side, side});
    }
    return [all](uint64_t) {
      return all;
    };
  }

  /// The pieces for a picture of this size. The one that `beat` makes is the first, where there is any.
  inline scene_t scene(const canvas_t &c, const show_t &s, const font_t &font) {
    scene_t out;
    if (!moves(s.picture) && s.picture != answer) {
      return out;
    }
    const int w = c.w, h = c.h;
    const double u = std::min(w / 1920.0, h / 1080.0), rate = s.rate > 0 ? s.rate : 60;
    const int step = std::max(1, int(std::lround(speeds[s.speed] * u / rate)));
    const auto white = c.code(grey(150)), none = c.code(grey(0)), red = c.code({170, 60, 20}), violet = c.code({90, 50, 200});
    auto keep = [&](canvas_t &&one) {
      out.sprites.push_back({one.w, one.h, std::move(one.px)});
      return int(out.sprites.size()) - 1;
    };
    out.sprites.push_back(beat(w, h, s, font));
    const auto still = beats(w, h, s);
    // Cuts off what lies outside.
    auto put = [w, h](std::vector<part_t> &all, part_t p) {
      const int left = std::max(0, -p.x), top = std::max(0, -p.y);
      p.x += left, p.from_x += left, p.w = std::min(p.w - left, w - p.x);
      p.y += top, p.from_y += top, p.h = std::min(p.h - top, h - p.y);
      if (p.w > 0 && p.h > 0) {
        all.push_back(p);
      }
    };

    switch (s.picture) {
      case motion:
        {
          const int high = int(180 * u), wide = int(460 * u), gap = int(44 * u), top = int(64 * u);
          for (int i = 0; i < 3; ++i) {
            canvas_t one(wide, high, c.hdr, font);
            // Two discs, one of them behind fine lines, as both show at once whether an edge is smeared or doubled.
            const double r = 70 * u, y = high / 2.0;
            one.each(0, 0, wide, high, [&](int x, int row) {
              const double a = std::hypot(x + 0.5 - r - 4 * u, row + 0.5 - y), b = std::hypot(x + 0.5 - 2.1 * r, row + 0.5 - y);
              return b < r ? (x / std::max(1, int(3 * u)) & 1 ? white : violet) : a < r ? red : none;
            });
            const double frames = rate / (1 << i);
            one.write(3.3 * r, y - 52 * u, 50 * u, number(std::round(frames)), white);
            one.write(3.3 * r, y + 8 * u, 26 * u, "a second", white);
            keep(std::move(one));
          }
          out.at = [=](uint64_t n) {
            auto all = still;
            for (int i = 0; i < 3; ++i) {
              const auto turn = n >> i << i;
              put(all, {i + 1, 0, 0, int(turn * step % (w + wide)) - wide, top + i * (high + gap), wide, high});
            }
            return all;
          };
          break;
        }
      case missed:
        {
          const int wide = int(900 * u), high = int(220 * u), top = int(120 * u), fields = 12, side = int(84 * u), gap = int(22 * u);
          // Little difference on a small area, so that nothing flickers hard.
          const auto low = c.code(grey(70)), more = c.code(grey(130));
          for (bool turned : {false, true}) {
            canvas_t one(wide, high, c.hdr, font);
            one.fill(0, 0, wide, high, turned ? more : low);
            const double size = 150 * u;
            one.write((wide - one.width_of("MISSED", size)) / 2, (high - size * 1.17) / 2, size, "MISSED", turned ? low : more);
            keep(std::move(one));
          }
          canvas_t lit(side, side, c.hdr, font);
          lit.fill(0, 0, side, side, white);
          keep(std::move(lit));
          const bool bar = !s.rate || s.rate >= 85;
          out.at = [=](uint64_t n) {
            auto all = still;
            if (bar) {
              put(all, {1 + int(n & 1), 0, 0, (w - wide) / 2, top, wide, high});
            }
            const int left = (w - fields * side - (fields - 1) * gap) / 2;
            put(all, {3, 0, 0, left + int(n % fields) * (side + gap), top + high + int(110 * u), side, side});
            return all;
          };
          break;
        }
      case detail:
        {
          const int wide = int(1740 * u), high = int(300 * u), left = (w - wide) / 2, top = int(56 * u), gap = int(40 * u), period = wide;
          canvas_t one(period + wide, high, c.hdr, font);
          // Always the same leaves, letters and lines, and as light as a game's picture is.
          uint32_t seed = 2463534242;
          auto any = [&](double most) {
            seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
            return seed / 4294967296.0 * most;
          };
          one.fill(0, 0, period, high, c.code({6, 14, 9}));
          for (int i = 0; i < 2600; ++i) {
            const double x = any(period), y = any(high), a = (3 + any(13)) * u, b = a * (0.15 + any(0.3)), way = any(3.14159), light = 4 + any(any(90));
            const auto leaf = c.code({light * (0.3 + any(0.7)), light, light * any(0.5)});
            const double co = std::cos(way), si = std::sin(way);
            for (int row = int(y - a); row <= y + a; ++row) {
              for (int at = int(x - a); at <= x + a; ++at) {
                const double p = (at - x) * co + (row - y) * si, q = (row - y) * co - (at - x) * si;
                if (row >= 0 && row < high && p * p / (a * a) + q * q / (b * b) < 1) {
                  one.px[size_t(row) * one.w + (at + period) % period] = leaf;
                }
              }
            }
          }
          double y = 24 * u;
          for (double size : {17.0, 22.0, 30.0, 42.0}) {
            const double x = 120 * u + size * 9 * u;
            one.fill(int(x - 10 * u), int(y), int(one.width_of("Read this while it moves. 0123456789", size * u) + 20 * u), int(size * 1.3 * u), none);
            one.write(x, y, size * u, "Read this while it moves. 0123456789", white);
            y += size * 1.75 * u;
          }
          const int field = int(190 * u);
          one.each(period - int(260 * u), int(40 * u), field, field, [&](int x, int row) {
            return x < field / 2 ? (x & 1 ? white : none) : ((x + row) & 1 ? white : none);
          });
          for (int row = 0; row < high; ++row) {
            auto line = one.px.begin() + size_t(row) * one.w;
            std::copy(line, line + wide, line + period);
          }
          keep(std::move(one));
          out.at = [=](uint64_t n) {
            auto all = still;
            put(all, {1, 0, 0, left, top, wide, high});
            put(all, {1, int(n * step % period), 0, left, top + high + gap, wide, high});
            return all;
          };
          break;
        }
      default:
        {
          const int side = int(300 * u);
          canvas_t lit(side, side, c.hdr, font);
          lit.fill(0, 0, side, side, c.code(grey(203)));
          keep(std::move(lit));
          out.at = lights(w, h, s);
        }
    }
    return out;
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
      case colour:
        {
          // Two colours that take turns from pixel to pixel, as bright as each other in what a video keeps of every pixel (Y'). Shown as they
          // are, the eye mixes their light. Where they share one colour, the codec has mixed their numbers, which is far darker. So on
          // the one mixture the letters can only be seen with full colour, and on the other only without it.
          using three_t = std::array<int, 3>;
          const three_t a = c.hdr ? three_t {562, 204, 307} : three_t {230, 60, 90}, b = c.hdr ? three_t {0, 422, 307} : three_t {0, 128, 90};
          three_t numbers, seen;
          for (int i = 0; i < 3; ++i) {
            numbers[i] = (a[i] + b[i]) / 2;
            seen[i] = c.hdr ? int(std::lround(pq((from_pq(a[i] / 1023.0) + from_pq(b[i] / 1023.0)) / 2) * 1023)) : int(std::lround(std::pow((std::pow(a[i] / 255.0, 2.2) + std::pow(b[i] / 255.0, 2.2)) / 2, 1 / 2.2) * 255));
          }
          auto raw = [&](const three_t &v) {
            return c.raw(v[0], v[1], v[2]);
          };
          const auto one = raw(a), other = raw(b);
          // Everything begins at even places, where the pairs that share a colour do.
          const int wide = int(390 * u) * 2, high = int(105 * u) * 2, gap = int(30 * u) * 2, left = (w / 2 - wide - gap / 2) / 2 * 2, top = (middle - high - gap / 2) / 2 * 2;
          const double size = 150 * u;
          for (int i = 0; i < 4; ++i) {
            const bool full = i % 2 == 0, down = i / 2;
            const std::string word = full ? "FULL" : "HALVED";
            c.each(left + (full ? 0 : wide + gap), top + (down ? high + gap : 0), wide, high, [&, letters = c.mask(wide, high, size, word)](int x, int y) {
              return !letters[size_t(y / 2 * 2) * wide + x / 2 * 2] ? raw(full ? numbers : seen) : (down ? y : x) & 1 ? other : one;
            });
          }
          label(w / 2.0, top - 42 * u, "side by side");
          label(w / 2.0, top + high + gap / 2 - 17 * u, "one above the other");
          break;
        }
      case edges:
        {
          const auto white = c.code(grey(150)), none = c.code(grey(0)), dim = c.code(grey(40));
          c.fill(0, 0, w, 1, white);
          c.fill(0, h - 1, w, 1, white);
          c.fill(0, 0, 1, h, white);
          c.fill(w - 1, 0, 1, h, white);
          const int radius = int(330 * u), rings = int(210 * u), y = int(h * 0.38), x = w / 2;
          c.each(x - radius - 2, y - radius - 2, 2 * radius + 4, 2 * radius + 4, [&](int px, int py) {
            const double dx = px - radius - 1.5, dy = py - radius - 1.5, far = std::hypot(dx, dy);
            if (far < rings) {  // finer towards the outside, down to two and a half pixels for a dark and a bright one
              return c.code(grey(75 + 75 * std::cos(3.14159265358979 * (dx * dx + dy * dy) / (2.5 * rings))));
            }
            return std::abs(far - radius) < std::max(1.0, u) ? white : none;
          });
          const int side = int(112 * u), space = int(20 * u);
          for (int i = 0; i < 4; ++i) {
            const int wide = i + 1, top = y - 2 * side - 3 * space / 2 - int(20 * u) + i * (side + space + int(14 * u));
            c.each(int(220 * u), top, side * 2, side, [&](int px, int) {
              return px / wide & 1 ? white : none;
            });
            c.each(w - int(220 * u) - side * 2, top, side * 2, side, [&](int, int py) {
              return py / wide & 1 ? white : none;
            });
            label(180 * u, top + side / 2 - 16 * u, std::to_string(wide));
            label(w - 180 * u, top + side / 2 - 16 * u, std::to_string(wide));
          }
          for (int from : {0, 1}) {  // the middle of each side
            c.fill(w / 2 - (from ? 0 : 1), from ? h - int(24 * u) : 1, 2 - w % 2, int(23 * u), dim);
            c.fill(from ? w - int(24 * u) : 1, h / 2 - (from ? 0 : 1), int(23 * u), 2 - h % 2, dim);
          }
          break;
        }
      case missed:
        {
          const int wide = int(900 * u), high = int(220 * u), top = int(120 * u), fields = 12, side = int(84 * u), gap = int(22 * u), edge = int(30 * u);
          if (!s.rate || s.rate >= 85) {
            c.fill((w - wide) / 2 - edge, top - edge, wide + 2 * edge, high + 2 * edge, c.code(grey(100)));
          }
          const int left = (w - fields * side - (fields - 1) * gap) / 2;
          for (int i = 0; i < fields; ++i) {
            c.fill(left + i * (side + gap), top + high + int(110 * u), side, side, c.code(grey(6)));
          }
          break;
        }
      case answer:
        {
          const int side = int(300 * u), edge = std::max(1, int(4 * u));
          c.fill((w - side) / 2 - edge, int(h * 0.38) - side / 2 - edge, side + 2 * edge, side + 2 * edge, c.code(grey(30)));
          c.fill((w - side) / 2, int(h * 0.38) - side / 2, side, side, c.code(grey(0)));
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
    y = c.paragraph(left, y + 58 * u, std::min(w - 2 * left, 1740 * u), 24 * u, explained(s), ink);
    auto screen = std::to_string(w) + " × " + std::to_string(h) + (s.hdr ? ", HDR10" : ", no HDR: turn it on in Steam’s Settings, Display, and open this again");
    if (s.hdr) {
      screen += s.said ? ". Games are told: up to " + std::to_string(s.said) + " nits" : ". Games aren’t told how bright the screen gets";
    }
    if (s.rate > 0) {
      screen += ". " + number(std::round(s.rate * 10) / 10) + " pictures a second";
    }
    const char *const turn = s.picture == brightest ? "      ▲ ▼  brightness" : has_speed(s.picture) ? "      ▲ ▼  speed" : s.picture == answer ? "      ▲ ▼  light" : "";
    c.write(left, h - 108 * u, 20 * u, screen, quiet);
    c.write(left, h - 70 * u, 20 * u, "◀ ▶  picture " + std::to_string(s.picture + 1) + " of " + std::to_string(count) + "      L1 R1  light, sharpness, motion" + turn + "      A  words on or off      B  leave", quiet);
  }
}  // namespace pictures
