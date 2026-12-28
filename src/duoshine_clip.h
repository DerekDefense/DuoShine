/**
 * @file src/duoshine_clip.h
 * @brief DuoShine: a short piece of video, encoded as for a stream, for a device to find out how fast it decodes.
 *
 * No screen of the PC takes part: the picture is made in code and encoded from memory, with the encoder that streams use. A stream
 * that starts meanwhile wins, and the clip is dropped.
 */
#pragma once

// standard includes
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace duoshine::clip {
  /// All frames of a clip together.
  constexpr std::size_t MOST_BYTES = 200'000'000;
  /// After this a clip is given up.
  constexpr std::chrono::seconds TIME_LIMIT {20};

  /// What is asked for.
  struct wish_t {
    int format;  ///< as in video::config_t, -1 if it isn't one
    int width;
    int height;
    int fps;
    int kilobits;  ///< what the encoder is given: the picture alone
    int bits;
    bool full_colour;
    bool hdr;
    int frames;
  };

  /// The format of a codec by its name, -1 for any other word.
  int format_of(std::string_view name);

  /// Why it can't be asked for, or nothing.
  std::string wrong_with(const wish_t &wish);

  /**
   * @brief Draws one picture of the scene that clips show: hard to encode, and moving.
   * @param pixels BGRA, `height` rows of `stride` bytes.
   * @param number Which picture, from 0.
   * @param hdr The values are PQ: no brighter than ordinary white.
   */
  void draw(std::uint8_t *pixels, int width, int height, std::size_t stride, int number, bool hdr);

  /**
   * @brief Makes a clip on another thread.
   * @param answer Called once, with the clip, or with JSON that says why there is none.
   */
  void make(const wish_t &wish, std::function<void(const std::string &type, const std::string &body)> answer);

  /// A stream starts: a clip being made is dropped.
  void make_way();

  /// DuoShine stops: waits a little for a clip to be dropped.
  void end_all();
}  // namespace duoshine::clip
