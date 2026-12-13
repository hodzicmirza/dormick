#include "settings.h"

#include <cstdlib>
#include <fstream>
#include <map>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

namespace dormick {

namespace {

std::string configDir() {
#ifdef _WIN32
  const char* appdata = std::getenv("APPDATA");
  return std::string(appdata ? appdata : ".") + "\\dormick";
#elif defined(__APPLE__)
  const char* home = std::getenv("HOME");
  return std::string(home ? home : ".") + "/Library/Application Support/dormick";
#else
  const char* xdg = std::getenv("XDG_CONFIG_HOME");
  if (xdg && *xdg) return std::string(xdg) + "/dormick";
  const char* home = std::getenv("HOME");
  return std::string(home ? home : ".") + "/.config/dormick";
#endif
}

void makeDirs(const std::string& dir) {
  // Napravi svaki nivo foldera redom (kao "mkdir -p").
  for (std::size_t i = 1; i <= dir.size(); i++) {
    if (i == dir.size() || dir[i] == '/' || dir[i] == '\\') {
      std::string part = dir.substr(0, i);
#ifdef _WIN32
      _mkdir(part.c_str());
#else
      mkdir(part.c_str(), 0755);
#endif
    }
  }
}

float toFloat(const std::string& s, float def) {
  try {
    return std::stof(s);
  } catch (...) {
    return def;
  }
}

}  // namespace

std::string Settings::path() {
#ifdef _WIN32
  return configDir() + "\\postavke.txt";
#else
  return configDir() + "/postavke.txt";
#endif
}

bool Settings::load() {
  std::ifstream f(path());
  if (!f) return false;
  std::map<std::string, std::string> kv;
  std::string line;
  while (std::getline(f, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::size_t eq = line.find('=');
    if (eq == std::string::npos || line[0] == '#') continue;
    kv[line.substr(0, eq)] = line.substr(eq + 1);
  }
  if (kv.count("server")) server = kv["server"];
  if (kv.count("ime")) name = kv["ime"];
  if (kv.count("mikrofon")) inputDevice = kv["mikrofon"];
  if (kv.count("zvucnici")) outputDevice = kv["zvucnici"];
  if (kv.count("vad_prag")) vadThresholdDb = toFloat(kv["vad_prag"], vadThresholdDb);
  if (kv.count("pojacanje")) inputGain = toFloat(kv["pojacanje"], inputGain);
  if (kv.count("glasnoca")) outputVolume = toFloat(kv["glasnoca"], outputVolume);
  if (kv.count("tema")) theme = kv["tema"] == "1" ? 1 : 0;
  if (kv.count("mikrofon_ugasen")) micMuted = kv["mikrofon_ugasen"] == "1";
  if (kv.count("zvucnici_ugaseni")) deafened = kv["zvucnici_ugaseni"] == "1";
  return true;
}

bool Settings::save() const {
  makeDirs(configDir());
  std::ofstream f(path());
  if (!f) return false;
  f << "# Dormick postavke\n";
  f << "server=" << server << "\n";
  f << "ime=" << name << "\n";
  f << "mikrofon=" << inputDevice << "\n";
  f << "zvucnici=" << outputDevice << "\n";
  f << "vad_prag=" << vadThresholdDb << "\n";
  f << "pojacanje=" << inputGain << "\n";
  f << "glasnoca=" << outputVolume << "\n";
  f << "tema=" << theme << "\n";
  f << "mikrofon_ugasen=" << (micMuted ? 1 : 0) << "\n";
  f << "zvucnici_ugaseni=" << (deafened ? 1 : 0) << "\n";
  return static_cast<bool>(f);
}

}  // namespace dormick
