/**
 * @file tests/unit/test_duoshine.cpp
 * @brief What DuoShine decides about a stream that is running.
 */
#include "../tests_common.h"

#include <src/duoshine.h>
#include <src/duoshine_screen.h>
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

TEST(DuoShineEncoder, IsAskedForItsFirstPictureAgainAndGivenUpAfterASecond) {
  using namespace std::chrono_literals;
  const auto start = duoshine::first_picture_t::clock::time_point {} + 10s;
  duoshine::first_picture_t first {start};
  EXPECT_TRUE(first.ask(start));
  EXPECT_FALSE(first.ask(start + 249ms));
  EXPECT_TRUE(first.ask(start + 250ms));
  EXPECT_FALSE(first.ask(start + 251ms));
  EXPECT_FALSE(first.is_overdue(start + 999ms));
  EXPECT_TRUE(first.is_overdue(start + 1s));
}

TEST(DuoShineEncoder, StaysWithAnotherLimitForPyroWave) {
  const auto high = wish_of(800'000, 20, pyrowave::VIDEO_FORMAT);
  const auto low = wish_of(200'000, 20, pyrowave::VIDEO_FORMAT);
  EXPECT_EQ(renewal(high, low), renewal_e::retune);
  EXPECT_EQ(renewal(low, high), renewal_e::retune);
  EXPECT_EQ(renewal(high, wish_of(800'000, 5, pyrowave::VIDEO_FORMAT)), renewal_e::retune);
  EXPECT_EQ(renewal(high, high), renewal_e::keep);
  // Anything beside the bitrate still takes a new one
  auto resized = low;
  resized.width += 2;
  EXPECT_EQ(renewal(high, resized), renewal_e::now);
  auto slower = low;
  slower.framerate = 60;
  EXPECT_EQ(renewal(high, slower), renewal_e::now);
  EXPECT_EQ(renewal(high, wish_of(200'000)), renewal_e::now);
  EXPECT_EQ(renewal(wish_of(200'000), high), renewal_e::now);
}

TEST(DuoShineEncoder, PyroWaveUsesThePictureShareOfTheBitrate) {
  // With 20% protection, stereo sound and overhead, 200 Mbps leaves 159,308 Kbps for the picture.
  auto config = wish_of(200'000, 20, pyrowave::VIDEO_FORMAT);
  EXPECT_EQ(pyrowave::frame_limit(config), 165'945U);
  config.framerate = 60;
  EXPECT_EQ(pyrowave::frame_limit(config), 331'891U);
}

TEST(DuoShineEncoder, PyroWaveKeepsItsFrameBoundsAcrossRateChanges) {
  auto config = wish_of(500, 20, pyrowave::VIDEO_FORMAT);
  config.framerate = 30;
  config.largestFrame = (int) duoshine::largest_frame(1392);
  EXPECT_EQ(pyrowave::frame_limit(config), 16'384U);
  config.bitrate = 2'400'000;
  EXPECT_EQ(pyrowave::frame_limit(config), duoshine::largest_frame(1392));
  config.bitrate = 120'000;
  EXPECT_EQ(pyrowave::frame_limit(config), 500'000U);
  config.largestFrame = 0;
  config.bitrate = 2'400'000;
  EXPECT_EQ(pyrowave::frame_limit(config), 10'000'000U);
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

namespace {
  constexpr std::size_t PACKET = 1408;
}  // namespace

TEST(DuoShineProtection, StaysWhereAFrameLeavesRoomForIt) {
  EXPECT_EQ(duoshine::protection_that_fits(700 * PACKET, PACKET, 20, 0), 20);
  EXPECT_EQ(duoshine::protection_that_fits(PACKET, PACKET, 20, 2), 20);
  EXPECT_EQ(duoshine::protection_that_fits(700 * PACKET, PACKET, 0, 0), 0);
}

TEST(DuoShineProtection, IsAsMuchAsStillFitsForALargeFrame) {
  EXPECT_EQ(duoshine::protection_that_fits(900 * PACKET, PACKET, 20, 0), 13);  // 225 and 30 packets in each block
  EXPECT_EQ(duoshine::protection_that_fits(1100 * PACKET, PACKET, 20, 0), 0);
}

TEST(DuoShineProtection, NeverMakesABlockOfMoreThan255Packets) {
  for (std::size_t packets = 1; packets <= 1100; packets++) {
    for (auto bytes : {packets * PACKET - 1, packets * PACKET, packets * PACKET + 3}) {
      for (int wanted : {1, 5, 13, 20, 50, 100}) {
        const std::size_t percent = duoshine::protection_that_fits(bytes, PACKET, wanted, 2);
        ASSERT_LE(percent, (std::size_t) wanted);
        if (!percent) {
          continue;
        }
        // As videoBroadcastThread() cuts it
        const auto most_data = 255 * 100 / (100 + percent);
        const auto blocks = (bytes + most_data * PACKET - 1) / (most_data * PACKET);
        ASSERT_LE(blocks, (std::size_t) duoshine::MOST_BLOCKS) << bytes << ' ' << wanted;
        const auto aligned = (bytes / blocks + PACKET - 1) / PACKET * PACKET;
        for (std::size_t block = 0; block < blocks; block++) {
          const auto size = block + 1 == blocks ? bytes - block * aligned : aligned;
          const auto data = (size + PACKET - 1) / PACKET;
          ASSERT_LE(data + std::max<std::size_t>((data * percent + 99) / 100, 2), 255) << bytes << ' ' << wanted;
        }
      }
    }
  }
}

TEST(DuoShineLargestFrame, StaysBelowWhatFourBlocksCarry) {
  for (int packet_size : {1024, 1392}) {
    const auto largest = duoshine::largest_frame(packet_size);
    EXPECT_LT((largest + 8 + 8) / (packet_size - 16) + 1, duoshine::MOST_BLOCKS * 1023);
  }
  // 2400 Mbps at 60 frames a second fits
  EXPECT_GE(duoshine::largest_frame(1392), 2'400'000'000ULL / 8 / 60);
}

TEST(DuoShineScreen, IsKeptAMinuteForADeviceThatWasLost) {
  using namespace std::chrono_literals;
  for (bool says_leaving : {false, true}) {
    for (bool left : {false, true}) {
      EXPECT_EQ(duoshine::screen::kept_for(true, says_leaving, left), 60s);
    }
  }
}

TEST(DuoShineScreen, IsGivenBackAtOnceToADeviceThatLeft) {
  using namespace std::chrono_literals;
  EXPECT_EQ(duoshine::screen::kept_for(false, false, false), 2s);
  EXPECT_EQ(duoshine::screen::kept_for(false, false, true), 2s);
  EXPECT_EQ(duoshine::screen::kept_for(false, true, true), 2s);
}

TEST(DuoShineScreen, WaitsForADeviceThatOnlyStartsOver) {
  using namespace std::chrono_literals;
  EXPECT_EQ(duoshine::screen::kept_for(false, true, false), 20s);
}

TEST(DuoShineTook, SaysHowLongPicturesTook) {
  using namespace std::chrono_literals;
  duoshine::took_t took;
  EXPECT_EQ(took.words(), "0 pictures, 0.0 ms each, 0.0 at most, 0 too slow");
  took.add(2ms, 8.3);
  took.add(3ms, 8.3);
  took.add(10ms, 8.3);
  EXPECT_EQ(took.words(), "3 pictures, 5.0 ms each, 10.0 at most, 1 too slow");
}
