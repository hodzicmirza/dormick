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
  ImFont* small = nullptr;      // statusna traka, sitni natpisi
  ImFont* smallBold = nullptr;
  ImFont* icons = nullptr;      // vece ikonice na traci sa alatima
  ImFont* title = nullptr;      // logo u zaglavlju info panela
  float scale = 1.0f;           // za ekrane sa vecom gustinom piksela
};

// Boje jedne teme. Izgled je "klasicni" (kao stari desktop programi iz
// 2000-ih): ispupcena dugmad i udubljeni paneli se crtaju sa dvije linije,
// svijetlom (hi) i tamnom (shadow).
struct Palette {
  ImU32 face, faceDark;        // pozadina prozora i traka
  ImU32 well, wellAlt;         // bijeli paneli (stablo, log) i info panel
  ImU32 hi, shadow, border;    // ivice za 3D efekat
  ImU32 text, dim, treeLine;
  ImU32 accent, accentHover, accentText;  // oznacen red, glavna dugmad
  ImU32 hover;
  ImU32 banner1, banner2;      // prelaz boja u zaglavlju info panela
  ImU32 green, red, yellow, info;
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
  // Sta je oznaceno u stablu; info panel desno prikazuje detalje o tome.
  enum class Sel { Server, Channel, User };

  // Dijelovi glavnog prozora, odozgo prema dolje
  void drawMenuBar(const Snapshot& s);
  void drawToolbar(const Snapshot& s);
  void drawTree(const Snapshot& s);
  void drawTreeRow(int level, bool last, const char* icon, ImU32 iconCol, const std::string& text,
                   const char* extra, bool bold, bool selected, int pingMs, uint8_t flags, bool* clicked,
                   bool* doubleClicked);
  void drawInfo(const Snapshot& s);
  void drawLog(const Snapshot& s);
  void drawStatusBar(const Snapshot& s);

  // Prozori
  void drawConnectWindow(const Snapshot& s);
  void drawPasswordPopup();
  void drawSettingsWindow();
  void drawStatsWindow(const Snapshot& s);
  void drawAboutWindow();

  // Pomocne za crtanje
  float px(float v) const { return v * fonts_.scale; }
  void bevel(ImDrawList* dl, ImVec2 a, ImVec2 b, bool raised) const;
  bool toolButton(const char* id, const char* icon, const char* tooltip, ImU32 color, bool pressed = false,
                  bool slashed = false, bool enabled = true);
  void toolSeparator();
  void infoRow(const char* label, const char* value, ImU32 color = 0);
  ImU32 pingColor(int ms) const;
  int pingOf(const Snapshot& s, uint16_t id) const;
  bool isTalking(const Snapshot& s, uint16_t id) const;
  std::string channelName(const Snapshot& s, int id) const;
  const proto::ChannelInfo* findChannel(const Snapshot& s, int id) const;
  const proto::UserInfo* findUser(const Snapshot& s, uint16_t id, int* channelOut = nullptr) const;

  // Akcije
  void doConnect();
  void requestJoin(const proto::ChannelInfo& ch);
  void toggleMute();
  void toggleDeafen();
  void setTheme(int theme);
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

  Sel sel_ = Sel::Server;
  int selId_ = 0;  // ID kanala ili korisnika, zavisno od sel_
  bool treeMore_ = false;  // ima li jos kanala ispod (za vertikalnu liniju stabla)

  std::vector<ChatLine> chatCache_;
  uint64_t chatVersion_ = ~0ull;
  bool scrollChat_ = false;

  std::vector<uint16_t> talking_;
  ConnState prevState_ = ConnState::Disconnected;
  bool showConnect_ = true;
  bool showSettings_ = false;
  bool showStats_ = false;
  bool showAbout_ = false;
  bool quit_ = false;
  std::string audioStatus_;
};

}  // namespace dormick
