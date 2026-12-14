#include "server.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <future>
#include <iomanip>
#include <iostream>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "crow.h"
#include "protocol.h"

// Generated from web/index.html by cmake/EmbedFile.cmake.
extern const unsigned char dormick_web_index_data[];
extern const std::size_t dormick_web_index_size;

namespace dormick {

using Conn = crow::websocket::connection;
using Clock = std::chrono::steady_clock;

namespace {

// "Token bucket": every message uses one token, and tokens slowly come
// back. Whoever sends too fast runs out of tokens and their messages are dropped.
struct TokenBucket {
  double capacity;
  double perSecond;
  double tokens;
  Clock::time_point last = Clock::now();

  TokenBucket(double cap, double rate) : capacity(cap), perSecond(rate), tokens(cap) {}

  bool take() {
    auto now = Clock::now();
    double dt = std::chrono::duration<double>(now - last).count();
    last = now;
    tokens = std::min(capacity, tokens + dt * perSecond);
    if (tokens < 1.0) return false;
    tokens -= 1.0;
    return true;
  }
};

struct User {
  uint16_t id = 0;
  bool loggedIn = false;
  bool closing = false;   // the server already asked to close it
  Clock::time_point lastSeen = Clock::now();
  Clock::time_point opened = Clock::now();
  std::string name;
  std::string ip;
  int channel = 0;        // 0 = lobby
  uint8_t flags = 0;
  uint16_t pingMs = proto::kNoPing;  // the ping the client reported last
  int wrongPasswords = 0;            // wrong channel passwords so far
  // Audio: 50 packets per second is normal, allow a little more.
  TokenBucket audioBucket{100, 60};
  // Chat: at most 5 messages at once, then one per second.
  TokenBucket chatBucket{5, 1};
  // Everything else (join, ping, status...).
  TokenBucket controlBucket{20, 5};
};

struct Channel {
  ChannelConfig cfg;
  std::vector<Conn*> members;
};

std::string lower(const std::string& s) {
  std::string out = s;
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return out;
}

// The web app, built into the program from web/index.html (see CMakeLists.txt).
const std::string& builtinPage() {
  static const std::string page(reinterpret_cast<const char*>(dormick_web_index_data), dormick_web_index_size);
  return page;
}

// Compares two strings in time that does not depend on where they differ,
// so an attacker cannot guess a password one character at a time by timing.
bool sameSecret(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  unsigned char diff = 0;
  for (std::size_t i = 0; i < a.size(); i++) diff |= static_cast<unsigned char>(a[i] ^ b[i]);
  return diff == 0;
}

bool isLoopback(const std::string& ip) {
  return ip == "127.0.0.1" || ip == "::1" || ip == "::ffff:127.0.0.1";
}

// The real address of a client. Behind the Cloudflare Tunnel every connection
// comes from cloudflared on 127.0.0.1, and Cloudflare puts the visitor's address
// in the CF-Connecting-IP header. That header is trusted ONLY when the
// connection really comes from this computer; from anywhere else it could be faked.
std::string clientIp(const crow::request& req) {
  const std::string& remote = req.remote_ip_address;
  if (isLoopback(remote)) {
    std::string cf = req.get_header_value("CF-Connecting-IP");
    if (!cf.empty() && cf.size() <= 45) return cf;
  }
  return remote;
}

// Security headers for every page the server sends.
void addSecurityHeaders(crow::response& res) {
  res.set_header("X-Content-Type-Options", "nosniff");
  res.set_header("X-Frame-Options", "DENY");
  res.set_header("Referrer-Policy", "no-referrer");
  // The web app may use the microphone, but only on this site, never inside other pages.
  res.set_header("Permissions-Policy", "microphone=(self), camera=(), geolocation=()");
  res.set_header("Content-Security-Policy",
                 "default-src 'self'; script-src 'self' 'unsafe-inline' blob:; style-src 'self' 'unsafe-inline'; "
                 "img-src 'self' data:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'");
}

bool isSafeFileName(const std::string& name) {
  if (name.empty() || name.size() > 100 || name[0] == '.') return false;
  for (char c : name) {
    bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '.' || c == '-' || c == '_';
    if (!ok) return false;
  }
  return name.find("..") == std::string::npos;
}

}  // namespace

struct Server::Impl {
  ServerConfig cfg;
  crow::SimpleApp app;
  std::future<void> runFuture;
  bool running = false;

