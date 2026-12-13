// Tests for encoding and decoding messages.

#include <random>

#include "check.h"
#include "protocol.h"

using namespace dormick::proto;

TEST(hello_round_trip) {
  Hello in{kVersion, "Mirza"};
  std::string bytes = encode(in);
  // [type][version][name length][name]
  CHECK_EQ(bytes.size(), 1u + 1u + 1u + 5u);
  CHECK_EQ(static_cast<int>(static_cast<uint8_t>(bytes[0])), 0x01);
  Hello out;
  REQUIRE(decode(bytes, out));
  CHECK_EQ(out.name, "Mirza");
  CHECK_EQ(static_cast<int>(out.version), static_cast<int>(kVersion));
}

TEST(big_endian_numbers) {
  std::string b = encode(Ping{0x01020304, 0x0A0B});
  REQUIRE(b.size() == 7);
  CHECK_EQ(static_cast<int>(static_cast<uint8_t>(b[1])), 1);
  CHECK_EQ(static_cast<int>(static_cast<uint8_t>(b[2])), 2);
  CHECK_EQ(static_cast<int>(static_cast<uint8_t>(b[3])), 3);
  CHECK_EQ(static_cast<int>(static_cast<uint8_t>(b[4])), 4);
  Ping p;
  REQUIRE(decode(b, p));
  CHECK_EQ(p.token, 0x01020304u);
  CHECK_EQ(static_cast<int>(static_cast<uint8_t>(b[5])), 0x0A);
  CHECK_EQ(static_cast<int>(static_cast<uint8_t>(b[6])), 0x0B);
  CHECK_EQ(p.lastRttMs, 0x0A0B);
}

TEST(pings_of_all_users) {
  Pings in;
  in.entries = {{1, 23}, {7, kNoPing}, {65535, 0}};
  std::string b = encode(in);
  CHECK_EQ(b.size(), 1u + 2u + 3u * 4u);
  Pings out;
  REQUIRE(decode(b, out));
  REQUIRE(out.entries.size() == 3);
  CHECK_EQ(out.entries[0].userId, 1);
  CHECK_EQ(out.entries[0].ms, 23);
  CHECK_EQ(out.entries[1].ms, kNoPing);
  CHECK_EQ(out.entries[2].userId, 65535);
  // An empty list is valid; a truncated one is not.
  REQUIRE(decode(encode(Pings{}), out));
  CHECK(out.entries.empty());
  for (std::size_t n = 0; n < b.size(); n++) CHECK(!decode(b.substr(0, n), out));
  // A new client without a measured ping sends kNoPing.
  Ping p;
  REQUIRE(decode(encode(Ping{5}), p));
  CHECK_EQ(p.lastRttMs, kNoPing);
}

TEST(audio_round_trip) {
  Audio in{65535, std::string("\x00\x01\xff\x7f", 4)};
  std::string b = encode(in);
  Audio out;
  REQUIRE(decode(b, out));
  CHECK_EQ(out.seq, 65535);
  CHECK(out.opus == in.opus);

  AudioOut ao{42, 7, std::string(100, 'x')};
  AudioOut ao2;
  REQUIRE(decode(encode(ao), ao2));
  CHECK_EQ(ao2.sender, 42);
  CHECK_EQ(ao2.seq, 7);
  CHECK_EQ(ao2.opus.size(), 100u);
}

TEST(audio_without_data_rejected) {
  Audio a;
  CHECK(!decode(encode(Audio{1, ""}), a));
  CHECK(!decode(encode(Audio{1, std::string(kMaxOpusFrame + 1, 'a')}), a));
}

TEST(state_round_trip) {
  State st;
  ChannelInfo c1;
  c1.id = 1;
  c1.name = "General chat";
  c1.maxUsers = 20;
  c1.users = {{1, 0, "Ana"}, {2, kFlagMicMuted, "Đorđe"}};
  ChannelInfo c2;
  c2.id = 9;
  c2.name = "Secret";
  c2.hasPassword = true;
  c2.maxUsers = 2;
  st.channels = {c1, c2};
  st.lobby = {{3, kFlagDeafened, "Čedo"}};

  State out;
  REQUIRE(decode(encode(st), out));
  REQUIRE(out.channels.size() == 2);
  CHECK_EQ(out.channels[0].name, "General chat");
  CHECK_EQ(out.channels[0].users.size(), 2u);
  CHECK_EQ(out.channels[0].users[1].name, "Đorđe");
  CHECK_EQ(static_cast<int>(out.channels[0].users[1].flags), static_cast<int>(kFlagMicMuted));
  CHECK(out.channels[1].hasPassword);
  CHECK_EQ(static_cast<int>(out.channels[1].maxUsers), 2);
  REQUIRE(out.lobby.size() == 1);
  CHECK_EQ(out.lobby[0].name, "Čedo");
  CHECK_EQ(out.lobby[0].id, 3);
}

