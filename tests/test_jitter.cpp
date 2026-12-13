// Jitter buffer tests.

#include "check.h"
#include "jitter_buffer.h"

using dormick::JitterBuffer;
using R = JitterBuffer::Result;

static std::string p(int n) { return "paket" + std::to_string(n); }

TEST(waits_for_target_before_playing) {
  JitterBuffer jb(3);
  std::string out;
  jb.push(0, p(0));
  CHECK(jb.pop(out) == R::Empty);
  jb.push(1, p(1));
  CHECK(jb.pop(out) == R::Empty);
  jb.push(2, p(2));
  CHECK(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(0));
  CHECK(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(1));
  CHECK(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(2));
  CHECK(jb.pop(out) == R::Empty);
}

TEST(reorders_packets) {
  JitterBuffer jb(3);
  jb.push(2, p(2));
  jb.push(0, p(0));
  jb.push(1, p(1));
  std::string out;
  for (int i = 0; i < 3; i++) {
    REQUIRE(jb.pop(out) == R::Packet);
    CHECK_EQ(out, p(i));
  }
}

TEST(lost_packet_reports_lost) {
  JitterBuffer jb(2);
  jb.push(0, p(0));
  jb.push(2, p(2));  // 1 is lost
  jb.push(3, p(3));
  std::string out;
  CHECK(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(0));
  CHECK(jb.pop(out) == R::Lost);
  CHECK(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(2));
  CHECK_EQ(jb.stats().lost, 1u);
}

TEST(late_packet_dropped) {
  JitterBuffer jb(1);
  jb.push(0, p(0));
  std::string out;
  CHECK(jb.pop(out) == R::Packet);
  jb.push(2, p(2));
  CHECK(jb.pop(out) == R::Lost);    // 1 did not arrive
  CHECK(jb.pop(out) == R::Packet);  // 2
  jb.push(1, p(1));                 // 1 arrives too late
  CHECK_EQ(jb.stats().late, 1u);
  CHECK_EQ(jb.size(), 0u);
}

TEST(duplicate_ignored) {
  JitterBuffer jb(3);
  jb.push(5, p(5));
  jb.push(5, p(5));
  CHECK_EQ(jb.size(), 1u);
  CHECK_EQ(jb.stats().duplicate, 1u);
}

TEST(wraps_past_65535) {
  // seq is 16-bit: after 65535 comes 0. The order must stay correct.
  JitterBuffer jb(3);
  jb.push(65534, p(65534));
  jb.push(65535, p(65535));
  jb.push(0, p(0));
  jb.push(1, p(1));
  std::string out;
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(65534));
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(65535));
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(0));
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(1));
}

TEST(overfull_buffer_drops_oldest) {
  JitterBuffer jb(3, 10);
  for (int i = 0; i < 11; i++) jb.push(static_cast<uint16_t>(i), p(i));
  // 11 > 10: only the 3 newest stay (8, 9, 10).
  CHECK_EQ(jb.size(), 3u);
  CHECK_EQ(jb.stats().overflow, 8u);
  std::string out;
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(8));
}

TEST(empty_buffer_refills) {
  JitterBuffer jb(2);
  std::string out;
  jb.push(0, p(0));
  jb.push(1, p(1));
  CHECK(jb.pop(out) == R::Packet);
  CHECK(jb.pop(out) == R::Packet);
  CHECK(jb.pop(out) == R::Empty);  // the speaker paused
  CHECK(jb.buffering());
  jb.push(2, p(2));
  CHECK(jb.pop(out) == R::Empty);  // waits for 2 packets again
  jb.push(3, p(3));
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(2));
}

TEST(resumes_after_long_silence) {
  // The speaker talked, then was silent, then went on. Since the client increases seq
  // only for packets it sends, there is no "gap" and nothing is counted as lost.
  JitterBuffer jb(2);
  std::string out;
  for (int i = 0; i < 4; i++) jb.push(static_cast<uint16_t>(i), p(i));
  for (int i = 0; i < 4; i++) CHECK(jb.pop(out) == R::Packet);
  for (int i = 0; i < 50; i++) CHECK(jb.pop(out) == R::Empty);
  jb.push(4, p(4));
  jb.push(5, p(5));
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(4));
  CHECK_EQ(jb.stats().lost, 0u);
}

TEST(large_gap_skipped) {
  // If the gap is larger than the buffer capacity, we do not return hundreds of "Lost" results.
  JitterBuffer jb(1, 10);
  std::string out;
  jb.push(0, p(0));
  CHECK(jb.pop(out) == R::Packet);
  jb.push(500, p(500));
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(500));
}

int main() { return testing::runAllTests(); }