  mutable std::mutex mtx;
  std::unordered_map<Conn*, User> users;

  // Connections that must be closed. We do not close them right away while
  // handling a message, because Crow would then send the "close" frame BEFORE our
  // error message, and the client would never learn why it was rejected. So a
  // separate thread (the "janitor") closes them, and Crow sends everything in order: error first, then close.
  std::unordered_set<Conn*> toClose;
  std::condition_variable closeCv;
  std::thread janitor;
  bool janitorQuit = false;
  std::map<uint8_t, Channel> channels;
  uint16_t nextId = 1;

  explicit Impl(ServerConfig c) : cfg(std::move(c)) {
    for (const ChannelConfig& ch : cfg.channels) channels[ch.id] = Channel{ch, {}};
  }

  // ------------------------------------------------------------------ log --
  void log(const std::string& text) {
    if (cfg.quiet) return;
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    std::cout << "[" << std::put_time(&tm, "%Y-%m-%d %H:%M:%S") << "] " << text << std::endl;
  }

  // -------------------------------------------- helpers (mutex is locked) --
  static void send(Conn* c, const std::string& msg) { c->send_binary(msg); }

  void sendError(Conn* c, proto::ErrorCode code) {
    send(c, proto::encode(proto::ErrorMsg{code, proto::errorText(code)}));
  }

  void sendError(Conn* c, proto::ErrorCode code, const std::string& text) {
    send(c, proto::encode(proto::ErrorMsg{code, text}));
  }

  proto::State buildState() const {
    proto::State st;
    for (const auto& kv : channels) {
      const Channel& ch = kv.second;
      proto::ChannelInfo ci;
      ci.id = ch.cfg.id;
      ci.name = ch.cfg.name;
      ci.hasPassword = !ch.cfg.password.empty();
      ci.maxUsers = ch.cfg.maxUsers;
      for (Conn* m : ch.members) {
        const User& u = users.at(m);
        ci.users.push_back({u.id, u.flags, u.name});
      }
      st.channels.push_back(std::move(ci));
    }
    for (const auto& kv : users) {
      const User& u = kv.second;
      if (u.loggedIn && u.channel == 0) st.lobby.push_back({u.id, u.flags, u.name});
    }
    // Sort the lobby by ID so the order stays stable.
    std::sort(st.lobby.begin(), st.lobby.end(),
              [](const proto::UserInfo& a, const proto::UserInfo& b) { return a.id < b.id; });
    return st;
  }

  void broadcastState() {
    std::string msg = proto::encode(buildState());
    for (auto& kv : users) {
      if (kv.second.loggedIn) send(kv.first, msg);
    }
  }

  void sendToChannel(int channelId, const std::string& msg, Conn* except = nullptr) {
    auto it = channels.find(static_cast<uint8_t>(channelId));
    if (it == channels.end()) return;
    for (Conn* m : it->second.members) {
      if (m != except) send(m, msg);
    }
  }

  void removeFromChannel(Conn* c, User& u) {
    if (u.channel == 0) return;
    auto it = channels.find(static_cast<uint8_t>(u.channel));
    if (it != channels.end()) {
      auto& mem = it->second.members;
      mem.erase(std::remove(mem.begin(), mem.end(), c), mem.end());
      sendToChannel(u.channel, proto::encode(proto::Info{u.name + " left the channel"}));
    }
    u.channel = 0;
  }

  uint16_t allocateId() {
    // ID 0 is not used. Skip IDs that are still in use.
    for (int tries = 0; tries < 65535; tries++) {
      uint16_t id = nextId++;
      if (nextId == 0) nextId = 1;
      bool used = false;
      for (auto& kv : users) {
        if (kv.second.id == id) { used = true; break; }
      }
      if (!used && id != 0) return id;
    }
    return 0;
  }

  // --------------------------------------------------------------- events --

