#include "client_state.h"

#include <algorithm>
#include <cctype>
#include <ctime>

namespace dormick {

namespace {

constexpr std::size_t kMaxChatLines = 500;

std::string nowHHMM() {
  std::time_t t = std::time(nullptr);
  std::tm tm{};
#ifdef _WIN32
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char buf[8];
  std::strftime(buf, sizeof(buf), "%H:%M", &tm);
  return buf;
}

std::string trim(const std::string& s) {
  std::size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return "";
  std::size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

bool startsWith(const std::string& s, const std::string& p) {
  return s.size() >= p.size() && std::equal(p.begin(), p.end(), s.begin(),
                                            [](char want, char have) { return std::tolower((unsigned char)have) == want; });
}

}  // namespace

std::string normalizeServerUrl(const std::string& input) {
  std::string s = trim(input);
  if (s.empty()) return s;

  std::string scheme;
  if (startsWith(s, "wss://")) { scheme = "wss"; s = s.substr(6); }
  else if (startsWith(s, "ws://")) { scheme = "ws"; s = s.substr(5); }
  else if (startsWith(s, "https://")) { scheme = "wss"; s = s.substr(8); }
  else if (startsWith(s, "http://")) { scheme = "ws"; s = s.substr(7); }

  std::string host = s;
  std::string path;
  std::size_t slash = s.find('/');
  if (slash != std::string::npos) {
    host = s.substr(0, slash);
    path = s.substr(slash);
  }
  if (path.empty() || path == "/") path = "/ws";

  if (scheme.empty()) {
    // No scheme: local addresses and addresses with a port are plain ws://,
    // and domains (e.g. through a Cloudflare Tunnel) are encrypted wss://.
    bool hasPort = host.find(':') != std::string::npos;
    bool local = startsWith(host, "localhost") || startsWith(host, "127.") ||
                 startsWith(host, "192.168.") || startsWith(host, "10.");
    scheme = (hasPort || local) ? "ws" : "wss";
  }
  return scheme + "://" + host + path;
}

const char* connStateText(ConnState s) {
  switch (s) {
    case ConnState::Disconnected: return "Disconnected";
    case ConnState::Connecting: return "Connecting...";
    case ConnState::LoggingIn: return "Logging in...";
    case ConnState::Connected: return "Connected";
  }
  return "?";
}

ClientCore::ClientCore() {
  conn_.setHandlers([this] { handleOpen(); },
                    [this](const std::string& d, bool b) { handleMessage(d, b); },
                    [this](const std::string& r) { handleClose(r); });
}

ClientCore::~ClientCore() { conn_.close(); }

void ClientCore::connect(const std::string& serverInput, const std::string& name) {
  conn_.close();
  {
    std::lock_guard<std::mutex> lock(mtx_);
    Snapshot fresh;
    fresh.url = normalizeServerUrl(serverInput);
    fresh.state = ConnState::Connecting;
    fresh.myName = trim(name);
    snap_ = fresh;
    pendingName_ = fresh.myName;
    if (!proto::isValidName(pendingName_)) {
      snap_.state = ConnState::Disconnected;
      snap_.lastError = proto::errorText(proto::ErrorCode::BadName);
      return;
    }
    if (snap_.url.empty()) {
      snap_.state = ConnState::Disconnected;
      snap_.lastError = "Enter a server address";
      return;
    }
    addLineLocked("", "Connecting to " + snap_.url + " ...", ChatLine::Kind::System);
  }
  conn_.open(normalizeServerUrl(serverInput));
}

void ClientCore::disconnect() {
  conn_.close();
  std::lock_guard<std::mutex> lock(mtx_);
  if (snap_.state != ConnState::Disconnected) {
    addLineLocked("", "Disconnected.", ChatLine::Kind::System);
  }
  snap_.state = ConnState::Disconnected;
  snap_.channels.clear();
  snap_.lobby.clear();
  snap_.channel = 0;
  snap_.pingMs = -1;
  snap_.pings.clear();
}

void ClientCore::sendRaw(const std::string& msg) { conn_.send(msg); }

void ClientCore::join(uint8_t channelId, const std::string& password) {
  sendRaw(proto::encode(proto::Join{channelId, password}));
}

void ClientCore::leave() { sendRaw(proto::encodeLeave()); }

void ClientCore::sendChat(const std::string& text) {
  std::string t = trim(text);
  if (t.empty()) return;
  {
    std::lock_guard<std::mutex> lock(mtx_);
    if (snap_.channel == 0) {
      addLineLocked("", "Join a voice channel first (click a channel on the left).", ChatLine::Kind::Error);
      return;
    }
  }
  if (t.size() > proto::kMaxChat) t.resize(proto::kMaxChat);
  sendRaw(proto::encode(proto::Chat{t}));
}

bool ClientCore::sendAudio(uint16_t seq, const std::string& opus) {
  {
    std::lock_guard<std::mutex> lock(mtx_);
    if (snap_.state != ConnState::Connected || snap_.channel == 0) return false;
  }
  return conn_.send(proto::encode(proto::Audio{seq, opus}));
}

void ClientCore::setFlags(uint8_t flags) {
  bool changed;
  bool connected;
  {
    std::lock_guard<std::mutex> lock(mtx_);
    changed = flags != flags_;
    flags_ = flags;
    connected = snap_.state == ConnState::Connected;
  }
  if (changed && connected) sendRaw(proto::encode(proto::Status{flags}));
}

void ClientCore::tick() {
  auto now = std::chrono::steady_clock::now();
  uint16_t lastRtt = proto::kNoPing;
  {
    std::lock_guard<std::mutex> lock(mtx_);
    if (snap_.state != ConnState::Connected) return;
    if (now - lastPing_ < std::chrono::seconds(2)) return;
    lastPing_ = now;
    // We also tell the server the last measured ping, so it can show it to the others.
    if (snap_.pingMs >= 0) lastRtt = static_cast<uint16_t>(std::min(snap_.pingMs, 60000));
  }
  uint32_t token = static_cast<uint32_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(now - start_).count());
  sendRaw(proto::encode(proto::Ping{token, lastRtt}));
}

Snapshot ClientCore::snapshot() const {
  std::lock_guard<std::mutex> lock(mtx_);
  return snap_;
}

ConnState ClientCore::state() const {
  std::lock_guard<std::mutex> lock(mtx_);
  return snap_.state;
}

int ClientCore::channel() const {
  std::lock_guard<std::mutex> lock(mtx_);
  return snap_.channel;
}

uint64_t ClientCore::chatVersion() const {
  std::lock_guard<std::mutex> lock(mtx_);
  return chatVersion_;
}

std::vector<ChatLine> ClientCore::chatLines() const {
  std::lock_guard<std::mutex> lock(mtx_);
  return std::vector<ChatLine>(chat_.begin(), chat_.end());
}

void ClientCore::addSystemLine(const std::string& text, ChatLine::Kind kind) {
  std::lock_guard<std::mutex> lock(mtx_);
  addLineLocked("", text, kind);
}

void ClientCore::addLineLocked(const std::string& who, const std::string& text, ChatLine::Kind kind) {
  chat_.push_back(ChatLine{nowHHMM(), who, text, kind});
  while (chat_.size() > kMaxChatLines) chat_.pop_front();
  chatVersion_++;
}

// ------------------------------------------------------- network events --

void ClientCore::handleOpen() {
  std::string name;
  uint8_t flags;
  {
    std::lock_guard<std::mutex> lock(mtx_);
    snap_.state = ConnState::LoggingIn;
    name = pendingName_;
    flags = flags_;
  }
  sendRaw(proto::encode(proto::Hello{proto::kVersion, name}));
  if (flags) sendRaw(proto::encode(proto::Status{flags}));
}

void ClientCore::handleClose(const std::string& reason) {
  std::lock_guard<std::mutex> lock(mtx_);
  if (snap_.state == ConnState::Disconnected) return;
  if (snap_.lastError.empty()) snap_.lastError = "Connection lost: " + reason;
  addLineLocked("", "Lost connection to the server (" + reason + ")", ChatLine::Kind::Error);
  snap_.state = ConnState::Disconnected;
  snap_.channels.clear();
  snap_.lobby.clear();
  snap_.channel = 0;
  snap_.pingMs = -1;
  snap_.pings.clear();
}

void ClientCore::handleMessage(const std::string& data, bool binary) {
  proto::Type type;
  if (!binary || !proto::peekType(data, type)) return;

  // Audio goes straight to the mixer, without locking the state.
  if (type == proto::Type::AudioOut) {
    proto::AudioOut m;
    if (proto::decode(data, m) && onAudio) onAudio(m);
    return;
  }

  std::vector<uint16_t> roster;
  bool rosterChanged = false;
  {
    std::lock_guard<std::mutex> lock(mtx_);
    switch (type) {
      case proto::Type::Welcome: {
        proto::Welcome m;
        if (!proto::decode(data, m)) return;
        snap_.myId = m.userId;
        snap_.serverName = m.serverName;
        snap_.state = ConnState::Connected;
        snap_.lastError.clear();
        addLineLocked("", "Logged in to '" + m.serverName + "' as " + snap_.myName + ".",
                      ChatLine::Kind::System);
        break;
      }
      case proto::Type::Error: {
        proto::ErrorMsg m;
        if (!proto::decode(data, m)) return;
        // The server's own text says more (e.g. "Too many connections from your address");
        // if it is missing or odd, use the client's text for that error code.
        std::string text = m.text;
        if (text.empty() || text.size() > 200 || !proto::isValidUtf8(text)) text = proto::errorText(m.code);
        if (snap_.state != ConnState::Connected) snap_.lastError = text;
        addLineLocked("", "Error: " + text, ChatLine::Kind::Error);
        break;
      }
      case proto::Type::State: {
        proto::State m;
        if (!proto::decode(data, m)) return;
        snap_.channels = std::move(m.channels);
        snap_.lobby = std::move(m.lobby);
        // From the list we learn which channel we are in and who else is there.
        int myChannel = 0;
        for (const auto& ch : snap_.channels) {
          for (const auto& u : ch.users) {
            if (u.id == snap_.myId) myChannel = ch.id;
          }
        }
        snap_.channel = myChannel;
        for (const auto& ch : snap_.channels) {
          if (ch.id != myChannel) continue;
          for (const auto& u : ch.users) {
            if (u.id != snap_.myId) roster.push_back(u.id);
          }
        }
        rosterChanged = true;
        break;
      }
      case proto::Type::JoinResult: {
        proto::JoinResult m;
        if (!proto::decode(data, m)) return;
        if (m.code == proto::JoinCode::Ok) {
          std::string name = "#" + std::to_string(m.channelId);
          for (const auto& ch : snap_.channels) {
            if (ch.id == m.channelId) name = ch.name;
          }
          snap_.channel = m.channelId;
          addLineLocked("", "You joined '" + name + "'.", ChatLine::Kind::System);
        } else {
          addLineLocked("", proto::joinText(m.code), ChatLine::Kind::Error);
        }
        break;
      }
      case proto::Type::ChatOut: {
        proto::ChatOut m;
        if (!proto::decode(data, m)) return;
        addLineLocked(m.senderName, m.text, ChatLine::Kind::User);
        break;
      }
      case proto::Type::Info: {
        proto::Info m;
        if (!proto::decode(data, m)) return;
        addLineLocked("", m.text, ChatLine::Kind::System);
        break;
      }
      case proto::Type::Pong: {
        proto::Pong m;
        if (!proto::decode(data, m)) return;
        auto now = std::chrono::steady_clock::now();
        uint32_t nowMs = static_cast<uint32_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(now - start_).count());
        snap_.pingMs = static_cast<int>(nowMs - m.token);
        break;
      }
      case proto::Type::Pings: {
        proto::Pings m;
        if (!proto::decode(data, m)) return;
        snap_.pings.clear();
        for (const auto& e : m.entries) {
          if (e.ms != proto::kNoPing) snap_.pings[e.userId] = e.ms;
        }
        break;
      }
      default:
        break;
    }
  }
  if (rosterChanged && onRoster) onRoster(roster);
}

}  // namespace dormick
