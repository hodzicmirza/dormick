// Integration tests: a real server (on a random port) + real clients
// over a real WebSocket. Tests the whole path of a message: client -> server -> client.

#include <ixwebsocket/IXHttpClient.h>
#include <ixwebsocket/IXWebSocket.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "check.h"
#include "client_state.h"
#include "opus_codec.h"
#include "server.h"
#include "voice_mixer.h"

using namespace dormick;
using namespace std::chrono_literals;

namespace {

// Waits until the condition is true (at most "timeout").
template <typename F>
bool waitFor(F cond, std::chrono::milliseconds timeout = 3000ms) {
  auto end = std::chrono::steady_clock::now() + timeout;
  while (std::chrono::steady_clock::now() < end) {
    if (cond()) return true;
    std::this_thread::sleep_for(5ms);
  }
  return cond();
}

ServerConfig testConfig() {
  ServerConfig cfg;
  cfg.port = 0;  // any free port
  cfg.quiet = true;
  cfg.serverName = "Test server";
  cfg.channels = {
      {1, "General", "", 50},
      {2, "Games", "", 50},
      {3, "Private", "password", 50},
      {4, "Small", "", 1},
  };
  // All test clients come from 127.0.0.1, so the per-address limit is raised here;
  // the tests for that limit set it themselves.
  cfg.maxPerIp = 1000;
  return cfg;
}

std::string urlFor(const Server& s) { return "ws://127.0.0.1:" + std::to_string(s.port()) + "/ws"; }

// Client for tests: ClientCore + a counter of received audio packets.
struct TestClient {
  ClientCore core;
  std::mutex m;
  std::vector<proto::AudioOut> audio;

  TestClient() {
    core.onAudio = [this](const proto::AudioOut& a) {
      std::lock_guard<std::mutex> lock(m);
      audio.push_back(a);
    };
  }
  std::size_t audioCount() {
    std::lock_guard<std::mutex> lock(m);
    return audio.size();
  }
  bool connect(const Server& s, const std::string& name) {
    core.connect(urlFor(s), name);
    return waitFor([&] { return core.state() == ConnState::Connected; });
  }
  bool joinAndWait(uint8_t ch, const std::string& pw = "") {
    core.join(ch, pw);
    return waitFor([&] { return core.channel() == ch; });
  }
  bool chatContains(const std::string& text) {
    for (const auto& l : core.chatLines()) {
      if (l.text.find(text) != std::string::npos) return true;
    }
    return false;
  }
};

// Returns a COPY of the channel (id 0 if it does not exist). A pointer into snapshot() would
// point into a temporary object that disappears right away.
proto::ChannelInfo findChannel(const Snapshot& s, int id) {
  for (const auto& c : s.channels) {
    if (c.id == id) return c;
  }
  return proto::ChannelInfo{};
}

// A raw WebSocket, for sending invalid messages around ClientCore.
struct RawClient {
  ix::WebSocket ws;
  std::atomic<bool> open{false};
  std::atomic<bool> closed{false};
  std::mutex m;
  std::vector<std::string> received;

  explicit RawClient(const std::string& url, const ix::WebSocketHttpHeaders& headers = {}) {
    ws.setUrl(url);
    ws.setExtraHeaders(headers);
    ws.disableAutomaticReconnection();
    ws.setOnMessageCallback([this](const ix::WebSocketMessagePtr& msg) {
      if (msg->type == ix::WebSocketMessageType::Open) open = true;
      if (msg->type == ix::WebSocketMessageType::Close || msg->type == ix::WebSocketMessageType::Error) closed = true;
      if (msg->type == ix::WebSocketMessageType::Message) {
        std::lock_guard<std::mutex> lock(m);
        received.push_back(msg->str);
      }
    });
    ws.start();
    waitFor([&] { return open.load(); });
  }
  ~RawClient() { ws.stop(); }

  bool gotError(proto::ErrorCode code) {
    std::lock_guard<std::mutex> lock(m);
    for (const auto& r : received) {
      proto::ErrorMsg e;
      if (proto::decode(r, e) && e.code == code) return true;
    }
    return false;
  }
};

}  // namespace

