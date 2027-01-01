#pragma once

#include <string>

namespace dormick {

// Client settings that are kept between runs.
// Stored as a plain text file "key=value":
//   Linux:   ~/.config/dormick/settings.txt
//   Windows: %APPDATA%\dormick\settings.txt
//   macOS:   ~/Library/Application Support/dormick/settings.txt
struct Settings {
  std::string server = "dormick.hodzicmirza.com";  // the official Dormick server
  std::string name;
  std::string inputDevice;    // device name; empty = default
  std::string outputDevice;
  float vadThresholdDb = -45.0f;
  float inputGain = 1.0f;
  float outputVolume = 1.0f;
  bool leveling = true;       // same loudness for everyone in the channel
  int theme = 0;              // 0 = light, 1 = dark
  bool micMuted = false;
  bool deafened = false;

  bool load();
  bool save() const;
  static std::string path();
};

}  // namespace dormick
