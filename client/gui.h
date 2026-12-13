#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "audio_engine.h"
#include "client_state.h"
#include "imgui.h"
#include "settings.h"
#include "voice_mixer.h"

namespace dormick {

// Fontovi koje main.cpp ucita (svi imaju i ikonice, vidi icons.h).
struct Fonts {
  ImFont* regular = nullptr;
  ImFont* bold = nullptr;
  ImFont* small = nullptr;      // vrijeme poruke, sitni natpisi
  ImFont* smallBold = nullptr;  // naslovi grupa ("VOICE CHANNELS")
  ImFont* icons = nullptr;      // vece ikonice na dugmadi
  ImFont* title = nullptr;      // logo
  float scale = 1.0f;           // za ekrane sa vecom gustinom piksela
};

// Boje jedne teme.
struct Palette {
  ImU32 topBar, topBarText, topBarDim;
  ImU32 bg, sidebar, panel, chat, input, border;
  ImU32 text, dim, header, hover, selected;
  ImU32 accent, accentHover, accentText;
  ImU32 green, red, yellow;
};

// Cijeli prozor klijenta. Crta se iznova svaki frame (Dear ImGui je
// "immediate mode": nema objekata za dugmad, samo funkcije koje crtaju).
class App {
 public:
  App();
  ~App();

  void init(const Fonts& fonts);  // ucita postavke i pokrene zvuk
  void frame();                   // nacrtaj jedan frame
  void shutdown();                // sacuvaj postavke, ugasi zvuk i mrezu

  bool wantsQuit() const { return quit_; }
  void applyTheme();

 private:
  // Ekrani i dijelovi ekrana
  void drawTopBar(const Snapshot& s);
  void drawConnectScreen(const Snapshot& s);
  void drawSidebar(const Snapshot& s);
  void drawChannelList(const Snapshot& s);
  void drawUserRow(const Snapshot& s, const proto::UserInfo& u, float indent);
  void drawVoicePanel(const Snapshot& s);
  void drawUserPanel(const Snapshot& s);
  void drawChat(const Snapshot& s);
  void drawPasswordPopup();
  void drawSettingsWindow();
  void drawStatsWindow(const Snapshot& s);
  void drawAboutWindow();

  // Pomocne za crtanje
  float px(float v) const { return v * fonts_.scale; }
  bool iconButton(const char* id, const char* icon, const char* tooltip, ImU32 color, bool slashed = false,
                  float size = 32);
  void avatar(ImVec2 center, float radius, const std::string& name, bool speaking, ImU32 ringBg);
  ImU32 pingColor(int ms) const;
  int pingOf(const Snapshot& s, uint16_t id) const;
  bool isTalking(const Snapshot& s, uint16_t id) const;
  std::string channelName(const Snapshot& s, int id) const;

  // Akcije
  void doConnect();
  void requestJoin(const proto::ChannelInfo& ch);
  void toggleMute();
  void toggleDeafen();
  void updateFlags();
  void restartAudio();
  int deviceIndexByName(const std::vector<AudioEngine::Device>& list, const std::string& name) const;

  Fonts fonts_;
  Palette pal_{};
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
