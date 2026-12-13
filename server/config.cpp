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
      {1, "General", "", 20},
      {2, "Gaming", "", 10},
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

    std::string where = "line " + std::to_string(lineNo) + ": ";
    if (parts.size() < 2 || parts.size() > 4) {
      error = where + "expected 'id | name | password | max'";
      return false;
    }

    ChannelConfig c;
    long v = 0;
    if (!toInt(parts[0], 1, 255, v)) {
      error = where + "id must be a number from 1 to 255";
      return false;
    }
    c.id = static_cast<uint8_t>(v);
    if (ids.count(c.id)) {
      error = where + "id " + parts[0] + " is used twice";
      return false;
    }
    ids.insert(c.id);

    c.name = parts[1];
    if (c.name.empty() || c.name.size() > proto::kMaxChannelName || !proto::isValidUtf8(c.name)) {
      error = where + "channel name must be 1-32 bytes";
      return false;
    }

    if (parts.size() >= 3) c.password = parts[2];
    if (c.password.size() > proto::kMaxPassword) {
      error = where + "password is too long (max 32)";
      return false;
    }

    if (parts.size() == 4 && !parts[3].empty()) {
      if (!toInt(parts[3], 1, 255, v)) {
        error = where + "max users must be a number from 1 to 255";
        return false;
      }
      c.maxUsers = static_cast<uint8_t>(v);
    }
    out.push_back(c);
  }

  if (out.empty()) {
    error = "no channels defined";
    return false;
  }
  if (out.size() > 200) {
    error = "too many channels (max 200)";
    return false;
  }
  return true;
}

bool loadChannelsFile(const std::string& path, std::vector<ChannelConfig>& out, std::string& error) {
  std::ifstream f(path);
  if (!f) {
    error = "cannot open file " + path;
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
      "Usage: dormick_server [options]\n"
      "\n"
      "  --port N          port to listen on (default 3000)\n"
      "  --bind ADDRESS    address to listen on (default 127.0.0.1;\n"
      "                    use 0.0.0.0 if clients connect directly over the LAN)\n"
      "  --channels FILE   file with the channel list (see deploy/channels.txt)\n"
      "  --web DIR         directory with index.html for the web page\n"
      "  --name NAME       server name shown to clients\n"
      "  --max N           maximum number of users (default 64)\n"
      "  --timeout S       close connections silent for S seconds (default 30)\n"
      "  --max-per-ip N    most connections from one IP address (default 5)\n"
      "  --quiet           do not print events to the console\n"
      "  --help            show this message\n";
}

bool parseArgs(int argc, char** argv, ServerConfig& cfg, std::string& error) {
  cfg.channels = defaultChannels();
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto value = [&](std::string& out) -> bool {
      if (i + 1 >= argc) {
        error = "option " + a + " needs a value";
        return false;
      }
      out = argv[++i];
      return true;
    };

    std::string v;
    long n = 0;
    if (a == "--help" || a == "-h") {
      error.clear();
      return false;
    } else if (a == "--port") {
      if (!value(v)) return false;
      if (!toInt(v, 0, 65535, n)) { error = "invalid port: " + v; return false; }
      cfg.port = static_cast<uint16_t>(n);
    } else if (a == "--bind") {
      if (!value(cfg.bindAddress)) return false;
    } else if (a == "--channels") {
      if (!value(v)) return false;
      if (!loadChannelsFile(v, cfg.channels, error)) return false;
    } else if (a == "--web") {
      if (!value(cfg.webRoot)) return false;
    } else if (a == "--name") {
      if (!value(cfg.serverName)) return false;
      if (cfg.serverName.empty() || cfg.serverName.size() > 64) { error = "server name must be 1-64 characters"; return false; }
    } else if (a == "--max") {
      if (!value(v)) return false;
      if (!toInt(v, 1, 1000, n)) { error = "--max must be 1-1000"; return false; }
      cfg.maxUsers = static_cast<std::size_t>(n);
    } else if (a == "--max-per-ip") {
      if (!value(v)) return false;
      if (!toInt(v, 1, 1000, n)) { error = "--max-per-ip must be 1-1000"; return false; }
      cfg.maxPerIp = static_cast<std::size_t>(n);
    } else if (a == "--timeout") {
      if (!value(v)) return false;
      if (!toInt(v, 5, 3600, n)) { error = "--timeout must be 5-3600 seconds"; return false; }
      cfg.idleTimeoutSec = static_cast<int>(n);
    } else if (a == "--quiet") {
      cfg.quiet = true;
    } else {
      error = "unknown option: " + a;
      return false;
    }
  }
  return true;
}

}  // namespace dormick
