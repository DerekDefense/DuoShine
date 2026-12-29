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

TEST(DuoShineEncoder, RequestsTheFirstKeyframeAgainWithoutFloodingTheEncoder) {
  using namespace std::chrono_literals;
  using opening = duoshine::first_picture_t;
  const auto start = opening::clock::time_point {} + 10s;
  opening first {start};
  EXPECT_TRUE(first.ask(start));
  EXPECT_FALSE(first.ask(start + 1ms));
  EXPECT_FALSE(first.ask(start + 249ms));
  EXPECT_TRUE(first.ask(start + 250ms));
  EXPECT_FALSE(first.expired(start + 999ms));
  EXPECT_TRUE(first.expired(start + 1s));

  // A new choice starts its own wait even if the previous one just asked.
  opening next {start + 251ms};
  EXPECT_TRUE(next.ask(start + 251ms));
  EXPECT_FALSE(next.expired(start + 1s));
}

TEST(DuoShineEncoder, RetunesPyroWaveInBothDirections) {
  const auto high = wish_of(800'000, 20, pyrowave::VIDEO_FORMAT);
  const auto low = wish_of(200'000, 20, pyrowave::VIDEO_FORMAT);
  EXPECT_EQ(renewal(high, low), renewal_e::retune);
  EXPECT_EQ(renewal(low, high), renewal_e::retune);
  EXPECT_EQ(renewal(high, wish_of(800'000, 5, pyrowave::VIDEO_FORMAT)), renewal_e::retune);
  EXPECT_EQ(renewal(high, high), renewal_e::keep);
  // A new limit alone can't change the size, frame rate or codec.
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

TEST(DuoShinePace, OnlyThreeNamedFramesCanRunFaster) {
  using namespace std::chrono_literals;
  duoshine::dispersion_t test;
  const auto now = duoshine::dispersion_t::clock::time_point {} + 10s;
  ASSERT_FALSE(test.frame(100, now));
  const auto sample = test.schedule(100'000, 100'000, true, 120, now);
  ASSERT_TRUE(sample);
  EXPECT_EQ(sample->first, 106U);
  EXPECT_EQ(sample->normal_mbps, 300);
  EXPECT_EQ(sample->faster_mbps, 375);
  EXPECT_EQ(sample->kilobits, 100'000);
  for (std::uint32_t frame = 101; frame <= 130; ++frame) {
    EXPECT_EQ(test.frame(frame, now + (frame - 100) * 8ms), frame == 106 || frame == 109 || frame == 112);
  }
}

TEST(DuoShinePace, RequiresFreshFramesAndAnExactWirelessTarget) {
  using namespace std::chrono_literals;
  duoshine::dispersion_t test;
  const auto now = duoshine::dispersion_t::clock::time_point {} + 10s;
  EXPECT_FALSE(test.schedule(200'000, 200'000, true, 60, now));
  EXPECT_FALSE(test.frame(1, now));
  EXPECT_FALSE(test.schedule(200'000, 200'000, false, 60, now));
  EXPECT_FALSE(test.schedule(200'000, 180'000, true, 60, now));
  EXPECT_FALSE(test.schedule(4'000'000, 4'000'000, true, 60, now));
  EXPECT_FALSE(test.schedule(200'000, 200'000, true, 60, now + 251ms));
  EXPECT_FALSE(test.frame(0xfffffff8U, now + 300ms));
  EXPECT_FALSE(test.schedule(200'000, 200'000, true, 60, now + 300ms));
}

TEST(DuoShinePace, NoCatchUpOrEarlyRetryAfterAChangeOrStall) {
  using namespace std::chrono_literals;
  duoshine::dispersion_t test;
  const auto now = duoshine::dispersion_t::clock::time_point {} + 10s;
  EXPECT_FALSE(test.frame(20, now));
  const auto sample = test.schedule(200'000, 200'000, true, 60, now);
  ASSERT_TRUE(sample);
  EXPECT_EQ(sample->first, 24U);
  EXPECT_EQ(sample->normal_mbps, 400);
  EXPECT_EQ(sample->faster_mbps, 500);
  EXPECT_FALSE(test.frame(25, now + 80ms));  // 24 never came
  EXPECT_TRUE(test.frame(27, now + 120ms));
  test.cancel();
  EXPECT_FALSE(test.frame(30, now + 165ms));
  EXPECT_FALSE(test.frame(142, now + 1999ms));
  EXPECT_FALSE(test.schedule(150'000, 150'000, true, 60, now + 1999ms));
  ASSERT_TRUE(test.schedule(150'000, 150'000, true, 60, now + 2s));
  EXPECT_FALSE(test.frame(146, now + 3s));
}

TEST(DuoShinePace, NeverGetsMoreThanOneBatchAhead) {
  using namespace std::chrono_literals;
  using duoshine::batch_delay;
  EXPECT_EQ(batch_delay(0, 25, 25, true), 0ns);
  EXPECT_EQ(batch_delay(25, 25, 25, false), 1ms);
  EXPECT_EQ(batch_delay(25, 25, 25, true), 800us);
  EXPECT_EQ(batch_delay(50, 25, 25, true), 1600us);
  // A faster link can have several batches per millisecond.
  auto previous = 0ns;
  for (std::size_t sent = 46; sent < 4000; sent += 46) {
    const auto regular = batch_delay(sent, 91, 46, false);
    const auto sample = batch_delay(sent, 91, 46, true);
    EXPECT_EQ(regular, 1'000'000ns * sent / 91);
    EXPECT_LT(previous, sample);
    EXPECT_LT(sample, regular);
    EXPECT_LE(regular - sample, batch_delay(46, 91, 46, false));
    previous = sample;
  }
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