  // Returns true if the connection must be closed (we close it only after releasing the mutex).
  bool onOpen(Conn& conn, const std::string& ip) {
    std::lock_guard<std::mutex> lock(mtx);
    if (users.size() >= cfg.maxUsers) {
      sendError(&conn, proto::ErrorCode::ServerFull);
      log("Rejected connection from " + ip + ": server is full");
      return true;
    }
    // One address may not take all the places on the server.
    std::size_t fromIp = 0;
    for (const auto& kv : users) fromIp += kv.second.ip == ip ? 1 : 0;
    if (fromIp >= cfg.maxPerIp) {
      sendError(&conn, proto::ErrorCode::ServerFull, "Too many connections from your address");
      log("Rejected connection from " + ip + ": too many connections from this address");
      return true;
    }
    User u;
    u.ip = ip;
    users.emplace(&conn, std::move(u));
    return false;
  }

  void requestClose(Conn& conn) {
    std::lock_guard<std::mutex> lock(mtx);
    toClose.insert(&conn);
    closeCv.notify_one();
  }

  // Send everyone the ping of all logged-in users (mutex is locked).
  void broadcastPings() {
    proto::Pings p;
    for (const auto& kv : users) {
      if (kv.second.loggedIn) p.entries.push_back({kv.second.id, kv.second.pingMs});
    }
    if (p.entries.empty()) return;
    std::string msg = proto::encode(p);
    for (const auto& kv : users) {
      if (kv.second.loggedIn && !kv.second.closing) send(kv.first, msg);
    }
  }

  void janitorLoop() {
    std::unique_lock<std::mutex> lock(mtx);
    auto lastPings = Clock::now();
    while (!janitorQuit) {
      // Wakes up when something must be closed, and also every 250 ms for pings and idle checks.
      closeCv.wait_for(lock, std::chrono::milliseconds(250), [this] { return janitorQuit || !toClose.empty(); });
      if (janitorQuit) break;

      if (Clock::now() - lastPings >= std::chrono::milliseconds(cfg.pingBroadcastMs)) {
        lastPings = Clock::now();
        broadcastPings();
      }

      // The client sends a Ping every 2 s. Whoever sends nothing for a long time has probably
      // lost the internet without closing the connection cleanly (a "ghost" in the channel).
      auto now = Clock::now();
      auto limit = std::chrono::seconds(cfg.idleTimeoutSec);
      auto loginLimit = std::chrono::seconds(cfg.loginTimeoutSec);
      for (auto& kv : users) {
        // A connection that never logs in only takes a place (even if it pings).
        if (!kv.second.closing && !kv.second.loggedIn && now - kv.second.opened > loginLimit) {
          log(kv.second.ip + ": did not log in within " + std::to_string(cfg.loginTimeoutSec) + " s, closing");
          toClose.insert(kv.first);
          continue;
        }
        if (!kv.second.closing && now - kv.second.lastSeen > limit) {
          log((kv.second.loggedIn ? kv.second.name : kv.second.ip) + ": no response for " +
              std::to_string(cfg.idleTimeoutSec) + " s, closing");
          toClose.insert(kv.first);
        }
      }

      // While we hold the mutex, Crow cannot delete a connection: it must first call
      // our onClose, which waits for the same mutex. So the pointers here are safe.
      for (Conn* c : toClose) {
        auto it = users.find(c);
        if (it != users.end()) it->second.closing = true;
        c->close("rejected");
      }
      toClose.clear();
    }
  }

  void onClose(Conn& conn, const std::string& reason) {
    std::lock_guard<std::mutex> lock(mtx);
    toClose.erase(&conn);
    auto it = users.find(&conn);
    if (it == users.end()) return;
    User& u = it->second;
    bool wasLoggedIn = u.loggedIn;
    std::string name = u.name;
    removeFromChannel(&conn, u);
    users.erase(it);
    if (wasLoggedIn) {
      log(name + " disconnected (" + reason + ")");
      broadcastState();
    }
  }

