// Integracioni testovi: pravi server (na slucajnom portu) + pravi klijenti
// preko pravog WebSocket-a. Testira cijeli put poruke: klijent -> server -> klijent.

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

// Ceka dok uslov ne postane tacan (najvise "timeout").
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
  cfg.port = 0;  // bilo koji slobodan port
  cfg.quiet = true;
  cfg.serverName = "Test server";
  cfg.channels = {
      {1, "Glavni", "", 50},
      {2, "Igrice", "", 50},
      {3, "Tajni", "lozinka", 50},
      {4, "Mali", "", 1},
  };
  return cfg;
}

std::string urlFor(const Server& s) { return "ws://127.0.0.1:" + std::to_string(s.port()) + "/ws"; }

// Klijent za testove: ClientCore + brojac primljenih zvucnih paketa.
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

// Vraca KOPIJU kanala (id 0 ako ne postoji). Pokazivac u snapshot() bi
// pokazivao u privremeni objekat koji odmah nestaje.
proto::ChannelInfo findChannel(const Snapshot& s, int id) {
  for (const auto& c : s.channels) {
    if (c.id == id) return c;
  }
  return proto::ChannelInfo{};
}

// Sirovi WebSocket, za slanje neispravnih poruka mimo ClientCore-a.
struct RawClient {
  ix::WebSocket ws;
  std::atomic<bool> open{false};
  std::atomic<bool> closed{false};
  std::mutex m;
  std::vector<std::string> received;

  explicit RawClient(const std::string& url) {
    ws.setUrl(url);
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

TEST(prijava_i_stanje) {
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

TEST(ime_zauzeto_bez_obzira_na_velika_slova) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a, b;
  REQUIRE(a.connect(server, "Mirza"));
  b.core.connect(urlFor(server), "mirza");
  CHECK(waitFor([&] { return b.core.state() == ConnState::Disconnected; }));
  CHECK_EQ(b.core.snapshot().lastError, proto::errorText(proto::ErrorCode::NameTaken));
  CHECK_EQ(server.userCount(), 1u);
}

TEST(neispravno_ime_odbija_vec_klijent) {
  TestClient a;
  a.core.connect("ws://127.0.0.1:1/ws", "  ");
  CHECK(a.core.state() == ConnState::Disconnected);
  CHECK(!a.core.snapshot().lastError.empty());
}

TEST(server_odbija_neispravno_ime) {
  Server server(testConfig());
  REQUIRE(server.start());
  RawClient raw(urlFor(server));
  raw.ws.sendBinary(proto::encode(proto::Hello{proto::kVersion, std::string(30, 'x')}));
  CHECK(waitFor([&] { return raw.gotError(proto::ErrorCode::BadName); }));
  CHECK(waitFor([&] { return raw.closed.load(); }));
}

TEST(pogresna_verzija_protokola) {
  Server server(testConfig());
  REQUIRE(server.start());
  RawClient raw(urlFor(server));
  raw.ws.sendBinary(proto::encode(proto::Hello{99, "Ana"}));
  CHECK(waitFor([&] { return raw.gotError(proto::ErrorCode::BadVersion); }));
  CHECK(waitFor([&] { return raw.closed.load(); }));
}

TEST(ulazak_u_kanal_i_chat) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a, b, c;
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b.connect(server, "Bojan"));
  REQUIRE(c.connect(server, "Cedo"));
  REQUIRE(a.joinAndWait(1));
  REQUIRE(b.joinAndWait(1));
  REQUIRE(c.joinAndWait(2));

  // Svi vide da su Ana i Bojan u kanalu 1.
  CHECK(waitFor([&] {
    auto ch = findChannel(c.core.snapshot(), 1);
    return ch.id && ch.users.size() == 2;
  }));
  CHECK(a.chatContains("Bojan joined the channel"));

  a.core.sendChat("zdravo svima, šta ima?");
  CHECK(waitFor([&] { return b.chatContains("zdravo svima, šta ima?"); }));
  CHECK(waitFor([&] { return a.chatContains("zdravo svima, šta ima?"); }));  // i posiljalac dobije
  std::this_thread::sleep_for(100ms);
  CHECK(!c.chatContains("zdravo svima"));  // Cedo je u drugom kanalu

  // Ime posiljaoca stize uz poruku.
  bool found = false;
  for (const auto& l : b.core.chatLines()) {
    if (l.text == "zdravo svima, šta ima?" && l.who == "Ana") found = true;
  }
  CHECK(found);
}

TEST(chat_bez_kanala_se_ne_salje) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a;
  REQUIRE(a.connect(server, "Ana"));
  a.core.sendChat("ima li koga");
  CHECK(a.chatContains("Join a voice channel first"));
}