TEST(all_other_messages) {
  Join j;
  REQUIRE(decode(encode(Join{5, "secret"}), j));
  CHECK_EQ(static_cast<int>(j.channelId), 5);
  CHECK_EQ(j.password, "secret");

  Chat c;
  std::string longText(kMaxChat, 'a');
  REQUIRE(decode(encode(Chat{longText}), c));
  CHECK_EQ(c.text.size(), kMaxChat);

  Status s;
  REQUIRE(decode(encode(Status{3}), s));
  CHECK_EQ(static_cast<int>(s.flags), 3);

  Welcome w;
  REQUIRE(decode(encode(Welcome{77, "My server"}), w));
  CHECK_EQ(w.userId, 77);
  CHECK_EQ(w.serverName, "My server");

  ErrorMsg e;
  REQUIRE(decode(encode(ErrorMsg{ErrorCode::NameTaken, "taken"}), e));
  CHECK(e.code == ErrorCode::NameTaken);

  JoinResult jr;
  REQUIRE(decode(encode(JoinResult{JoinCode::WrongPassword, 4}), jr));
  CHECK(jr.code == JoinCode::WrongPassword);
  CHECK_EQ(static_cast<int>(jr.channelId), 4);

  ChatOut co;
  REQUIRE(decode(encode(ChatOut{2, 10, "Ana", "hello, how are you"}), co));
  CHECK_EQ(co.senderName, "Ana");
  CHECK_EQ(co.text, "hello, how are you");
  CHECK_EQ(co.sender, 10);

  Info i;
  REQUIRE(decode(encode(Info{"someone joined"}), i));
  CHECK_EQ(i.text, "someone joined");

  Pong p;
  REQUIRE(decode(encode(Pong{99}), p));
  CHECK_EQ(p.token, 99u);

  Type t;
  REQUIRE(peekType(encodeLeave(), t));
  CHECK(t == Type::Leave);
  CHECK_EQ(encodeLeave().size(), 1u);
}

TEST(wrong_type_rejected) {
  Hello h;
  CHECK(!decode(encode(Ping{1}), h));
  CHECK(!decode(std::string(), h));
  Type t;
  CHECK(!peekType(std::string(), t));
}

TEST(truncated_messages_rejected) {
  // Every message truncated by any number of bytes must be rejected.
  State st;
  ChannelInfo c;
  c.id = 1;
  c.name = "Channel";
  c.users = {{1, 0, "Ana"}};
  st.channels = {c};
  st.lobby = {{2, 0, "Bob"}};
  std::string full = encode(st);
  for (std::size_t n = 0; n < full.size(); n++) {
    State out;
    CHECK(!decode(full.substr(0, n), out));
  }
  std::string hello = encode(Hello{1, "Mirza"});
  for (std::size_t n = 0; n < hello.size(); n++) {
    Hello out;
    CHECK(!decode(hello.substr(0, n), out));
  }
}

TEST(extra_bytes_rejected) {
  Hello h;
  CHECK(!decode(encode(Hello{1, "Ana"}) + "x", h));
  Ping p;
  CHECK(!decode(encode(Ping{1}) + "x", p));
}

TEST(random_bytes_do_not_crash_decoder) {
  // "Fuzz" test: thousands of random messages must not crash the program.
  std::mt19937 rng(1234);
  for (int i = 0; i < 20000; i++) {
    std::size_t len = rng() % 64;
    std::string msg(len, '\0');
    for (char& ch : msg) ch = static_cast<char>(rng() & 0xFF);
    if (!msg.empty() && (i % 2)) msg[0] = static_cast<char>(0x83);  // often like State
    State s; Hello h; Join j; Audio a; Chat c; ErrorMsg e; ChatOut co; AudioOut ao; Pings ps; Ping pi;
    decode(msg, s); decode(msg, h); decode(msg, j); decode(msg, a);
    decode(msg, c); decode(msg, e); decode(msg, co); decode(msg, ao);
    decode(msg, ps); decode(msg, pi);
  }
  CHECK(true);
}

TEST(name_validation) {
  CHECK(isValidName("Mirza"));
  CHECK(isValidName("Đorđe Čolić"));
  CHECK(isValidName("a"));
  CHECK(!isValidName(""));
  CHECK(!isValidName(" Mirza"));
  CHECK(!isValidName("Mirza "));
  CHECK(!isValidName(std::string(kMaxName + 1, 'a')));
  CHECK(isValidName(std::string(kMaxName, 'a')));
  CHECK(!isValidName("name\nnew line"));
  CHECK(!isValidName(std::string("\xff\xfe", 2)));
}

TEST(utf8_validation) {
  CHECK(isValidUtf8("plain text"));
  CHECK(isValidUtf8("čćšđž ČĆŠĐŽ"));
  CHECK(isValidUtf8("\xF0\x9F\x98\x80"));          // 4-byte character
  CHECK(!isValidUtf8(std::string("\xC3", 1)));     // broken character
  CHECK(!isValidUtf8("\xC0\x80"));                 // "overlong" encoding of zero
  CHECK(!isValidUtf8("\xED\xA0\x80"));             // surrogate
}

int main() { return testing::runAllTests(); }
