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

// Fonts that main.cpp loads (all of them also have icons, see icons.h).
struct Fonts {
  ImFont* regular = nullptr;
  ImFont* bold = nullptr;
  ImFont* small = nullptr;      // status bar, small labels
  ImFont* smallBold = nullptr;
  ImFont* icons = nullptr;      // larger icons on the toolbar
  ImFont* title = nullptr;      // logo in the info panel banner
  float scale = 1.0f;           // for screens with a higher pixel density
};

// Colors of one theme: calm panels with rounded corners on a light background,
// and one red accent for what matters.
struct Palette {
  ImU32 bg;                    // behind everything
  ImU32 panel, panelAlt;       // cards; fields and buttons on them
  ImU32 border, hover;
  ImU32 text, dim, faint;      // text, less important text, things that are off
  ImU32 accent, accentHover, accentText;
  ImU32 accentSoft;            // selected row, pressed button
  ImU32 banner1, banner2;      // color gradient in the banner
  ImU32 green, red, yellow;
};

// The whole client window. It is drawn again every frame (Dear ImGui is
// "immediate mode": there are no objects for buttons, only functions that draw).
class App {
 public:
  App();
  ~App();

  void init(const Fonts& fonts);  // loads the settings and starts the audio
  void frame();                   // draw one frame
  void shutdown();                // save the settings, stop the audio and the network

  // Work that must go on even when the window is minimized and nothing is drawn.
  void tick() { core_.tick(); }
  // Is something moving (a voice, a meter)? If not, the window is drawn less often.
  bool animating() const;

  bool wantsQuit() const { return quit_; }
  void applyTheme();

 private:
  // What is selected in the tree; the info panel on the right shows its details.
  enum class Sel { Server, Channel, User };

  // Parts of the main window, from top to bottom
  void drawMenuBar(const Snapshot& s);
  void drawToolbar(const Snapshot& s);
  void drawTree(const Snapshot& s);
  // One row of the tree. avatarOf != nullptr draws a person, otherwise "icon" is shown.
  void drawTreeRow(int level, const char* icon, const proto::UserInfo* avatarOf, const std::string& text,
                   const char* right, bool current, bool selected, int pingMs, bool talking, bool* clicked,
                   bool* doubleClicked);
  void drawPerson(const Snapshot& s, const proto::UserInfo& u, bool sameChannel, float width);
  void drawInfo(const Snapshot& s);
  void drawLog(const Snapshot& s);
  void drawStatusBar(const Snapshot& s);

  // Windows
  void drawConnectWindow(const Snapshot& s);
  void drawPasswordPopup();
  void drawSettingsWindow();
  void drawStatsWindow(const Snapshot& s);
  void drawAboutWindow();

  // Drawing helpers
  float px(float v) const { return v * fonts_.scale; }
  void drawBanner(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, bool allCorners = false) const;
  void drawAvatar(ImDrawList* dl, ImVec2 center, float radius, const proto::UserInfo& u, bool talking) const;
  bool toolButton(const char* id, const char* icon, const char* tooltip, ImU32 color, bool pressed = false,
                  bool slashed = false, bool enabled = true);
  void toolSeparator();
  void drawPing(ImDrawList* dl, float right, float centerY, int ms, ImU32 textColor = 0) const;
  void drawMeter(ImDrawList* dl, ImVec2 a, ImVec2 b, float db) const;
  void heading(const char* icon, const std::string& title, const char* kind);
  bool accentButton(const char* text, ImVec2 size = ImVec2(0, 0));
  float drawStateIcons(ImDrawList* dl, float x, float centerY, uint8_t flags) const;
  void infoRow(const char* label, const char* value, ImU32 color = 0);
  ImU32 pingColor(int ms) const;
  int pingOf(const Snapshot& s, uint16_t id) const;
  bool isTalking(const Snapshot& s, uint16_t id) const;
  float levelOf(const Snapshot& s, uint16_t id) const;
  std::string gainText(uint16_t id) const;
  std::string channelName(const Snapshot& s, int id) const;
  const proto::ChannelInfo* findChannel(const Snapshot& s, int id) const;
  const proto::UserInfo* findUser(const Snapshot& s, uint16_t id, int* channelOut = nullptr) const;

  // Actions
  void doConnect();
  void requestJoin(const proto::ChannelInfo& ch);
  void toggleMute();
  void toggleDeafen();
  void setTheme(int theme);
  void setLeveling(bool on);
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
  int selId_ = 0;  // channel or user ID, depending on sel_

  std::vector<ChatLine> chatCache_;
  uint64_t chatVersion_ = ~0ull;
  bool scrollChat_ = false;

  std::vector<uint16_t> talking_;
  std::vector<VoiceMixer::SpeakerStats> voices_;  // levels of everyone who has spoken
  ConnState prevState_ = ConnState::Disconnected;
  bool showConnect_ = true;
  bool showSettings_ = false;
  bool showStats_ = false;
  bool showAbout_ = false;
  bool quit_ = false;
  std::string audioStatus_;
};

}  // namespace dormick
