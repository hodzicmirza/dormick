#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dormick {

struct ChannelConfig {
  uint8_t id = 0;
  std::string name;
  std::string password;   // empty = no password
  uint8_t maxUsers = 10;
};

struct ServerConfig {
  std::string bindAddress = "127.0.0.1";  // the Cloudflare Tunnel connects locally
  uint16_t port = 3000;                   // 0 = pick any free port (tests)
  std::string serverName = "Dormick";
  std::string webRoot;                    // folder with index.html; empty = built-in page
  std::size_t maxUsers = 64;
  int idleTimeoutSec = 30;                // close a connection that sends nothing for this long
  int pingBroadcastMs = 3000;             // how often to send everyone the ping of all users
  int loginTimeoutSec = 10;               // close a connection that does not log in within this time
  std::size_t maxPerIp = 5;               // most connections from one IP address
  int maxWrongPasswords = 5;              // wrong channel passwords before the connection is closed
  std::vector<ChannelConfig> channels;
  bool quiet = false;                     // no console output (tests)
};

// Channels when there is no file.
std::vector<ChannelConfig> defaultChannels();

// Reads the channel file. Format of one line:
//
//   id | name | password | max_users
//
// Empty lines and lines starting with # are skipped.
// Returns false and fills "error" if something is wrong.
bool loadChannelsFile(const std::string& path, std::vector<ChannelConfig>& out, std::string& error);
bool parseChannels(const std::string& text, std::vector<ChannelConfig>& out, std::string& error);

// Reads the command line arguments. Returns false if help should be printed
// (then "error" is empty) or if there was an error.
bool parseArgs(int argc, char** argv, ServerConfig& cfg, std::string& error);

const char* usageText();

}  // namespace dormick
