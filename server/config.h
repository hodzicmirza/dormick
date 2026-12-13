#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dormick {

struct ChannelConfig {
  uint8_t id = 0;
  std::string name;
  std::string password;   // prazno = bez lozinke
  uint8_t maxUsers = 10;
};

struct ServerConfig {
  std::string bindAddress = "127.0.0.1";  // Cloudflare tunel se spaja lokalno
  uint16_t port = 3000;                   // 0 = izaberi bilo koji slobodan port (testovi)
  std::string serverName = "Dormick";
  std::string webRoot;                    // folder sa index.html; prazno = ugradjena stranica
  std::size_t maxUsers = 64;
  int idleTimeoutSec = 30;                // zatvori vezu koja ovoliko dugo ne posalje nista
  int pingBroadcastMs = 3000;             // koliko cesto svima slati ping svih korisnika
  std::vector<ChannelConfig> channels;
  bool quiet = false;                     // bez ispisa u konzolu (testovi)
};

// Kanali kad nema fajla.
std::vector<ChannelConfig> defaultChannels();

// Cita fajl sa kanalima. Format jedne linije:
//
//   id | name | password | max_users
//
// Prazne linije i linije koje pocinju sa # se preskacu.
// Vraca false i popunjava "error" ako nesto nije u redu.
bool loadChannelsFile(const std::string& path, std::vector<ChannelConfig>& out, std::string& error);
bool parseChannels(const std::string& text, std::vector<ChannelConfig>& out, std::string& error);

// Cita argumente komandne linije. Vraca false ako treba ispisati pomoc
// (tada je "error" prazan) ili ako je doslo do greske.
bool parseArgs(int argc, char** argv, ServerConfig& cfg, std::string& error);

const char* usageText();

}  // namespace dormick
