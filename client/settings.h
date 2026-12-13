#pragma once

#include <string>

namespace dormick {

// Postavke klijenta koje se pamte izmedju pokretanja.
// Cuvaju se kao obican tekstualni fajl "kljuc=vrijednost":
//   Linux:   ~/.config/dormick/postavke.txt
//   Windows: %APPDATA%\dormick\postavke.txt
//   macOS:   ~/Library/Application Support/dormick/postavke.txt
struct Settings {
  std::string server = "localhost:3000";
  std::string name;
  std::string inputDevice;    // ime uredjaja; prazno = podrazumijevani
  std::string outputDevice;
  float vadThresholdDb = -45.0f;
  float inputGain = 1.0f;
  float outputVolume = 1.0f;
  int theme = 0;              // 0 = klasicna siva, 1 = terminal
  bool micMuted = false;
  bool deafened = false;

  bool load();
  bool save() const;
  static std::string path();
};

}  // namespace dormick
