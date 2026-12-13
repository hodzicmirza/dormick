// Dormick protocol, version 2.
//
// Every message is ONE binary WebSocket message. WebSocket keeps message
// boundaries by itself, so we need no field for the length of the whole message.
//
//   [u8 type][fields...]
//
// All numbers are in "network byte order" (big-endian).
// Short strings (name, password, channel name): [u8 length][UTF-8 bytes]
// Long strings (chat message):                  [u16 length][UTF-8 bytes]
// Opus data always runs to the end of the message, with no length field.
//
// A detailed description of every message is in docs/protocol.md.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dormick {
namespace proto {

constexpr uint8_t kVersion = 2;

// Ping value when it has not been measured yet.
constexpr uint16_t kNoPing = 0xFFFF;

// Limits. The server rejects anything larger.
constexpr std::size_t kMaxMessage   = 4096;  // whole message in bytes
constexpr std::size_t kMaxName      = 24;    // user name
constexpr std::size_t kMaxPassword  = 32;
constexpr std::size_t kMaxChannelName = 32;
constexpr std::size_t kMaxChat      = 500;
constexpr std::size_t kMaxOpusFrame = 1275;  // largest possible Opus frame

// Audio: 48 kHz, mono, 20 ms frames.
constexpr int kSampleRate   = 48000;
constexpr int kFrameSamples = 960;           // 48000 * 0.020

enum class Type : uint8_t {
  // Client -> server (0x01 - 0x3F)
  Hello  = 0x01,  // login: version + name
  Join   = 0x02,  // join a channel
  Leave  = 0x03,  // leave the channel (back to the lobby)
  Audio  = 0x04,  // one Opus frame
  Chat   = 0x05,  // text message to the current channel
  Ping   = 0x06,  // latency measurement + keeping the connection alive
  Status = 0x07,  // microphone/speakers muted or unmuted

  // Server -> client (0x80 - 0xBF)
  Welcome    = 0x81,  // login succeeded, you get your ID
  Error      = 0x82,  // error (for example, name taken)
  State      = 0x83,  // complete list of channels and users
  JoinResult = 0x84,  // answer to Join
  AudioOut   = 0x85,  // Opus frame from another user
  ChatOut    = 0x86,  // chat message
  Info       = 0x87,  // system notice (for example "X joined the channel")
  Pong       = 0x88,  // answer to Ping
  Pings      = 0x89,  // ping of all users (every 3 s)
};

enum class ErrorCode : uint8_t {
  BadPacket     = 1,  // the message is not well formed
  BadVersion    = 2,  // the client and the server do not speak the same protocol version
  BadName       = 3,  // name empty, too long or has forbidden characters
  NameTaken     = 4,  // someone already uses that name
  NotLoggedIn   = 5,  // command sent before Hello
  NotInChannel  = 6,  // chat/audio without a channel
  RateLimited   = 7,  // too many messages in a short time
  ServerFull    = 8,
};

enum class JoinCode : uint8_t {
  Ok            = 0,
  NoSuchChannel = 1,
  WrongPassword = 2,
  ChannelFull   = 3,
};

// Bits for the user "flags" field.
constexpr uint8_t kFlagMicMuted  = 0x01;
constexpr uint8_t kFlagDeafened  = 0x02;

// ---------------------------------------------------------------------------
// Messages
// ---------------------------------------------------------------------------

struct Hello      { uint8_t version = kVersion; std::string name; };
struct Join       { uint8_t channelId = 0; std::string password; };
struct Audio      { uint16_t seq = 0; std::string opus; };
struct Chat       { std::string text; };
// lastRttMs: the ping the client measured last time (kNoPing if not yet).
struct Ping       { uint32_t token = 0; uint16_t lastRttMs = kNoPing; };
struct Status     { uint8_t flags = 0; };

struct Welcome    { uint16_t userId = 0; std::string serverName; };
struct ErrorMsg   { ErrorCode code = ErrorCode::BadPacket; std::string text; };
struct JoinResult { JoinCode code = JoinCode::Ok; uint8_t channelId = 0; };
struct AudioOut   { uint16_t sender = 0; uint16_t seq = 0; std::string opus; };
struct ChatOut    { uint8_t channelId = 0; uint16_t sender = 0; std::string senderName; std::string text; };
struct Info       { std::string text; };
struct Pong       { uint32_t token = 0; };

struct PingEntry  { uint16_t userId = 0; uint16_t ms = kNoPing; };
struct Pings      { std::vector<PingEntry> entries; };

struct UserInfo {
  uint16_t id = 0;
  uint8_t flags = 0;
  std::string name;
};

struct ChannelInfo {
  uint8_t id = 0;
  bool hasPassword = false;
  uint8_t maxUsers = 0;
  std::string name;
  std::vector<UserInfo> users;
};

// Channel 0 does not exist: users who are in no channel are in the "lobby".
struct State {
  std::vector<ChannelInfo> channels;
  std::vector<UserInfo> lobby;
};

// ---------------------------------------------------------------------------
// Encoding (struct -> bytes)
// ---------------------------------------------------------------------------

std::string encode(const Hello& m);
std::string encode(const Join& m);
std::string encodeLeave();
std::string encode(const Audio& m);
std::string encode(const Chat& m);
std::string encode(const Ping& m);
std::string encode(const Status& m);

std::string encode(const Welcome& m);
std::string encode(const ErrorMsg& m);
std::string encode(const State& m);
std::string encode(const JoinResult& m);
std::string encode(const AudioOut& m);
std::string encode(const ChatOut& m);
std::string encode(const Info& m);
std::string encode(const Pong& m);
std::string encode(const Pings& m);

// ---------------------------------------------------------------------------
// Decoding (bytes -> struct). Returns false if the message is not valid.
// No function ever reads past the end of the message.
// ---------------------------------------------------------------------------

// Message type (first byte). Returns false for an empty message.
bool peekType(const std::string& msg, Type& out);

bool decode(const std::string& msg, Hello& out);
bool decode(const std::string& msg, Join& out);
bool decode(const std::string& msg, Audio& out);
bool decode(const std::string& msg, Chat& out);
bool decode(const std::string& msg, Ping& out);
bool decode(const std::string& msg, Status& out);

bool decode(const std::string& msg, Welcome& out);
bool decode(const std::string& msg, ErrorMsg& out);
bool decode(const std::string& msg, State& out);
bool decode(const std::string& msg, JoinResult& out);
bool decode(const std::string& msg, AudioOut& out);
bool decode(const std::string& msg, ChatOut& out);
bool decode(const std::string& msg, Info& out);
bool decode(const std::string& msg, Pong& out);
bool decode(const std::string& msg, Pings& out);

// Helper functions
const char* typeName(Type t);
const char* errorText(ErrorCode c);  // message for the user (English)
const char* joinText(JoinCode c);

// Name check: 1..kMaxName bytes, no control characters,
// no spaces at the start/end, valid UTF-8.
bool isValidName(const std::string& name);
bool isValidUtf8(const std::string& s);

}  // namespace proto
}  // namespace dormick
