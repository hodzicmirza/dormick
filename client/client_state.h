#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "connection.h"
#include "protocol.h"

namespace dormick {

enum class ConnState {
  Disconnected,
  Connecting,   // TCP/TLS/WebSocket se uspostavlja
  LoggingIn,    // poslali smo Hello, cekamo Welcome
  Connected,
};

struct ChatLine {
  enum class Kind { User, System, Error };
  std::string time;   // "14:05"
  std::string who;    // ime posiljaoca (prazno za sistemske poruke)
  std::string text;
  Kind kind = Kind::User;
};

// Kopija stanja koju GUI uzima svaki frame (da ne drzi mutex dok crta).
struct Snapshot {
  ConnState state = ConnState::Disconnected;
  std::string url;
  std::string serverName;
  std::string myName;
  uint16_t myId = 0;
  int channel = 0;  // 0 = predvorje
  std::vector<proto::ChannelInfo> channels;
  std::vector<proto::UserInfo> lobby;
  std::string lastError;
  int pingMs = -1;                  // moj ping (mjerim ga sam)
  std::map<uint16_t, int> pings;    // ping ostalih: ID korisnika -> ms (od servera)
};

// Pretvara ono sto korisnik upise u pravu WebSocket adresu:
//   dormick.primjer.com     -> wss://dormick.primjer.com/ws
//   localhost:3000          -> ws://localhost:3000/ws
//   192.168.1.10:3000       -> ws://192.168.1.10:3000/ws
//   ws://nesto:3000/ws      -> ostaje isto
// https:// i http:// se pretvaraju u wss:// i ws://.
std::string normalizeServerUrl(const std::string& input);

// Jezgro klijenta: mreza + stanje servera. Nema GUI ni zvuka,
// pa ga koriste i testovi.
class ClientCore {
 public:
  ClientCore();
  ~ClientCore();

  // Poziva se iz mrezne niti za svaki primljeni zvucni paket.
  std::function<void(const proto::AudioOut&)> onAudio;
  // Poziva se kad se promijeni ko je sa mnom u kanalu (ID-evi ostalih).
  std::function<void(const std::vector<uint16_t>&)> onRoster;

  void connect(const std::string& serverInput, const std::string& name);
  void disconnect();

  void join(uint8_t channelId, const std::string& password = "");
  void leave();
  void sendChat(const std::string& text);
  // Vraca true ako je paket poslan (moramo biti u kanalu).
  bool sendAudio(uint16_t seq, const std::string& opus);
  void setFlags(uint8_t flags);

  // Zvati redovno (npr. svaki frame): salje ping svake 2 sekunde.
  void tick();

  Snapshot snapshot() const;
  ConnState state() const;
  int channel() const;

  // Chat: GUI kopira linije samo kad se verzija promijeni.
  uint64_t chatVersion() const;
  std::vector<ChatLine> chatLines() const;
  void addSystemLine(const std::string& text, ChatLine::Kind kind = ChatLine::Kind::System);

 private:
  void handleOpen();
  void handleMessage(const std::string& data, bool binary);
  void handleClose(const std::string& reason);
  void addLineLocked(const std::string& who, const std::string& text, ChatLine::Kind kind);
  void sendRaw(const std::string& msg);

  Connection conn_;
  mutable std::mutex mtx_;
  Snapshot snap_;
  std::string pendingName_;
  std::deque<ChatLine> chat_;
  uint64_t chatVersion_ = 0;
  uint8_t flags_ = 0;
  std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
  std::chrono::steady_clock::time_point lastPing_{};
};

const char* connStateText(ConnState s);

}  // namespace dormick