  bool onMessage(Conn& conn, const std::string& data, bool isBinary) {
    std::lock_guard<std::mutex> lock(mtx);
    auto it = users.find(&conn);
    if (it == users.end()) return true;
    User& u = it->second;
    if (u.closing || toClose.count(&conn)) return false;  // already closing, ignore
    u.lastSeen = Clock::now();

    proto::Type type;
    if (!isBinary || data.size() > proto::kMaxMessage || !proto::peekType(data, type)) {
      sendError(&conn, proto::ErrorCode::BadPacket);
      return true;
    }

    // Audio is the most common message, so we handle it first.
    if (type == proto::Type::Audio) return handleAudio(conn, u, data);

    if (type != proto::Type::Chat && !u.controlBucket.take()) {
      sendError(&conn, proto::ErrorCode::RateLimited);
      return false;
    }

    switch (type) {
      case proto::Type::Hello: return handleHello(conn, u, data);
      case proto::Type::Ping: return handlePing(conn, u, data);
      default: break;
    }

    if (!u.loggedIn) {
      sendError(&conn, proto::ErrorCode::NotLoggedIn);
      return true;
    }

    switch (type) {
      case proto::Type::Join: return handleJoin(conn, u, data);
      case proto::Type::Leave: return handleLeave(conn, u, data);
      case proto::Type::Chat: return handleChat(conn, u, data);
      case proto::Type::Status: return handleStatus(conn, u, data);
      default:
        sendError(&conn, proto::ErrorCode::BadPacket);
        return true;
    }
  }

  bool handleHello(Conn& conn, User& u, const std::string& data) {
    proto::Hello m;
    if (!proto::decode(data, m)) {
      sendError(&conn, proto::ErrorCode::BadPacket);
      return true;
    }
    if (u.loggedIn) return false;  // already logged in, ignore
    if (m.version != proto::kVersion) {
      sendError(&conn, proto::ErrorCode::BadVersion);
      return true;
    }
    if (!proto::isValidName(m.name)) {
      sendError(&conn, proto::ErrorCode::BadName);
      return true;
    }
    std::string key = lower(m.name);
    for (auto& kv : users) {
      if (kv.second.loggedIn && lower(kv.second.name) == key) {
        sendError(&conn, proto::ErrorCode::NameTaken);
        return true;
      }
    }
    u.id = allocateId();
    if (u.id == 0) {
      sendError(&conn, proto::ErrorCode::ServerFull);
      return true;
    }
    u.name = m.name;
    u.loggedIn = true;
    send(&conn, proto::encode(proto::Welcome{u.id, cfg.serverName}));
    log(u.name + " logged in (id " + std::to_string(u.id) + ", " + u.ip + ")");
    broadcastState();
    return false;
  }

  bool handlePing(Conn& conn, User& u, const std::string& data) {
    proto::Ping m;
    if (!proto::decode(data, m)) {
      sendError(&conn, proto::ErrorCode::BadPacket);
      return true;
    }
    // We only pass on the ping the client reports (it cannot be more than 60 s).
    u.pingMs = m.lastRttMs > 60000 ? proto::kNoPing : m.lastRttMs;
    send(&conn, proto::encode(proto::Pong{m.token}));
    return false;
  }

  bool handleJoin(Conn& conn, User& u, const std::string& data) {
    proto::Join m;
    if (!proto::decode(data, m)) {
      sendError(&conn, proto::ErrorCode::BadPacket);
      return true;
    }
    auto it = channels.find(m.channelId);
    proto::JoinCode code = proto::JoinCode::Ok;
    if (it == channels.end()) {
      code = proto::JoinCode::NoSuchChannel;
    } else if (u.channel == m.channelId) {
      code = proto::JoinCode::Ok;  // already there
    } else if (!it->second.cfg.password.empty() && !sameSecret(m.password, it->second.cfg.password)) {
      code = proto::JoinCode::WrongPassword;
      // Guessing passwords: after a few wrong tries the connection is closed.
      if (++u.wrongPasswords >= cfg.maxWrongPasswords) {
        sendError(&conn, proto::ErrorCode::RateLimited, "Too many wrong passwords");
        log(u.name + " (" + u.ip + "): too many wrong passwords, closing");
        return true;
      }
    } else if (it->second.members.size() >= it->second.cfg.maxUsers) {
      code = proto::JoinCode::ChannelFull;
    }

    if (code != proto::JoinCode::Ok || u.channel == m.channelId) {
      send(&conn, proto::encode(proto::JoinResult{code, m.channelId}));
      return false;
    }

    removeFromChannel(&conn, u);
    u.channel = m.channelId;
    it->second.members.push_back(&conn);
    send(&conn, proto::encode(proto::JoinResult{proto::JoinCode::Ok, m.channelId}));
    sendToChannel(u.channel, proto::encode(proto::Info{u.name + " joined the channel"}), &conn);
    log(u.name + " joined '" + it->second.cfg.name + "'");
    broadcastState();
    return false;
  }

