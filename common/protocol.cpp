#include "protocol.h"

namespace dormick {
namespace proto {

namespace {

// Writes numbers and strings into a buffer (big-endian).
class Writer {
 public:
  explicit Writer(Type t) { buf_.push_back(static_cast<char>(t)); }

  void u8(uint8_t v) { buf_.push_back(static_cast<char>(v)); }
  void u16(uint16_t v) {
    u8(static_cast<uint8_t>(v >> 8));
    u8(static_cast<uint8_t>(v & 0xFF));
  }
  void u32(uint32_t v) {
    u16(static_cast<uint16_t>(v >> 16));
    u16(static_cast<uint16_t>(v & 0xFFFF));
  }
  // Short string: length in one byte (at most 255).
  void str8(const std::string& s) {
    std::size_t n = s.size() > 255 ? 255 : s.size();
    u8(static_cast<uint8_t>(n));
    buf_.append(s, 0, n);
  }
  // Long string: length in two bytes.
  void str16(const std::string& s) {
    std::size_t n = s.size() > 65535 ? 65535 : s.size();
    u16(static_cast<uint16_t>(n));
    buf_.append(s, 0, n);
  }
  void rest(const std::string& s) { buf_ += s; }

  std::string take() { return std::move(buf_); }

 private:
  std::string buf_;
};

// Reads from a buffer. If it tries to read past the end, ok() becomes false
// and all later values are zero - we never read outside the memory.
class Reader {
 public:
  Reader(const std::string& msg, Type expected) : msg_(msg) {
    if (msg_.empty() || static_cast<uint8_t>(msg_[0]) != static_cast<uint8_t>(expected)) {
      ok_ = false;
    }
    pos_ = 1;
  }

  uint8_t u8() {
    if (!need(1)) return 0;
    return static_cast<uint8_t>(msg_[pos_++]);
  }
  uint16_t u16() {
    uint16_t hi = u8();
    uint16_t lo = u8();
    return static_cast<uint16_t>((hi << 8) | lo);
  }
  uint32_t u32() {
    uint32_t hi = u16();
    uint32_t lo = u16();
    return (hi << 16) | lo;
  }
  std::string str8() { return bytes(u8()); }
  std::string str16() { return bytes(u16()); }
  std::string rest() {
    if (!ok_) return {};
    std::string s = msg_.substr(pos_);
    pos_ = msg_.size();
    return s;
  }

  bool ok() const { return ok_; }
  bool done() const { return ok_ && pos_ == msg_.size(); }

 private:
  bool need(std::size_t n) {
    if (!ok_ || msg_.size() - pos_ < n) {
      ok_ = false;
      return false;
    }
    return true;
  }
  std::string bytes(std::size_t n) {
    if (!need(n)) return {};
    std::string s = msg_.substr(pos_, n);
    pos_ += n;
    return s;
  }