TEST(login_and_state) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a;
  REQUIRE(a.connect(server, "Ana"));
  Snapshot s = a.core.snapshot();
  CHECK_EQ(s.serverName, "Test server");
  CHECK(s.myId != 0);
  CHECK(waitFor([&] { return a.core.snapshot().lobby.size() == 1; }));
  CHECK_EQ(a.core.snapshot().channels.size(), 4u);
  CHECK_EQ(a.core.snapshot().channel, 0);
  CHECK_EQ(server.userCount(), 1u);
}

TEST(name_taken_ignores_case) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a, b;
  REQUIRE(a.connect(server, "Mirza"));
  b.core.connect(urlFor(server), "mirza");
  CHECK(waitFor([&] { return b.core.state() == ConnState::Disconnected; }));
  CHECK_EQ(b.core.snapshot().lastError, proto::errorText(proto::ErrorCode::NameTaken));
  CHECK_EQ(server.userCount(), 1u);
}

TEST(client_rejects_invalid_name) {
  TestClient a;
  a.core.connect("ws://127.0.0.1:1/ws", "  ");
  CHECK(a.core.state() == ConnState::Disconnected);
  CHECK(!a.core.snapshot().lastError.empty());
}

TEST(server_rejects_invalid_name) {
  Server server(testConfig());
  REQUIRE(server.start());
  RawClient raw(urlFor(server));
  raw.ws.sendBinary(proto::encode(proto::Hello{proto::kVersion, std::string(30, 'x')}));
  CHECK(waitFor([&] { return raw.gotError(proto::ErrorCode::BadName); }));
  CHECK(waitFor([&] { return raw.closed.load(); }));
}

TEST(wrong_protocol_version) {
  Server server(testConfig());
  REQUIRE(server.start());
  RawClient raw(urlFor(server));
  raw.ws.sendBinary(proto::encode(proto::Hello{99, "Ana"}));
  CHECK(waitFor([&] { return raw.gotError(proto::ErrorCode::BadVersion); }));
  CHECK(waitFor([&] { return raw.closed.load(); }));
}

TEST(join_channel_and_chat) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a, b, c;
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b.connect(server, "Bojan"));
  REQUIRE(c.connect(server, "Cedo"));
  REQUIRE(a.joinAndWait(1));
  REQUIRE(b.joinAndWait(1));
  REQUIRE(c.joinAndWait(2));

  // Everyone sees that Ana and Bojan are in channel 1.
  CHECK(waitFor([&] {
    auto ch = findChannel(c.core.snapshot(), 1);
    return ch.id && ch.users.size() == 2;
  }));
  CHECK(a.chatContains("Bojan joined the channel"));

  a.core.sendChat("hello everyone, how are you?");
  CHECK(waitFor([&] { return b.chatContains("hello everyone, how are you?"); }));
  CHECK(waitFor([&] { return a.chatContains("hello everyone, how are you?"); }));  // the sender gets it too
  std::this_thread::sleep_for(100ms);
  CHECK(!c.chatContains("hello everyone"));  // Cedo is in another channel

  // The sender's name comes with the message.
  bool found = false;
  for (const auto& l : b.core.chatLines()) {
    if (l.text == "hello everyone, how are you?" && l.who == "Ana") found = true;
  }
  CHECK(found);
}

TEST(chat_without_channel_not_sent) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a;
  REQUIRE(a.connect(server, "Ana"));
  a.core.sendChat("anyone here?");
  CHECK(a.chatContains("Join a voice channel first"));
}

TEST(audio_goes_only_to_others_in_channel) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a, b, c;
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b.connect(server, "Bojan"));
  REQUIRE(c.connect(server, "Cedo"));
  REQUIRE(a.joinAndWait(1));
  REQUIRE(b.joinAndWait(1));
  REQUIRE(c.joinAndWait(2));

  uint16_t anaId = a.core.snapshot().myId;
  for (uint16_t seq = 100; seq < 110; seq++) {
    CHECK(a.core.sendAudio(seq, std::string(60, static_cast<char>(seq))));
  }
  CHECK(waitFor([&] { return b.audioCount() == 10; }));
  std::this_thread::sleep_for(100ms);
  CHECK_EQ(a.audioCount(), 0u);  // you do not get your own voice back
  CHECK_EQ(c.audioCount(), 0u);  // the other channel does not hear it

  std::lock_guard<std::mutex> lock(b.m);
  REQUIRE(b.audio.size() == 10);
  CHECK_EQ(b.audio[0].sender, anaId);  // the server wrote who is speaking
  CHECK_EQ(b.audio[0].seq, 100);
  CHECK_EQ(b.audio[9].seq, 109);
  CHECK_EQ(b.audio[3].opus, std::string(60, static_cast<char>(103)));
}