TEST(zvuk_ide_samo_drugima_u_istom_kanalu) {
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
  CHECK_EQ(a.audioCount(), 0u);  // ne dobijas svoj glas nazad
  CHECK_EQ(c.audioCount(), 0u);  // drugi kanal ne cuje

  std::lock_guard<std::mutex> lock(b.m);
  REQUIRE(b.audio.size() == 10);
  CHECK_EQ(b.audio[0].sender, anaId);  // server je upisao ko prica
  CHECK_EQ(b.audio[0].seq, 100);
  CHECK_EQ(b.audio[9].seq, 109);
  CHECK_EQ(b.audio[3].opus, std::string(60, static_cast<char>(103)));
}

TEST(zvuk_bez_kanala_se_ne_salje) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a;
  REQUIRE(a.connect(server, "Ana"));
  CHECK(!a.core.sendAudio(1, "abc"));
}

TEST(ugaseni_zvucnici_ne_dobijaju_zvuk) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a, b;
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b.connect(server, "Bojan"));
  REQUIRE(a.joinAndWait(1));
  REQUIRE(b.joinAndWait(1));
  b.core.setFlags(proto::kFlagDeafened);
  uint16_t bId = b.core.snapshot().myId;
  // Ana vidi da je Bojan ugasio zvucnike.
  CHECK(waitFor([&] {
    auto ch = findChannel(a.core.snapshot(), 1);
    if (!ch.id) return false;
    for (const auto& u : ch.users) {
      if (u.id == bId) return (u.flags & proto::kFlagDeafened) != 0;
    }
    return false;
  }));
  for (uint16_t s = 0; s < 5; s++) a.core.sendAudio(s, "zvuk");
  std::this_thread::sleep_for(200ms);
  CHECK_EQ(b.audioCount(), 0u);
}

TEST(kanal_sa_lozinkom) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a;
  REQUIRE(a.connect(server, "Ana"));
  a.core.join(3, "pogresna");
  CHECK(waitFor([&] { return a.chatContains("Wrong password"); }));
  CHECK_EQ(a.core.channel(), 0);
  CHECK(a.joinAndWait(3, "lozinka"));
  auto ch = findChannel(a.core.snapshot(), 3);
  REQUIRE(ch.id != 0);
  CHECK(ch.hasPassword);
}

TEST(pun_kanal_i_nepostojeci_kanal) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a, b;
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b.connect(server, "Bojan"));
  REQUIRE(a.joinAndWait(4));  // kanal 4 prima samo jednog
  b.core.join(4);
  CHECK(waitFor([&] { return b.chatContains("The channel is full"); }));
  b.core.join(200);
  CHECK(waitFor([&] { return b.chatContains("That channel does not exist"); }));
  CHECK_EQ(b.core.channel(), 0);
}

TEST(prelazak_iz_kanala_u_kanal_i_izlazak) {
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

TEST(roster_javlja_ko_je_u_mom_kanalu) {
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

TEST(odspajanje_azurira_ostale) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a;
  auto b = std::make_unique<TestClient>();
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b->connect(server, "Bojan"));
  REQUIRE(a.joinAndWait(1));
  REQUIRE(b->joinAndWait(1));
  b.reset();  // Bojan zatvara program
  CHECK(waitFor([&] {
    auto ch = findChannel(a.core.snapshot(), 1);
    return ch.id && ch.users.size() == 1;
  }));
  CHECK(waitFor([&] { return server.userCount() == 1; }));
  // Ime je ponovo slobodno.
  TestClient b2;
  CHECK(b2.connect(server, "Bojan"));
}

TEST(ping_mjeri_kasnjenje) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a;
  REQUIRE(a.connect(server, "Ana"));
  a.core.tick();
  CHECK(waitFor([&] { return a.core.snapshot().pingMs >= 0; }));
  std::cout << "  ping na localhost: " << a.core.snapshot().pingMs << " ms" << std::endl;
}

TEST(komanda_prije_prijave) {
  Server server(testConfig());
  REQUIRE(server.start());
  RawClient raw(urlFor(server));
  raw.ws.sendBinary(proto::encode(proto::Join{1, ""}));
  CHECK(waitFor([&] { return raw.gotError(proto::ErrorCode::NotLoggedIn); }));
  CHECK(waitFor([&] { return raw.closed.load(); }));
}

TEST(smece_ne_srusi_server) {
  Server server(testConfig());
  REQUIRE(server.start());
  {
    RawClient raw(urlFor(server));
    raw.ws.sendText("ovo nije binarna poruka");
    CHECK(waitFor([&] { return raw.closed.load(); }));
  }
  {
    RawClient raw(urlFor(server));
    raw.ws.sendBinary(std::string("\x83\xff\xff\xff", 4));  // klijent salje "State"?!
    CHECK(waitFor([&] { return raw.closed.load(); }));
  }
  {
    RawClient raw(urlFor(server));
    raw.ws.sendBinary(std::string(10000, 'a'));  // preko ogranicenja velicine
    CHECK(waitFor([&] { return raw.closed.load(); }));
  }
  {
    RawClient raw(urlFor(server));
    raw.ws.sendBinary(std::string("\x01", 1));  // skracen Hello
    CHECK(waitFor([&] { return raw.closed.load(); }));
  }
  // Server i dalje normalno radi.
  TestClient a;
  CHECK(a.connect(server, "Ana"));
  CHECK_EQ(server.userCount(), 1u);
}

