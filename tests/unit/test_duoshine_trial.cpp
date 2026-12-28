/**
 * @file tests/unit/test_duoshine_trial.cpp
 * @brief The limits of DuoShine's network test and test clips.
 */
#include "../tests_common.h"

#include <filesystem>
#include <fstream>
#include <src/duoshine_clip.h>
#include <src/duoshine_trial.h>
#include <vector>

using namespace std::literals;

namespace {
  duoshine::trial::step_t step(int kilobits, int fps = 120, int milliseconds = 1000, int protection = 0) {
    return {1, kilobits, fps, milliseconds, false, protection};
  }

  duoshine::clip::wish_t clip(int kilobits = 100'000, int fps = 120, int frames = 32) {
    return {1, 1920, 1080, fps, kilobits, 8, false, false, frames};
  }
}  // namespace

TEST(DuoShineTrial, TakesAStepUpToItsLimits) {
  using duoshine::trial::wrong_with;
  EXPECT_EQ(wrong_with(step(duoshine::trial::MOST_KILOBITS, 120, 15'000, 100)), "");
  EXPECT_NE(wrong_with(step(duoshine::trial::MOST_KILOBITS + 1)), "");
  EXPECT_NE(wrong_with(step(0)), "");
  EXPECT_NE(wrong_with(step(1000, 120, 15'001)), "");
  EXPECT_NE(wrong_with(step(1000, 120, 0)), "");
  EXPECT_NE(wrong_with(step(1000, 9)), "");
  EXPECT_NE(wrong_with(step(1000, 481)), "");
  EXPECT_NE(wrong_with(step(1000, 120, 1000, 101)), "");
  EXPECT_NE(wrong_with(step(1000, 120, 1000, -1)), "");
}

TEST(DuoShineTrial, MakesBurstsOfTheBitrateAskedFor) {
  using duoshine::trial::packets_per_burst;
  // 100 Mbps at 100 bursts a second is 125000 bytes in each
  EXPECT_EQ(packets_per_burst(step(100'000, 100)), 89);
  EXPECT_EQ(packets_per_burst(step(100'000, 100, 1000, 20)), 107);
  EXPECT_EQ(packets_per_burst(step(1, 480)), 1);
  // The most there can be still has its index in 16 bits
  EXPECT_LT(packets_per_burst(step(duoshine::trial::MOST_KILOBITS, 10, 1000, 100)), 65536);
}

TEST(DuoShineTrial, KnowsAHelloOfItsOwnTestOnly) {
  using duoshine::trial::is_hello;
  const auto token = "0123456789abcdef0123456789abcdef"s;
  const auto hello = "DUOH\1\0\0\0"s + token + "8 bytes!";
  ASSERT_EQ(hello.size(), duoshine::trial::HELLO_BYTES);
  EXPECT_TRUE(is_hello(hello, token));
  EXPECT_FALSE(is_hello(hello, "0123456789abcdef0123456789abcdee"));
  EXPECT_FALSE(is_hello(hello.substr(0, 47), token));
  EXPECT_FALSE(is_hello(hello + "x", token));
  EXPECT_FALSE(is_hello("DUOX" + hello.substr(4), token));
  EXPECT_FALSE(is_hello("", token));
}

TEST(DuoShineTrial, TellsTheSpeedOfACardOfItsOwnOnly) {
  const auto root = std::filesystem::temp_directory_path() / "duoshine-test-net";
  std::filesystem::remove_all(root);
  auto make = [&](const char *name, bool card, const char *speed) {
    std::filesystem::create_directories(root / name);
    if (card) {
      std::filesystem::create_directories(root / name / "device");
    }
    std::ofstream {root / name / "speed"} << speed << '\n';
  };
  make("enp5s0", true, "2500");
  make("unplugged", true, "-1");
  make("bond0", false, "2000");  // as a bridge or a VPN, it has no device
  using duoshine::trial::link_mbps;
  EXPECT_EQ(link_mbps(root, "enp5s0"), 2500);
  EXPECT_EQ(link_mbps(root, "unplugged"), std::nullopt);
  EXPECT_EQ(link_mbps(root, "bond0"), std::nullopt);
  EXPECT_EQ(link_mbps(root, "missing"), std::nullopt);
  EXPECT_EQ(link_mbps(root, ""), std::nullopt);
  std::filesystem::remove_all(root);
}

TEST(DuoShineClip, TakesAWishUpToItsLimits) {
  using duoshine::clip::wrong_with;
  EXPECT_EQ(wrong_with(clip()), "");
  EXPECT_EQ(wrong_with(clip(2'400'000, 60, 32)), "");
  EXPECT_NE(wrong_with(clip(2'400'001)), "");
  EXPECT_NE(wrong_with(clip(499)), "");
  EXPECT_NE(wrong_with(clip(100'000, 120, 7)), "");
  EXPECT_NE(wrong_with(clip(100'000, 120, 65)), "");
  EXPECT_NE(wrong_with(clip(2'400'000, 60, 64)), "");  // 320 MB
  EXPECT_NE(wrong_with(clip(100'000, 9)), "");
  auto wish = clip();
  wish.width = 8193;
  EXPECT_NE(wrong_with(wish), "");
  wish = clip();
  wish.bits = 12;
  EXPECT_NE(wrong_with(wish), "");
  wish = clip();
  wish.format = duoshine::clip::format_of("vp9");
  EXPECT_NE(wrong_with(wish), "");
}

TEST(DuoShineClip, DrawsAMovingSceneThatIsDimForHdr) {
  constexpr int width = 640;
  constexpr int height = 360;
  std::vector<std::uint8_t> first(width * height * 4);
  auto second = first;
  duoshine::clip::draw(first.data(), width, height, width * 4, 0, false);
  duoshine::clip::draw(second.data(), width, height, width * 4, 1, false);
  EXPECT_NE(first, second);

  duoshine::clip::draw(first.data(), width, height, width * 4, 3, true);
  int brightest = 0;
  for (std::size_t i = 0; i < first.size(); i += 4) {
    brightest = std::max({brightest, (int) first[i], (int) first[i + 1], (int) first[i + 2]});
  }
  EXPECT_LE(brightest, 148);
}