  bool handleLeave(Conn& conn, User& u, const std::string& data) {
    if (data.size() != 1) {
      sendError(&conn, proto::ErrorCode::BadPacket);
      return true;
    }
    if (u.channel == 0) return false;
    removeFromChannel(&conn, u);
    broadcastState();
    return false;
  }

  bool handleChat(Conn& conn, User& u, const std::string& data) {
    proto::Chat m;
    if (!proto::decode(data, m) || !proto::isValidUtf8(m.text)) {
      sendError(&conn, proto::ErrorCode::BadPacket);
      return true;
    }
    if (u.channel == 0) {
      sendError(&conn, proto::ErrorCode::NotInChannel);
      return false;
    }
    if (!u.chatBucket.take()) {
      sendError(&conn, proto::ErrorCode::RateLimited);
      return false;
    }
    // Empty messages are ignored, too long ones are shortened.
    if (m.text.empty()) return false;
    if (m.text.size() > proto::kMaxChat) {
      m.text.resize(proto::kMaxChat);
      while (!m.text.empty() && !proto::isValidUtf8(m.text)) m.text.pop_back();
    }
    proto::ChatOut out;
    out.channelId = static_cast<uint8_t>(u.channel);
    out.sender = u.id;
    out.senderName = u.name;
    out.text = m.text;
    sendToChannel(u.channel, proto::encode(out));  // also to the sender, as confirmation
    return false;
  }

  bool handleStatus(Conn& conn, User& u, const std::string& data) {
    proto::Status m;
    if (!proto::decode(data, m)) {
      sendError(&conn, proto::ErrorCode::BadPacket);
      return true;
    }
    uint8_t flags = m.flags & (proto::kFlagMicMuted | proto::kFlagDeafened);
    if (flags != u.flags) {
      u.flags = flags;
      broadcastState();
    }
    return false;
  }

  bool handleAudio(Conn& conn, User& u, const std::string& data) {
    // Audio without login or channel is silently dropped: the client may have
    // just left the channel while packets were still on the way.
    if (!u.loggedIn || u.channel == 0) return false;
    if (!u.audioBucket.take()) return false;

    proto::Audio m;
    if (!proto::decode(data, m)) {
      sendError(&conn, proto::ErrorCode::BadPacket);
      return true;
    }

    // The server does NOT decode audio. It only adds who sent it and passes it on.
    // The server writes the sender ID, so a client cannot fake it.
    std::string out = proto::encode(proto::AudioOut{u.id, m.seq, std::move(m.opus)});
    auto it = channels.find(static_cast<uint8_t>(u.channel));
    if (it == channels.end()) return false;
    for (Conn* member : it->second.members) {
      if (member == &conn) continue;
      // Whoever is deafened does not need to receive audio.
      if (users.at(member).flags & proto::kFlagDeafened) continue;
      send(member, out);
    }
    return false;
  }