TEST(previse_chat_poruka) {
  Server server(testConfig());
  REQUIRE(server.start());
  TestClient a;
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(a.joinAndWait(1));
  for (int i = 0; i < 20; i++) a.core.sendChat("spam " + std::to_string(i));
  CHECK(waitFor([&] { return a.chatContains("too fast"); }));
  // Veza ostaje otvorena, samo su visak poruke odbacene.
  CHECK(a.core.state() == ConnState::Connected);
  int received = 0;
  for (const auto& l : a.core.chatLines()) {
    if (l.text.rfind("spam ", 0) == 0) received++;
  }
  std::cout << "  od 20 poruka proslo: " << received << std::endl;
  CHECK(received >= 5 && received < 20);
}

TEST(server_pun) {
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

TEST(ping_svakog_korisnika) {
  // Svaki klijent javlja svoj ping, a server ga salje svima (ovdje svakih 300 ms).
  ServerConfig cfg = testConfig();
  cfg.pingBroadcastMs = 300;
  Server server(cfg);
  REQUIRE(server.start());
  TestClient a, b;
  REQUIRE(a.connect(server, "Ana"));
  REQUIRE(b.connect(server, "Bojan"));
  uint16_t aId = a.core.snapshot().myId;
  uint16_t bId = b.core.snapshot().myId;

  // Prvi tick izmjeri ping, drugi (2 s kasnije) ga javi serveru.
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

  // Kad Bojan ode, nestane i njegov ping.
  b.core.disconnect();
  CHECK(waitFor([&] { return a.core.snapshot().pings.count(bId) == 0; }, 3000ms));
}

TEST(neaktivna_veza_se_zatvara) {
  // Klijent se prijavi i onda "nestane" (ne salje ni ping). Server ga mora izbaciti.
  ServerConfig cfg = testConfig();
  cfg.idleTimeoutSec = 1;
  Server server(cfg);
  REQUIRE(server.start());
  RawClient ghost(urlFor(server));
  ghost.ws.sendBinary(proto::encode(proto::Hello{proto::kVersion, "Duh"}));
  CHECK(waitFor([&] { return server.userCount() == 1; }));
  CHECK(waitFor([&] { return ghost.closed.load(); }, 5000ms));
  CHECK(waitFor([&] { return server.userCount() == 0; }));

  // Pravi klijent salje ping svake 2 s; sa timeoutom od 3 s mora ostati spojen.
  ServerConfig cfg2 = testConfig();
  cfg2.idleTimeoutSec = 3;
  Server server2(cfg2);
  REQUIRE(server2.start());
  TestClient a;
  REQUIRE(a.connect(server2, "Ana"));
  for (int i = 0; i < 50; i++) {  // 5 sekundi
    a.core.tick();
    std::this_thread::sleep_for(100ms);
  }
  CHECK(a.core.state() == ConnState::Connected);
}

TEST(port_zauzet) {
  Server first(testConfig());
  REQUIRE(first.start());
  ServerConfig cfg = testConfig();
  cfg.port = first.port();
  Server second(cfg);
  CHECK(!second.start());
}

TEST(http_stranica_i_health) {
  Server server(testConfig());
  REQUIRE(server.start());
  ix::HttpClient http;
  std::string base = "http://127.0.0.1:" + std::to_string(server.port());
  auto args = http.createRequest();

  auto res = http.get(base + "/", args);
  CHECK_EQ(res->statusCode, 200);
  CHECK(res->body.find("Dormick") != std::string::npos);

  res = http.get(base + "/health", args);
  CHECK_EQ(res->statusCode, 200);
  CHECK(res->body.find("\"status\":\"ok\"") != std::string::npos);

  res = http.get(base + "/nepostoji.html", args);
  CHECK_EQ(res->statusCode, 404);
}

TEST(mnogo_klijenata_istovremeno) {
  // 15 klijenata u istom kanalu, svaki posalje 40 paketa u isto vrijeme.
  // Svaki mora dobiti tacno 14 * 40 paketa: nista izgubljeno, nista duplo.
  Server server(testConfig());
  REQUIRE(server.start());
  const int N = 15, P = 40;
  std::vector<std::unique_ptr<TestClient>> clients;
  for (int i = 0; i < N; i++) {
    clients.emplace_back(new TestClient());
    REQUIRE(clients.back()->connect(server, "korisnik" + std::to_string(i)));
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
    for (auto& c : clients) std::cout << "  primljeno: " << c->audioCount() << std::endl;
  }
}

TEST(cijeli_put_zvuka_opus_kroz_server) {
  // Ana "prica" (sinusni ton), sve ide kroz Opus i server, Bojanov mikser ga pusti.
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
  std::cout << "  nivo kod Bojana: " << level << " dB" << std::endl;
  CHECK(level > -15.0f);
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