  const std::string& msg_;
  std::size_t pos_ = 0;
  bool ok_ = true;
};

void writeUser(Writer& w, const UserInfo& u) {
  w.u16(u.id);
  w.u8(u.flags);
  w.str8(u.name);
}

UserInfo readUser(Reader& r) {
  UserInfo u;
  u.id = r.u16();
  u.flags = r.u8();
  u.name = r.str8();
  return u;
}

}  // namespace

// ------------------------------- encoding ----------------------------------

std::string encode(const Hello& m) {
  Writer w(Type::Hello);
  w.u8(m.version);
  w.str8(m.name);
  return w.take();
}

std::string encode(const Join& m) {
  Writer w(Type::Join);
  w.u8(m.channelId);
  w.str8(m.password);
  return w.take();
}

std::string encodeLeave() { return Writer(Type::Leave).take(); }

std::string encode(const Audio& m) {
  Writer w(Type::Audio);
  w.u16(m.seq);
  w.rest(m.opus);
  return w.take();
}

std::string encode(const Chat& m) {
  Writer w(Type::Chat);
  w.str16(m.text);
  return w.take();
}

std::string encode(const Ping& m) {
  Writer w(Type::Ping);
  w.u32(m.token);
  w.u16(m.lastRttMs);
  return w.take();
}

std::string encode(const Status& m) {
  Writer w(Type::Status);
  w.u8(m.flags);
  return w.take();
}

std::string encode(const Welcome& m) {
  Writer w(Type::Welcome);
  w.u16(m.userId);
  w.str8(m.serverName);
  return w.take();
}

std::string encode(const ErrorMsg& m) {
  Writer w(Type::Error);
  w.u8(static_cast<uint8_t>(m.code));
  w.str16(m.text);
  return w.take();
}

std::string encode(const State& m) {
  Writer w(Type::State);
  w.u8(static_cast<uint8_t>(m.channels.size()));
  for (const ChannelInfo& c : m.channels) {
    w.u8(c.id);
    w.u8(c.hasPassword ? 1 : 0);
    w.u8(c.maxUsers);
    w.str8(c.name);
    w.u8(static_cast<uint8_t>(c.users.size()));
    for (const UserInfo& u : c.users) writeUser(w, u);
  }
  w.u16(static_cast<uint16_t>(m.lobby.size()));
  for (const UserInfo& u : m.lobby) writeUser(w, u);
  return w.take();
}

std::string encode(const JoinResult& m) {
  Writer w(Type::JoinResult);
  w.u8(static_cast<uint8_t>(m.code));
  w.u8(m.channelId);
  return w.take();
}

std::string encode(const AudioOut& m) {
  Writer w(Type::AudioOut);
  w.u16(m.sender);
  w.u16(m.seq);
  w.rest(m.opus);
  return w.take();
}

std::string encode(const ChatOut& m) {
  Writer w(Type::ChatOut);
  w.u8(m.channelId);
  w.u16(m.sender);
  w.str8(m.senderName);
  w.str16(m.text);
  return w.take();
}

std::string encode(const Info& m) {
  Writer w(Type::Info);
  w.str16(m.text);
  return w.take();
}

std::string encode(const Pong& m) {
  Writer w(Type::Pong);
  w.u32(m.token);
  return w.take();
}

std::string encode(const Pings& m) {
  Writer w(Type::Pings);
  std::size_t n = m.entries.size() > 65535 ? 65535 : m.entries.size();
  w.u16(static_cast<uint16_t>(n));
  for (std::size_t i = 0; i < n; i++) {
    w.u16(m.entries[i].userId);
    w.u16(m.entries[i].ms);
  }
  return w.take();
}

// ------------------------------- decoding ----------------------------------

bool peekType(const std::string& msg, Type& out) {
  if (msg.empty()) return false;
  out = static_cast<Type>(static_cast<uint8_t>(msg[0]));
  return true;
}

bool decode(const std::string& msg, Hello& out) {
  Reader r(msg, Type::Hello);
  out.version = r.u8();
  out.name = r.str8();
  return r.done();
}

bool decode(const std::string& msg, Join& out) {
  Reader r(msg, Type::Join);
  out.channelId = r.u8();
  out.password = r.str8();
  return r.done();
}

bool decode(const std::string& msg, Audio& out) {
  Reader r(msg, Type::Audio);
  out.seq = r.u16();
  out.opus = r.rest();
  return r.ok() && !out.opus.empty() && out.opus.size() <= kMaxOpusFrame;
}

bool decode(const std::string& msg, Chat& out) {
  Reader r(msg, Type::Chat);
  out.text = r.str16();
  return r.done();
}

bool decode(const std::string& msg, Ping& out) {
  Reader r(msg, Type::Ping);
  out.token = r.u32();
  out.lastRttMs = r.u16();
  return r.done();
}

bool decode(const std::string& msg, Status& out) {
  Reader r(msg, Type::Status);
  out.flags = r.u8();
  return r.done();
}

bool decode(const std::string& msg, Welcome& out) {
  Reader r(msg, Type::Welcome);
  out.userId = r.u16();
  out.serverName = r.str8();
  return r.done();
}

bool decode(const std::string& msg, ErrorMsg& out) {
  Reader r(msg, Type::Error);
  out.code = static_cast<ErrorCode>(r.u8());
  out.text = r.str16();
  return r.done();
}

bool decode(const std::string& msg, State& out) {
  Reader r(msg, Type::State);
  out = State{};
  uint8_t channelCount = r.u8();
  for (int i = 0; i < channelCount && r.ok(); i++) {
    ChannelInfo c;
    c.id = r.u8();
    c.hasPassword = r.u8() != 0;
    c.maxUsers = r.u8();
    c.name = r.str8();
    uint8_t userCount = r.u8();
    for (int j = 0; j < userCount && r.ok(); j++) c.users.push_back(readUser(r));
    out.channels.push_back(std::move(c));
  }
  uint16_t lobbyCount = r.u16();
  for (int i = 0; i < lobbyCount && r.ok(); i++) out.lobby.push_back(readUser(r));
  return r.done();
}

bool decode(const std::string& msg, JoinResult& out) {
  Reader r(msg, Type::JoinResult);
  out.code = static_cast<JoinCode>(r.u8());
  out.channelId = r.u8();
  return r.done();
}

bool decode(const std::string& msg, AudioOut& out) {
  Reader r(msg, Type::AudioOut);
  out.sender = r.u16();
  out.seq = r.u16();
  out.opus = r.rest();
  return r.ok() && !out.opus.empty() && out.opus.size() <= kMaxOpusFrame;
}

bool decode(const std::string& msg, ChatOut& out) {
  Reader r(msg, Type::ChatOut);
  out.channelId = r.u8();
  out.sender = r.u16();
  out.senderName = r.str8();
  out.text = r.str16();
  return r.done();
}

bool decode(const std::string& msg, Info& out) {
  Reader r(msg, Type::Info);
  out.text = r.str16();
  return r.done();
}

bool decode(const std::string& msg, Pong& out) {
  Reader r(msg, Type::Pong);
  out.token = r.u32();
  return r.done();
}

bool decode(const std::string& msg, Pings& out) {
  Reader r(msg, Type::Pings);
  out = Pings{};
  uint16_t count = r.u16();
  for (int i = 0; i < count && r.ok(); i++) {
    PingEntry e;
    e.userId = r.u16();
    e.ms = r.u16();
    out.entries.push_back(e);
  }
  return r.done();
}

// ------------------------------- helpers -----------------------------------

const char* typeName(Type t) {
  switch (t) {
    case Type::Hello: return "Hello";
    case Type::Join: return "Join";
    case Type::Leave: return "Leave";
    case Type::Audio: return "Audio";
    case Type::Chat: return "Chat";
    case Type::Ping: return "Ping";
    case Type::Status: return "Status";
    case Type::Welcome: return "Welcome";
    case Type::Error: return "Error";
    case Type::State: return "State";
    case Type::JoinResult: return "JoinResult";
    case Type::AudioOut: return "AudioOut";
    case Type::ChatOut: return "ChatOut";
    case Type::Info: return "Info";
    case Type::Pong: return "Pong";
    case Type::Pings: return "Pings";
  }
  return "Unknown";
}

const char* errorText(ErrorCode c) {
  switch (c) {
    case ErrorCode::BadPacket: return "Malformed message";
    case ErrorCode::BadVersion: return "This client version is not supported by the server";
    case ErrorCode::BadName: return "Invalid name (1-24 characters, no spaces at the start or end)";
    case ErrorCode::NameTaken: return "That name is already taken";
    case ErrorCode::NotLoggedIn: return "You have to log in first";
    case ErrorCode::NotInChannel: return "You are not in a channel";
    case ErrorCode::RateLimited: return "You are sending too fast, slow down";
    case ErrorCode::ServerFull: return "The server is full";
  }
  return "Unknown error";
}

const char* joinText(JoinCode c) {
  switch (c) {
    case JoinCode::Ok: return "Joined the channel";
    case JoinCode::NoSuchChannel: return "That channel does not exist";
    case JoinCode::WrongPassword: return "Wrong password";
    case JoinCode::ChannelFull: return "The channel is full";
  }
  return "Unknown answer";
}

bool isValidUtf8(const std::string& s) {
  std::size_t i = 0;
  while (i < s.size()) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    std::size_t len;
    uint32_t cp;
    if (c < 0x80) { len = 1; cp = c; }
    else if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07; }
    else return false;
    if (i + len > s.size()) return false;
    for (std::size_t k = 1; k < len; k++) {
      unsigned char cc = static_cast<unsigned char>(s[i + k]);
      if ((cc & 0xC0) != 0x80) return false;
      cp = (cp << 6) | (cc & 0x3F);
    }
    // Reject "overlong" encodings and forbidden values.
    if ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && cp < 0x10000)) return false;
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
    i += len;
  }
  return true;
}

bool isValidName(const std::string& name) {
  if (name.empty() || name.size() > kMaxName) return false;
  if (!isValidUtf8(name)) return false;
  if (name.front() == ' ' || name.back() == ' ') return false;
  for (unsigned char c : name) {
    if (c < 0x20 || c == 0x7F) return false;  // control characters
  }
  return true;
}

}  // namespace proto
}  // namespace dormick