TEST(audio_without_channel_not_sent) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a;
  REQUIRE(a.connect(server, "Ana"));
  CHECK(!a.core.sendAudio(1, "abc"));
}

TEST(deafened_users_get_no_audio) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a, b;
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b.connect(server, "Bojan"));
  REQUIRE(a.joinAndWait(1));
  REQUIRE(b.joinAndWait(1));
  b.core.setFlags(proto::kFlagDeafened);
  uint16_t bId = b.core.snapshot().myId;
  // Ana sees that Bojan is deafened.
  CHECK(waitFor([&] {
    auto ch = findChannel(a.core.snapshot(), 1);
    if (!ch.id) return false;
    for (const auto& u : ch.users) {
      if (u.id == bId) return (u.flags & proto::kFlagDeafened) != 0;
    }
    return false;
  }));
  for (uint16_t s = 0; s < 5; s++) a.core.sendAudio(s, "audio");
  std::this_thread::sleep_for(200ms);
  CHECK_EQ(b.audioCount(), 0u);
}

TEST(password_channel) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a;
  REQUIRE(a.connect(server, "Ana"));
  a.core.join(3, "wrong");
  CHECK(waitFor([&] { return a.chatContains("Wrong password"); }));
  CHECK_EQ(a.core.channel(), 0);
  CHECK(a.joinAndWait(3, "password"));
  auto ch = findChannel(a.core.snapshot(), 3);
  REQUIRE(ch.id != 0);
  CHECK(ch.hasPassword);
}

TEST(full_and_missing_channel) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a, b;
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b.connect(server, "Bojan"));
  REQUIRE(a.joinAndWait(4));  // channel 4 takes only one user
  b.core.join(4);
  CHECK(waitFor([&] { return b.chatContains("The channel is full"); }));
  b.core.join(200);
  CHECK(waitFor([&] { return b.chatContains("That channel does not exist"); }));
  CHECK_EQ(b.core.channel(), 0);
}

TEST(switch_channels_and_leave) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a, b;
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b.connect(server, "Bojan"));
  REQUIRE(a.joinAndWait(1));
  REQUIRE(b.joinAndWait(1));
  REQUIRE(a.joinAndWait(2));
  CHECK(waitFor([&] { return b.chatContains("Ana left the channel"); }));
  CHECK(waitFor([&] {
    auto s = b.core.snapshot();
    auto c1 = findChannel(s, 1);
    auto c2 = findChannel(s, 2);
    return c1.users.size() == 1 && c2.users.size() == 1;
  }));
  a.core.leave();
  CHECK(waitFor([&] { return a.core.channel() == 0; }));
  CHECK(waitFor([&] { return b.core.snapshot().lobby.size() == 1; }));
}

TEST(roster_reports_my_channel) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a, b;
  std::mutex m;
  std::vector<uint16_t> lastRoster;
  a.core.onRoster = [&](const std::vector<uint16_t>& r) {
    std::lock_guard<std::mutex> lock(m);
    lastRoster = r;
  };
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b.connect(server, "Bojan"));
  REQUIRE(a.joinAndWait(1));
  REQUIRE(b.joinAndWait(1));
  uint16_t bId = b.core.snapshot().myId;
  CHECK(waitFor([&] {
    std::lock_guard<std::mutex> lock(m);
    return lastRoster.size() == 1 && lastRoster[0] == bId;
  }));
  b.core.disconnect();
  CHECK(waitFor([&] {
    std::lock_guard<std::mutex> lock(m);
    return lastRoster.empty();
  }));
}

TEST(disconnect_updates_others) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a;
  auto b = std::make_unique<TestClient>();
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b->connect(server, "Bojan"));
  REQUIRE(a.joinAndWait(1));
  REQUIRE(b->joinAndWait(1));
  b.reset();  // Bojan closes the program
  CHECK(waitFor([&] {
    auto ch = findChannel(a.core.snapshot(), 1);
    return ch.id && ch.users.size() == 1;
  }));
  CHECK(waitFor([&] { return server.userCount() == 1; }));
  // The name is free again.
  TestClient b2;
  CHECK(b2.connect(server, "Bojan"));
}