  // --------------------------------------------------------------- routes ---
  void setupRoutes() {
    app.loglevel(crow::LogLevel::Warning);

    CROW_WEBSOCKET_ROUTE(app, "/ws")
        .max_payload(proto::kMaxMessage + 64)
        // onaccept still has the HTTP request (and its headers); Crow calls onopen right
        // after it, so the address is handed over through the connection's userdata.
        .onaccept([](const crow::request& req, void** userdata) {
          *userdata = new std::string(clientIp(req));
          return true;
        })
        .onopen([this](Conn& conn) {
          std::string ip;
          if (auto* p = static_cast<std::string*>(conn.userdata())) {
            ip = *p;
            delete p;
            conn.userdata(nullptr);
          } else {
            ip = conn.get_remote_ip();
          }
          if (onOpen(conn, ip)) requestClose(conn);
        })
        .onclose([this](Conn& conn, const std::string& reason, uint16_t) { onClose(conn, reason); })
        .onerror([this](Conn& conn, const std::string& error) { onClose(conn, "error: " + error); })
        .onmessage([this](Conn& conn, const std::string& data, bool isBinary) {
          if (onMessage(conn, data, isBinary)) requestClose(conn);
        });

    CROW_ROUTE(app, "/health")([this]() {
      std::lock_guard<std::mutex> lock(mtx);
      std::size_t logged = 0;
      for (auto& kv : users) logged += kv.second.loggedIn ? 1 : 0;
      std::ostringstream o;
      o << "{\"status\":\"ok\",\"users\":" << logged << ",\"channels\":" << channels.size()
        << ",\"protocol\":" << int(proto::kVersion) << "}";
      crow::response res(o.str());
      res.set_header("Content-Type", "application/json");
      res.set_header("Cache-Control", "no-store");
      addSecurityHeaders(res);
      return res;
    });

    CROW_ROUTE(app, "/")([this](const crow::request&, crow::response& res) {
      addSecurityHeaders(res);
      // Always ask the server for the page again, so an update reaches everyone at once.
      res.set_header("Cache-Control", "no-cache");
      if (cfg.webRoot.empty()) {
        res.set_header("Content-Type", "text/html; charset=utf-8");
        res.write(builtinPage());
      } else {
        res.set_static_file_info_unsafe(cfg.webRoot + "/index.html");
      }
      res.end();
    });

    CROW_ROUTE(app, "/<string>")([this](const crow::request&, crow::response& res, const std::string& file) {
      addSecurityHeaders(res);
      if (cfg.webRoot.empty() || !isSafeFileName(file)) {
        res.code = 404;
      } else {
        res.set_static_file_info_unsafe(cfg.webRoot + "/" + file);
      }
      res.end();
    });
  }
};

Server::Server(ServerConfig cfg) : impl_(new Impl(std::move(cfg))) { impl_->setupRoutes(); }

Server::~Server() { stop(); }

bool Server::start() {
  if (impl_->running) return true;
  impl_->app.bindaddr(impl_->cfg.bindAddress).port(impl_->cfg.port).multithreaded();
  impl_->runFuture = impl_->app.run_async();
  impl_->app.wait_for_server_start(std::chrono::milliseconds(5000));

  // If run_async has already finished, it failed (for example, port in use).
  if (impl_->runFuture.wait_for(std::chrono::milliseconds(50)) == std::future_status::ready) {
    try {
      impl_->runFuture.get();
    } catch (const std::exception& e) {
      if (!impl_->cfg.quiet) std::cerr << "Could not start: " << e.what() << std::endl;
    }
    return false;
  }
  impl_->running = true;
  impl_->janitorQuit = false;
  impl_->janitor = std::thread([this] { impl_->janitorLoop(); });
  impl_->log("Dormick server listening on " + impl_->cfg.bindAddress + ":" + std::to_string(port()) +
             " (WebSocket at /ws, " + std::to_string(impl_->channels.size()) + " channels)");
  return true;
}

void Server::wait() {
  if (impl_->running && impl_->runFuture.valid()) impl_->runFuture.wait();
}

void Server::stop() {
  if (!impl_->running) return;
  impl_->running = false;
  {
    std::lock_guard<std::mutex> lock(impl_->mtx);
    impl_->janitorQuit = true;
    impl_->closeCv.notify_one();
  }
  if (impl_->janitor.joinable()) impl_->janitor.join();

  // First close all connections cleanly (clients get "server shutting down"), and
  // only then stop Crow. Otherwise Crow does not delete connections that are still open.
  {
    std::lock_guard<std::mutex> lock(impl_->mtx);
    for (auto& kv : impl_->users) kv.first->close("server shutting down", crow::websocket::CloseStatusCode::EndpointGoingAway);
  }
  for (int i = 0; i < 100; i++) {
    {
      std::lock_guard<std::mutex> lock(impl_->mtx);
      if (impl_->users.empty()) break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  impl_->app.stop();
  if (impl_->runFuture.valid()) impl_->runFuture.wait();
}

uint16_t Server::port() const { return impl_->app.port(); }

std::size_t Server::userCount() const {
  std::lock_guard<std::mutex> lock(impl_->mtx);
  std::size_t n = 0;
  for (auto& kv : impl_->users) n += kv.second.loggedIn ? 1 : 0;
  return n;
}

}  // namespace dormick
