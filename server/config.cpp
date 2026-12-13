#include "config.h"

#include <fstream>
#include <set>
#include <sstream>

#include "protocol.h"

namespace dormick {

namespace {

std::string trim(const std::string& s) {
  std::size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return "";
  std::size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

bool toInt(const std::string& s, long min, long max, long& out) {
  if (s.empty()) return false;
  std::size_t used = 0;
  try {
    out = std::stol(s, &used);
  } catch (...) {
    return false;
  }
  return used == s.size() && out >= min && out <= max;
}

}  // namespace

std::vector<ChannelConfig> defaultChannels() {
  return {
      {1, "Glavni kanal", "", 20},
      {2, "Igrice", "", 10},
      {3, "AFK", "", 20},
  };
}

bool parseChannels(const std::string& text, std::vector<ChannelConfig>& out, std::string& error) {
  out.clear();
  std::set<int> ids;
  std::istringstream in(text);
  std::string line;
  int lineNo = 0;

  while (std::getline(in, line)) {
    lineNo++;
    std::string t = trim(line);
    if (t.empty() || t[0] == '#') continue;

    std::vector<std::string> parts;
    std::stringstream ss(t);
    std::string part;
    while (std::getline(ss, part, '|')) parts.push_back(trim(part));
    if (!t.empty() && t.back() == '|') parts.push_back("");

    std::string where = "linija " + std::to_string(lineNo) + ": ";
    if (parts.size() < 2 || parts.size() > 4) {
      error = where + "ocekujem 'id | naziv | lozinka | max'";
      return false;
    }

    ChannelConfig c;
    long v = 0;
    if (!toInt(parts[0], 1, 255, v)) {
      error = where + "id mora biti broj od 1 do 255";
      return false;
    }
    c.id = static_cast<uint8_t>(v);
    if (ids.count(c.id)) {
      error = where + "id " + parts[0] + " se ponavlja";
      return false;
    }
    ids.insert(c.id);

    c.name = parts[1];
    if (c.name.empty() || c.name.size() > proto::kMaxChannelName || !proto::isValidUtf8(c.name)) {
      error = where + "naziv kanala mora imati 1-32 bajta";
      return false;
    }

    if (parts.size() >= 3) c.password = parts[2];
    if (c.password.size() > proto::kMaxPassword) {
      error = where + "lozinka je preduga (najvise 32)";
      return false;
    }

    if (parts.size() == 4 && !parts[3].empty()) {
      if (!toInt(parts[3], 1, 255, v)) {
        error = where + "max korisnika mora biti broj od 1 do 255";
        return false;
      }
      c.maxUsers = static_cast<uint8_t>(v);
    }
    out.push_back(c);
  }

  if (out.empty()) {
    error = "nema nijednog kanala";
    return false;
  }
  if (out.size() > 200) {
    error = "previse kanala (najvise 200)";
    return false;
  }
  return true;
}

bool loadChannelsFile(const std::string& path, std::vector<ChannelConfig>& out, std::string& error) {
  std::ifstream f(path);
  if (!f) {
    error = "ne mogu otvoriti fajl " + path;
    return false;
  }
  std::stringstream ss;
  ss << f.rdbuf();
  if (!parseChannels(ss.str(), out, error)) {
    error = path + ", " + error;
    return false;
  }
  return true;
}

const char* usageText() {
  return
      "Upotreba: dormick_server [opcije]\n"
      "\n"
      "  --port N          port na kojem server slusa (default 3000)\n"
      "  --bind ADRESA     adresa na kojoj slusa (default 127.0.0.1;\n"
      "                    0.0.0.0 ako se klijenti spajaju direktno u LAN-u)\n"
      "  --kanali FAJL     fajl sa listom kanala (vidi deploy/kanali.txt)\n"
      "  --web FOLDER      folder sa index.html za web stranicu\n"
      "  --ime NAZIV       naziv servera koji klijenti vide\n"
      "  --max N           najveci broj korisnika (default 64)\n"
      "  --timeout S       zatvori vezu koja S sekundi ne posalje nista (default 30)\n"
      "  --tiho            ne ispisuj dogadjaje u konzolu\n"
      "  --pomoc           ova poruka\n";
}

bool parseArgs(int argc, char** argv, ServerConfig& cfg, std::string& error) {
  cfg.channels = defaultChannels();
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto value = [&](std::string& out) -> bool {
      if (i + 1 >= argc) {
        error = "opcija " + a + " trazi vrijednost";
        return false;
      }
      out = argv[++i];
      return true;
    };

    std::string v;
    long n = 0;
    if (a == "--pomoc" || a == "--help" || a == "-h") {
      error.clear();
      return false;
    } else if (a == "--port") {
      if (!value(v)) return false;
      if (!toInt(v, 0, 65535, n)) { error = "neispravan port: " + v; return false; }
      cfg.port = static_cast<uint16_t>(n);
    } else if (a == "--bind") {
      if (!value(cfg.bindAddress)) return false;
    } else if (a == "--kanali") {
      if (!value(v)) return false;
      if (!loadChannelsFile(v, cfg.channels, error)) return false;
    } else if (a == "--web") {
      if (!value(cfg.webRoot)) return false;
    } else if (a == "--ime") {
      if (!value(cfg.serverName)) return false;
      if (cfg.serverName.empty() || cfg.serverName.size() > 64) { error = "naziv servera 1-64 znaka"; return false; }
    } else if (a == "--max") {
      if (!value(v)) return false;
      if (!toInt(v, 1, 1000, n)) { error = "--max mora biti 1-1000"; return false; }
      cfg.maxUsers = static_cast<std::size_t>(n);
    } else if (a == "--timeout") {
      if (!value(v)) return false;
      if (!toInt(v, 5, 3600, n)) { error = "--timeout mora biti 5-3600 sekundi"; return false; }
      cfg.idleTimeoutSec = static_cast<int>(n);
    } else if (a == "--tiho") {
      cfg.quiet = true;
    } else {
      error = "nepoznata opcija: " + a;
      return false;
    }
  }
  return true;
}

}  // namespace dormick
