/**
 * @file tests/unit/test_stream.cpp
 * @brief Test src/stream.*
 */

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// local includes
#include <src/network.h>

namespace stream {
  std::vector<uint8_t> concat_and_insert(uint64_t insert_size, uint64_t slice_size, const std::string_view &data1, const std::string_view &data2);
  std::optional<std::pair<std::uint16_t, std::string_view>> parse_control_packet(const ENetPacket &packet);
}  // namespace stream

#include "../tests_common.h"

TEST(ConcatAndInsertTests, ConcatNoInsertionTest) {
  char b1[] = {'a', 'b'};
  char b2[] = {'c', 'd', 'e'};
  auto res = stream::concat_and_insert(0, 2, std::string_view {b1, sizeof(b1)}, std::string_view {b2, sizeof(b2)});
  auto expected = std::vector<uint8_t> {'a', 'b', 'c', 'd', 'e'};
  ASSERT_EQ(res, expected);
}

TEST(ConcatAndInsertTests, ConcatLargeStrideTest) {
  char b1[] = {'a', 'b'};
  char b2[] = {'c', 'd', 'e'};
  auto res = stream::concat_and_insert(1, sizeof(b1) + sizeof(b2) + 1, std::string_view {b1, sizeof(b1)}, std::string_view {b2, sizeof(b2)});
  auto expected = std::vector<uint8_t> {0, 'a', 'b', 'c', 'd', 'e'};
  ASSERT_EQ(res, expected);
}

TEST(ConcatAndInsertTests, ConcatSmallStrideTest) {
  char b1[] = {'a', 'b'};
  char b2[] = {'c', 'd', 'e'};
  auto res = stream::concat_and_insert(1, 1, std::string_view {b1, sizeof(b1)}, std::string_view {b2, sizeof(b2)});
  auto expected = std::vector<uint8_t> {0, 'a', 0, 'b', 0, 'c', 0, 'd', 0, 'e'};
  ASSERT_EQ(res, expected);
}

TEST(ControlPacketTests, RejectsZeroLengthPacket) {
  net::packet_t packet {enet_packet_create(nullptr, 0, 0)};

  ASSERT_NE(packet, nullptr);
  EXPECT_EQ(packet->data, nullptr);
  EXPECT_EQ(stream::parse_control_packet(*packet), std::nullopt);
}

TEST(ControlPacketTests, RejectsOneBytePacket) {
  const std::uint8_t data {0x06};
  net::packet_t packet {enet_packet_create(&data, sizeof(data), 0)};

  ASSERT_NE(packet, nullptr);
  EXPECT_EQ(stream::parse_control_packet(*packet), std::nullopt);
}

TEST(ControlPacketTests, AcceptsTypeWithoutPayload) {
  const std::array<std::uint8_t, 2> data {0x06, 0x02};
  net::packet_t packet {enet_packet_create(data.data(), data.size(), 0)};

  ASSERT_NE(packet, nullptr);
  auto message = stream::parse_control_packet(*packet);
  ASSERT_TRUE(message);
  EXPECT_EQ(message->first, 0x0206);
  EXPECT_TRUE(message->second.empty());
}

TEST(ControlPacketTests, AcceptsTypeAndPayload) {
  const std::array<std::uint8_t, 5> data {0x06, 0x02, 'a', 'b', 'c'};
  net::packet_t packet {enet_packet_create(data.data(), data.size(), 0)};

  ASSERT_NE(packet, nullptr);
  auto message = stream::parse_control_packet(*packet);
  ASSERT_TRUE(message);
  EXPECT_EQ(message->first, 0x0206);
  EXPECT_EQ(message->second, "abc");
}

// duoshine: messages from a device that is already in a game must not be read beyond their end
namespace stream {
  bool control_message_fits(std::uint16_t type, std::string_view payload);
}

TEST(ControlPacketTests, ChecksWhatTheHandlersRead) {
  using namespace std::literals;
  const std::string plenty(64, '\0');
  const std::string_view all {plenty};

  // Loss statistics and lost frames: fixed parts
  EXPECT_FALSE(stream::control_message_fits(0x0201, all.substr(0, 15)));
  EXPECT_TRUE(stream::control_message_fits(0x0201, all.substr(0, 16)));
  EXPECT_FALSE(stream::control_message_fits(0x0301, all.substr(0, 15)));
  EXPECT_TRUE(stream::control_message_fits(0x0301, all.substr(0, 24)));

  // Input of the old protocol says its own length, big-endian
  EXPECT_FALSE(stream::control_message_fits(0x0206, "\0\0\0"sv));
  EXPECT_TRUE(stream::control_message_fits(0x0206, "\0\0\0\2ab"sv));
  EXPECT_FALSE(stream::control_message_fits(0x0206, "\0\0\0\3ab"sv));
  EXPECT_FALSE(stream::control_message_fits(0x0206, "\xff\xff\xff\xffxx"sv));

  // Encrypted messages too, little-endian, counted from the sequence number on
  EXPECT_FALSE(stream::control_message_fits(0x0001, "\0\0"sv));
  EXPECT_TRUE(stream::control_message_fits(0x0001, "\6\0\1\0\0\0ab"sv));
  EXPECT_FALSE(stream::control_message_fits(0x0001, "\7\0\1\0\0\0ab"sv));
  EXPECT_FALSE(stream::control_message_fits(0x0001, "\xff\xff\1\0\0\0ab"sv));

  // The rest have nothing to read
  EXPECT_TRUE(stream::control_message_fits(0x0200, ""sv));
}
