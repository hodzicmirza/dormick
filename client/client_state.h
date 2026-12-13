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
  Connecting,   // TCP/TLS/WebSocket is being set up
  LoggingIn,    // we sent Hello, waiting for Welcome
  Connected,
};

struct ChatLine {
  enum class Kind { User, System, Error };
  std::string time;   // "14:05"
  std::string who;    // sender name (empty for system messages)
  std::string text;
  Kind kind = Kind::User;
};

// A copy of the state the GUI takes every frame (so it does not hold the mutex while drawing).
struct Snapshot {
  ConnState state = ConnState::Disconnected;
  std::string url;
  std::string serverName;
  std::string myName;
  uint16_t myId = 0;
  int channel = 0;  // 0 = lobby
  std::vector<proto::ChannelInfo> channels;
  std::vector<proto::UserInfo> lobby;
  std::string lastError;
  int pingMs = -1;                  // my ping (I measure it myself)
  std::map<uint16_t, int> pings;    // ping of the others: user ID -> ms (from the server)
};

// Turns what the user types into a real WebSocket URL:
//   dormick.example.com     -> wss://dormick.example.com/ws
//   localhost:3000          -> ws://localhost:3000/ws
//   192.168.1.10:3000       -> ws://192.168.1.10:3000/ws
//   ws://something:3000/ws  -> stays the same
// https:// and http:// become wss:// and ws://.
std::string normalizeServerUrl(const std::string& input);

// Client core: network + server state. No GUI and no audio,
// so the tests use it too.
class ClientCore {
 public:
  ClientCore();
  ~ClientCore();

  // Called from the network thread for every received audio packet.
  std::function<void(const proto::AudioOut&)> onAudio;
  // Called when who is with me in the channel changes (IDs of the others).
  std::function<void(const std::vector<uint16_t>&)> onRoster;

  void connect(const std::string& serverInput, const std::string& name);
  void disconnect();

  void join(uint8_t channelId, const std::string& password = "");
  void leave();
  void sendChat(const std::string& text);
  // Returns true if the packet was sent (we must be in a channel).
  bool sendAudio(uint16_t seq, const std::string& opus);
  void setFlags(uint8_t flags);

  // Call regularly (e.g. every frame): sends a ping every 2 seconds.
  void tick();

  Snapshot snapshot() const;
  ConnState state() const;
  int channel() const;

  // Chat: the GUI copies the lines only when the version changes.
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