TEST(ping_measures_latency) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a;
  REQUIRE(a.connect(server, "Ana"));
  a.core.tick();
  CHECK(waitFor([&] { return a.core.snapshot().pingMs >= 0; }));
  std::cout << "  ping on localhost: " << a.core.snapshot().pingMs << " ms" << std::endl;
}

TEST(command_before_login) {
  Server server(testConfig());
  REQUIRE(server.start());
  RawClient raw(urlFor(server));
  raw.ws.sendBinary(proto::encode(proto::Join{1, ""}));
  CHECK(waitFor([&] { return raw.gotError(proto::ErrorCode::NotLoggedIn); }));
  CHECK(waitFor([&] { return raw.closed.load(); }));
}

TEST(garbage_does_not_crash_server) {
  Server server(testConfig());
  REQUIRE(server.start());
  {
    RawClient raw(urlFor(server));
    raw.ws.sendText("this is not a binary message");
    CHECK(waitFor([&] { return raw.closed.load(); }));
  }
  {
    RawClient raw(urlFor(server));
    raw.ws.sendBinary(std::string("\x83\xff\xff\xff", 4));  // a client sends "State"?!
    CHECK(waitFor([&] { return raw.closed.load(); }));
  }
  {
    RawClient raw(urlFor(server));
    raw.ws.sendBinary(std::string(10000, 'a'));  // over the size limit
    CHECK(waitFor([&] { return raw.closed.load(); }));
  }
  {
    RawClient raw(urlFor(server));
    raw.ws.sendBinary(std::string("\x01", 1));  // truncated Hello
    CHECK(waitFor([&] { return raw.closed.load(); }));
  }
  // The server still works normally.
  TestClient a;
  CHECK(a.connect(server, "Ana"));
  CHECK_EQ(server.userCount(), 1u);
}

TEST(chat_rate_limit) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a;
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(a.joinAndWait(1));
  for (int i = 0; i < 20; i++) a.core.sendChat("spam " + std::to_string(i));
  CHECK(waitFor([&] { return a.chatContains("too fast"); }));
  // The connection stays open, only the extra messages are dropped.
  CHECK(a.core.state() == ConnState::Connected);
  int received = 0;
  for (const auto& l : a.core.chatLines()) {
    if (l.text.rfind("spam ", 0) == 0) received++;
  }
  std::cout << "  messages that got through out of 20: " << received << std::endl;
  CHECK(received >= 5 && received < 20);
}

TEST(server_full) {
  ServerConfig cfg = testConfig();
  cfg.maxUsers = 2;
  Server server(cfg);
  REQUIRE(server.start());
  TestClient a, b, c;
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b.connect(server, "Bojan"));
  c.core.connect(urlFor(server), "Cedo");
  CHECK(waitFor([&] { return c.core.state() == ConnState::Disconnected; }));
  CHECK_EQ(c.core.snapshot().lastError, proto::errorText(proto::ErrorCode::ServerFull));
}

TEST(ping_of_every_user) {
  // Each client reports its ping, and the server sends it to everyone (here every 300 ms).
  ServerConfig cfg = testConfig();
  cfg.pingBroadcastMs = 300;
  Server server(cfg);
  REQUIRE(server.start());
  TestClient a, b;
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b.connect(server, "Bojan"));
  uint16_t aId = a.core.snapshot().myId;
  uint16_t bId = b.core.snapshot().myId;

  // The first tick measures the ping, the second (2 s later) reports it to the server.
  auto start = std::chrono::steady_clock::now();
  bool ok = false;
  while (std::chrono::steady_clock::now() - start < 8s) {
    a.core.tick();
    b.core.tick();
    auto sa = a.core.snapshot();
    auto sb = b.core.snapshot();
    if (sa.pings.count(bId) && sb.pings.count(aId)) {
      ok = true;
      break;
    }
    std::this_thread::sleep_for(50ms);
  }
  CHECK(ok);
  auto sa = a.core.snapshot();
  CHECK(sa.pingMs >= 0);
  CHECK(sa.pings.count(bId) == 1);
  if (sa.pings.count(bId)) CHECK(sa.pings.at(bId) >= 0 && sa.pings.at(bId) < 1000);

  // When Bojan leaves, his ping disappears too.
  b.core.disconnect();
  CHECK(waitFor([&] { return a.core.snapshot().pings.count(bId) == 0; }, 3000ms));
}

