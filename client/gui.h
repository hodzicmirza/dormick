#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "audio_engine.h"
#include "client_state.h"
#include "settings.h"
#include "voice_mixer.h"

namespace dormick {

// Cijeli prozor klijenta. Crta se iznova svaki frame (Dear ImGui je
// "immediate mode": nema objekata za dugmad, samo funkcije koje crtaju).
class App {
 public:
  App();
  ~App();

  void init();        // ucita postavke i pokrene zvuk
  void frame();       // nacrtaj jedan frame
  void shutdown();    // sacuvaj postavke, ugasi zvuk i mrezu

  bool wantsQuit() const { return quit_; }
  int theme() const { return settings_.theme; }
  void applyTheme();

 private:
  void drawMenuBar();
  void drawConnectScreen(const Snapshot& s);
  void drawMainScreen(const Snapshot& s);
  void drawToolbar(const Snapshot& s);
  void drawChannelTree(const Snapshot& s);
  void drawChat(const Snapshot& s);
  void drawStatusBar(const Snapshot& s);
  void drawPasswordPopup();
  void drawSettingsWindow();
  void drawStatsWindow(const Snapshot& s);
  void drawAboutWindow();

  void doConnect();
  void requestJoin(const proto::ChannelInfo& ch);
  void updateFlags();
  void restartAudio();
  int deviceIndexByName(const std::vector<AudioEngine::Device>& list, const std::string& name) const;

  Settings settings_;
  ClientCore core_;
  VoiceMixer mixer_;
  AudioEngine audio_;

  char serverBuf_[256] = {};
  char nameBuf_[64] = {};
  char chatBuf_[600] = {};
  char passwordBuf_[64] = {};
  int pendingJoin_ = -1;
  bool openPasswordPopup_ = false;
  bool focusChat_ = false;

  std::vector<ChatLine> chatCache_;
  uint64_t chatVersion_ = ~0ull;
  bool scrollChat_ = false;

  std::vector<uint16_t> talking_;
  bool showSettings_ = false;
  bool showStats_ = false;
  bool showAbout_ = false;
  bool quit_ = false;
  std::string audioStatus_;
};

}  // namespace dormick
