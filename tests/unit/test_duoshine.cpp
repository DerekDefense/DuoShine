/**
 * @file tests/unit/test_duoshine.cpp
 * @brief What DuoShine decides about a stream that is running.
 */
#include "../tests_common.h"

#include <src/duoshine.h>
#include <src/pyrowave_encode.h>

namespace {
  constexpr auto HEVC = 1;

  video::config_t wish_of(int kilobits, int protection = 20, int format = HEVC) {
    video::config_t config {};
    config.width = 2420;
    config.height = 1668;
    config.framerate = 120;
    config.videoFormat = format;
    config.bitrate = duoshine::picture_kilobits(kilobits, protection, 2, false);
    return config;
  }

  using duoshine::renewal;
  using duoshine::renewal_e;
}  // namespace

TEST(DuoShineEncoder, StaysWhenOnlyTheProtectionGoesDownAndBack) {
  auto running = wish_of(200'000, 20);
  EXPECT_EQ(renewal(running, wish_of(200'000, 5)), renewal_e::keep);
  EXPECT_EQ(renewal(running, wish_of(200'000, 20)), renewal_e::keep);
}

TEST(DuoShineEncoder, MakesWayWhenItWouldMakeMoreThanNowAllowed) {
  EXPECT_EQ(renewal(wish_of(200'000, 5), wish_of(200'000, 20)), renewal_e::when_quiet);
  EXPECT_EQ(renewal(wish_of(200'000), wish_of(199'000)), renewal_e::when_quiet);
}

TEST(DuoShineEncoder, MakesWayWhenItWouldMakeMuchLessThanNowAllowed) {
  EXPECT_EQ(renewal(wish_of(200'000), wish_of(300'000)), renewal_e::when_quiet);
  auto running = wish_of(100'000);
  auto wanted = running;
  running.bitrate = 8000;
  wanted.bitrate = 10'000;
  EXPECT_EQ(renewal(running, wanted), renewal_e::keep);
  wanted.bitrate = 10'001;
  EXPECT_EQ(renewal(running, wanted), renewal_e::when_quiet);
}

TEST(DuoShineEncoder, IsMadeAtOnceForAnythingElse) {
  const auto running = wish_of(200'000);
  for (auto change : {&video::config_t::width, &video::config_t::height, &video::config_t::framerate, &video::config_t::videoFormat, &video::config_t::dynamicRange, &video::config_t::chromaSamplingType, &video::config_t::encoderCscMode}) {
    auto wanted = running;
    wanted.*change += 1;
    EXPECT_EQ(renewal(running, wanted), renewal_e::now);
  }
  auto hdr = running;
  hdr.wantsHdr = true;
  EXPECT_EQ(renewal(running, hdr), renewal_e::now);
}

TEST(DuoShineEncoder, IsMadeAtOnceForPyroWave) {
  auto running = wish_of(800'000, 20, pyrowave::VIDEO_FORMAT);
  EXPECT_EQ(renewal(running, wish_of(800'000, 5, pyrowave::VIDEO_FORMAT)), renewal_e::now);
  EXPECT_EQ(renewal(running, running), renewal_e::keep);
}

TEST(DuoShinePace, IsAsSunshineByCableOrUnsaid) {
  EXPECT_EQ(duoshine::pace(20'000, false), 800'000'000);
  EXPECT_EQ(duoshine::pace(800'000, false), 1'000'000'000);
}

TEST(DuoShinePace, IsSlowerByRadio) {
  EXPECT_EQ(duoshine::pace(20'000, true), 300'000'000);
  EXPECT_EQ(duoshine::pace(200'000, true), 400'000'000);
  EXPECT_EQ(duoshine::pace(600'000, true), 800'000'000);  // never faster than by cable
}