TEST(idle_connection_closed) {
  // A client logs in and then "disappears" (does not even ping). The server must remove it.
  ServerConfig cfg = testConfig();
  cfg.idleTimeoutSec = 1;
  Server server(cfg);
  REQUIRE(server.start());
  RawClient ghost(urlFor(server));
  ghost.ws.sendBinary(proto::encode(proto::Hello{proto::kVersion, "Duh"}));
  CHECK(waitFor([&] { return server.userCount() == 1; }));
  CHECK(waitFor([&] { return ghost.closed.load(); }, 5000ms));
  CHECK(waitFor([&] { return server.userCount() == 0; }));

  // A real client pings every 2 s; with a 3 s timeout it must stay connected.
  ServerConfig cfg2 = testConfig();
  cfg2.idleTimeoutSec = 3;
  Server server2(cfg2);
  REQUIRE(server2.start());
  TestClient a;
  REQUIRE(a.connect(server2, "Ana"));
  for (int i = 0; i < 50; i++) {  // 5 seconds
    a.core.tick();
    std::this_thread::sleep_for(100ms);
  }
  CHECK(a.core.state() == ConnState::Connected);
}

TEST(port_in_use) {
  Server first(testConfig());
  REQUIRE(first.start());
  ServerConfig cfg = testConfig();
  cfg.port = first.port();
  Server second(cfg);
  CHECK(!second.start());
}

TEST(http_page_and_health) {
  Server server(testConfig());
  REQUIRE(server.start());
  ix::HttpClient http;
  std::string base = "http://127.0.0.1:" + std::to_string(server.port());
  auto args = http.createRequest();

  auto res = http.get(base + "/", args);
  CHECK_EQ(res->statusCode, 200);
  CHECK(res->body.find("Dormick") != std::string::npos);
  // The page is the web app built into the server: it speaks the protocol on /ws.
  CHECK(res->body.find("Dormick web client") != std::string::npos);
  CHECK(res->body.find("PROTOCOL_VERSION = " + std::to_string(int(proto::kVersion))) != std::string::npos);

  res = http.get(base + "/health", args);
  CHECK_EQ(res->statusCode, 200);
  CHECK(res->body.find("\"status\":\"ok\"") != std::string::npos);

  res = http.get(base + "/missing.html", args);
  CHECK_EQ(res->statusCode, 404);
}

TEST(security_headers) {
  Server server(testConfig());
  REQUIRE(server.start());
  ix::HttpClient http;
  auto res = http.get("http://127.0.0.1:" + std::to_string(server.port()) + "/", http.createRequest());
  CHECK_EQ(res->statusCode, 200);
  CHECK_EQ(res->headers["X-Content-Type-Options"], std::string("nosniff"));
  CHECK_EQ(res->headers["X-Frame-Options"], std::string("DENY"));
  CHECK(res->headers["Content-Security-Policy"].find("frame-ancestors 'none'") != std::string::npos);
  CHECK(res->headers["Permissions-Policy"].find("microphone=(self)") != std::string::npos);
}

TEST(too_many_connections_from_one_address) {
  ServerConfig cfg = testConfig();
  cfg.maxPerIp = 2;
  Server server(cfg);
  REQUIRE(server.start());
  RawClient a(urlFor(server)), b(urlFor(server));
  REQUIRE(a.open && b.open);
  RawClient c(urlFor(server));
  CHECK(waitFor([&] { return c.gotError(proto::ErrorCode::ServerFull); }));
  CHECK(waitFor([&] { return c.closed.load(); }));
  CHECK(!a.closed && !b.closed);
}

TEST(cloudflare_header_identifies_clients) {
  // Behind the tunnel every connection comes from 127.0.0.1; the real address is in CF-Connecting-IP.
  ServerConfig cfg = testConfig();
  cfg.maxPerIp = 1;
  Server server(cfg);
  REQUIRE(server.start());
  RawClient a(urlFor(server), {{"CF-Connecting-IP", "203.0.113.1"}});
  RawClient b(urlFor(server), {{"CF-Connecting-IP", "203.0.113.2"}});
  std::this_thread::sleep_for(300ms);
  CHECK(a.open && !a.closed);
  CHECK(b.open && !b.closed);
  RawClient c(urlFor(server), {{"CF-Connecting-IP", "203.0.113.1"}});
  CHECK(waitFor([&] { return c.gotError(proto::ErrorCode::ServerFull); }));
}

