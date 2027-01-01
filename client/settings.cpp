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
  // Create each folder level in turn (like "mkdir -p").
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
  return configDir() + "\\settings.txt";
#else
  return configDir() + "/settings.txt";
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
  if (kv.count("name")) name = kv["name"];
  if (kv.count("input_device")) inputDevice = kv["input_device"];
  if (kv.count("output_device")) outputDevice = kv["output_device"];
  if (kv.count("vad_threshold")) vadThresholdDb = toFloat(kv["vad_threshold"], vadThresholdDb);
  if (kv.count("mic_gain")) inputGain = toFloat(kv["mic_gain"], inputGain);
  if (kv.count("volume")) outputVolume = toFloat(kv["volume"], outputVolume);
  if (kv.count("same_loudness")) leveling = kv["same_loudness"] != "0";
  if (kv.count("theme")) theme = kv["theme"] == "1" ? 1 : 0;
  if (kv.count("mic_muted")) micMuted = kv["mic_muted"] == "1";
  if (kv.count("deafened")) deafened = kv["deafened"] == "1";
  return true;
}

bool Settings::save() const {
  makeDirs(configDir());
  std::ofstream f(path());
  if (!f) return false;
  f << "# Dormick settings\n";
  f << "server=" << server << "\n";
  f << "name=" << name << "\n";
  f << "input_device=" << inputDevice << "\n";
  f << "output_device=" << outputDevice << "\n";
  f << "vad_threshold=" << vadThresholdDb << "\n";
  f << "mic_gain=" << inputGain << "\n";
  f << "volume=" << outputVolume << "\n";
  f << "same_loudness=" << (leveling ? 1 : 0) << "\n";
  f << "theme=" << theme << "\n";
  f << "mic_muted=" << (micMuted ? 1 : 0) << "\n";
  f << "deafened=" << (deafened ? 1 : 0) << "\n";
  return static_cast<bool>(f);
}

}  // namespace dormick