TEST(connection_without_login_closed) {
  // A connection that only pings and never logs in would hold a place forever.
  ServerConfig cfg = testConfig();
  cfg.loginTimeoutSec = 1;
  Server server(cfg);
  REQUIRE(server.start());
  RawClient raw(urlFor(server));
  REQUIRE(raw.open);
  auto end = std::chrono::steady_clock::now() + 4s;
  while (!raw.closed && std::chrono::steady_clock::now() < end) {
    raw.ws.sendBinary(proto::encode(proto::Ping{1, proto::kNoPing}));
    std::this_thread::sleep_for(200ms);
  }
  CHECK(raw.closed.load());
}

TEST(password_guessing_closes_connection) {
  ServerConfig cfg = testConfig();
  cfg.maxWrongPasswords = 3;
  Server server(cfg);
  REQUIRE(server.start());
  TestClient a;
  REQUIRE(a.connect(server, "Ana"));
  for (int i = 0; i < 3; i++) a.core.join(3, "guess" + std::to_string(i));
  CHECK(waitFor([&] { return a.chatContains("Too many wrong passwords"); }));
  CHECK(waitFor([&] { return a.core.state() != ConnState::Connected; }));
}

TEST(many_clients_at_once) {
  // 15 clients in the same channel, each sends 40 packets at the same time.
  // Each must get exactly 14 * 40 packets: nothing lost, nothing duplicated.
  Server server(testConfig());
  REQUIRE(server.start());
  const int N = 15, P = 40;
  std::vector<std::unique_ptr<TestClient>> clients;
  for (int i = 0; i < N; i++) {
    clients.emplace_back(new TestClient());
    REQUIRE(clients.back()->connect(server, "user" + std::to_string(i)));
    REQUIRE(clients.back()->joinAndWait(1));
  }
  CHECK(waitFor([&] {
    auto ch = findChannel(clients[0]->core.snapshot(), 1);
    return ch.id && ch.users.size() == N;
  }));

  std::vector<std::thread> threads;
  for (int i = 0; i < N; i++) {
    threads.emplace_back([&, i] {
      for (int s = 0; s < P; s++) {
        clients[i]->core.sendAudio(static_cast<uint16_t>(s), std::string(70, 'z'));
        std::this_thread::sleep_for(2ms);
      }
    });
  }
  for (auto& t : threads) t.join();

  bool all = waitFor([&] {
    for (auto& c : clients) {
      if (c->audioCount() != static_cast<std::size_t>((N - 1) * P)) return false;
    }
    return true;
  }, 10000ms);
  CHECK(all);
  if (!all) {
    for (auto& c : clients) std::cout << "  received: " << c->audioCount() << std::endl;
  }
}

TEST(full_audio_path_through_server) {
  // Ana "speaks" (a sine tone), everything goes through Opus and the server, Bojan's mixer plays it.
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a, b;
  VoiceMixer mixer(3);
  b.core.onAudio = [&](const proto::AudioOut& m) { mixer.push(m.sender, m.seq, m.opus); };
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b.connect(server, "Bojan"));
  REQUIRE(a.joinAndWait(1));
  REQUIRE(b.joinAndWait(1));

  OpusEnc enc;
  std::vector<float> pcm(960);
  for (int f = 0; f < 25; f++) {
    for (int i = 0; i < 960; i++) {
      pcm[i] = 0.5f * static_cast<float>(std::sin(2 * 3.14159265 * 440.0 * (f * 960 + i) / 48000.0));
    }
    std::string pkt;
    REQUIRE(enc.encode(pcm.data(), pkt));
    REQUIRE(a.core.sendAudio(static_cast<uint16_t>(f), pkt));
  }
  CHECK(waitFor([&] {
    auto st = mixer.stats();
    return !st.empty() && st[0].jitter.received == 25;
  }));
  std::vector<float> out(960 * 20);
  mixer.mix(out.data(), out.size());
  float level = levelDb(out.data() + 960 * 2, 960 * 15);
  std::cout << "  level at Bojan: " << level << " dB" << std::endl;
  // The tone is sent at about -9 dB; the listener's mixer brings every voice to one level.
  CHECK(std::fabs(level - VoiceLeveler::kTargetDb) < 3.0f);
  auto talking = mixer.talking();
  REQUIRE(talking.size() == 1);
  CHECK_EQ(talking[0], a.core.snapshot().myId);
}

int main() {
  initNetworking();
  int rc = testing::runAllTests();
  shutdownNetworking();
  return rc;
}
