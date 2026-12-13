#include "gui.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstring>

#include "icons.h"

namespace dormick {

namespace {

constexpr ImU32 rgb(uint32_t hex) {
  return IM_COL32((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF, 0xFF);
}

// Svijetla tema: gornja traka kao na prvom Facebooku (puna boja, bijeli
// logo), ali zeleno-plava umjesto plave. Ispod je raspored kao u Discordu.
Palette lightPalette() {
  Palette p;
  p.topBar = rgb(0x2a6355);
  p.topBarText = rgb(0xffffff);
  p.topBarDim = IM_COL32(255, 255, 255, 175);
  p.bg = rgb(0xe9eef0);
  p.sidebar = rgb(0xf3f6f7);
  p.panel = rgb(0xe6ecee);
  p.chat = rgb(0xffffff);
  p.input = rgb(0xf1f4f5);
  p.border = rgb(0xd3dcdf);
  p.text = rgb(0x1f2427);
  p.dim = rgb(0x67737a);
  p.header = rgb(0xdbe7e3);
  p.hover = rgb(0xe1e9eb);
  p.selected = rgb(0xd3e3de);
  p.accent = rgb(0x2f8070);
  p.accentHover = rgb(0x379685);
  p.accentText = rgb(0xffffff);
  p.green = rgb(0x2ea05a);
  p.red = rgb(0xd9403a);
  p.yellow = rgb(0xcf8f12);
  return p;
}

// Tamna tema: boje kao u Discordu, sa istim zeleno-plavim akcentom.
Palette darkPalette() {
  Palette p;
  p.topBar = rgb(0x1d4a40);
  p.topBarText = rgb(0xffffff);
  p.topBarDim = IM_COL32(255, 255, 255, 160);
  p.bg = rgb(0x1e1f22);
  p.sidebar = rgb(0x2b2d31);
  p.panel = rgb(0x232428);
  p.chat = rgb(0x313338);
  p.input = rgb(0x383a40);
  p.border = rgb(0x1f2023);
  p.text = rgb(0xdbdee1);
  p.dim = rgb(0x949ba4);
  p.header = rgb(0x1e1f22);
  p.hover = rgb(0x393c41);
  p.selected = rgb(0x404249);
  p.accent = rgb(0x3a9a86);
  p.accentHover = rgb(0x44ad97);
  p.accentText = rgb(0xffffff);
  p.green = rgb(0x23a55a);
  p.red = rgb(0xf23f43);
  p.yellow = rgb(0xf0b232);
  return p;
}

ImVec4 f4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

void copyTo(char* buf, std::size_t size, const std::string& s) { std::snprintf(buf, size, "%s", s.c_str()); }

bool contains(const std::vector<uint16_t>& v, uint16_t x) { return std::find(v.begin(), v.end(), x) != v.end(); }

// Prvo slovo imena, veliko, za avatar. Radi i za č ć š đ ž.
std::string initialOf(const std::string& name) {
  if (name.empty()) return "?";
  unsigned char c = static_cast<unsigned char>(name[0]);
  if (c < 0x80) return std::string(1, static_cast<char>(std::toupper(c)));
  if ((c & 0xE0) != 0xC0 || name.size() < 2) return name.substr(0, (c & 0xF0) == 0xE0 ? 3 : 4);
  uint32_t cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(name[1]) & 0x3F);
  if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) {
    cp -= 0x20;
  } else if (cp >= 0x100 && cp <= 0x17F) {
    // U ovom bloku su parovi veliko/malo slovo; u dva dijela je redoslijed obrnut.
    bool flipped = (cp >= 0x139 && cp <= 0x148) || (cp >= 0x179 && cp <= 0x17E);
    if (flipped ? (cp % 2 == 0) : (cp % 2 == 1)) cp -= 1;
  }
  std::string out;
  out += static_cast<char>(0xC0 | (cp >> 6));
  out += static_cast<char>(0x80 | (cp & 0x3F));
  return out;
}

// Boja avatara zavisi od imena, pa je ista kod svih korisnika.
ImU32 avatarColor(const std::string& name) {
  static const uint32_t colors[] = {0x3a8f7b, 0xc0574f, 0x4f7ec0, 0xb5803a, 0x8a5bb5, 0x3f9e5a, 0xc05a8f, 0x5a6f82};
  uint32_t h = 2166136261u;  // FNV-1a
  for (char ch : name) {
    h ^= static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(ch)));
    h *= 16777619u;
  }
  return rgb(colors[h % 8]);
}

void sectionLabel(ImFont* font, ImU32 color, const char* text) {
  ImGui::PushFont(font);
  ImGui::PushStyleColor(ImGuiCol_Text, color);
  ImGui::TextUnformatted(text);
  ImGui::PopStyleColor();
  ImGui::PopFont();
}

}  // namespace

App::App() = default;
App::~App() = default;

void App::init(const Fonts& fonts) {
  fonts_ = fonts;
  settings_.load();
  copyTo(serverBuf_, sizeof(serverBuf_), settings_.server);
  copyTo(nameBuf_, sizeof(nameBuf_), settings_.name);

  core_.onAudio = [this](const proto::AudioOut& m) { mixer_.push(m.sender, m.seq, m.opus); };
  core_.onRoster = [this](const std::vector<uint16_t>& ids) { mixer_.keepOnly(ids); };

  audio_.micMuted = settings_.micMuted;
  audio_.deafened = settings_.deafened;
  audio_.vadThresholdDb = settings_.vadThresholdDb;
  audio_.inputGain = settings_.inputGain;
  mixer_.setVolume(settings_.outputVolume);
  updateFlags();
  restartAudio();
  applyTheme();
}

void App::restartAudio() {
  audio_.stop();
  if (!audio_.init()) {
    audioStatus_ = audio_.lastError();
    return;
  }
  int in = deviceIndexByName(audio_.inputDevices(), settings_.inputDevice);
  int out = deviceIndexByName(audio_.outputDevices(), settings_.outputDevice);
  audio_.start(in, out, &mixer_, [this](uint16_t seq, const std::string& opus) { return core_.sendAudio(seq, opus); });
  audioStatus_ = audio_.lastError();
}

int App::deviceIndexByName(const std::vector<AudioEngine::Device>& list, const std::string& name) const {
  if (name.empty()) return -1;
  for (const auto& d : list) {
    if (d.name == name) return d.index;
  }
  return -1;
}

void App::shutdown() {
  settings_.server = serverBuf_;
  settings_.name = nameBuf_;
  settings_.micMuted = audio_.micMuted;
  settings_.deafened = audio_.deafened;
  settings_.save();
  audio_.shutdown();
  core_.disconnect();
}

void App::updateFlags() {
  uint8_t f = 0;
  if (audio_.micMuted) f |= proto::kFlagMicMuted;
  if (audio_.deafened) f |= proto::kFlagDeafened;
  core_.setFlags(f);
}

void App::toggleMute() {
  audio_.micMuted = !audio_.micMuted;
  updateFlags();
}

void App::toggleDeafen() {
  audio_.deafened = !audio_.deafened;
  updateFlags();
}

void App::doConnect() {
  settings_.server = serverBuf_;
  settings_.name = nameBuf_;
  settings_.save();
  mixer_.clear();
  core_.connect(serverBuf_, nameBuf_);
}

void App::requestJoin(const proto::ChannelInfo& ch) {
  if (ch.hasPassword) {
    pendingJoin_ = ch.id;
    passwordBuf_[0] = 0;
    openPasswordPopup_ = true;
  } else {
    core_.join(ch.id);
  }
}

// ----------------------------------------------------------------- tema --

void App::applyTheme() {
  pal_ = settings_.theme == 1 ? darkPalette() : lightPalette();
  bool light = settings_.theme != 1;

  ImGuiStyle& st = ImGui::GetStyle();
  st = ImGuiStyle();
  st.WindowRounding = 8;
  st.ChildRounding = 0;
  st.FrameRounding = 6;
  st.PopupRounding = 6;
  st.ScrollbarRounding = 8;
  st.GrabRounding = 6;
  st.TabRounding = 6;
  st.WindowBorderSize = 1;
  st.ChildBorderSize = 1;
  st.FrameBorderSize = light ? 1.0f : 0.0f;
  st.PopupBorderSize = 1;
  st.WindowPadding = ImVec2(16, 14);
  st.FramePadding = ImVec2(10, 7);
  st.ItemSpacing = ImVec2(8, 6);
  st.ItemInnerSpacing = ImVec2(8, 6);
  st.ScrollbarSize = 10;
  st.GrabMinSize = 12;
  st.WindowTitleAlign = ImVec2(0.0f, 0.5f);

  ImVec4* c = st.Colors;
  c[ImGuiCol_Text] = f4(pal_.text);
  c[ImGuiCol_TextDisabled] = f4(pal_.dim);
  c[ImGuiCol_WindowBg] = f4(pal_.bg);
  c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_PopupBg] = f4(pal_.chat);
  c[ImGuiCol_Border] = f4(pal_.border);
  c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_FrameBg] = f4(pal_.input);
  c[ImGuiCol_FrameBgHovered] = f4(pal_.hover);
  c[ImGuiCol_FrameBgActive] = f4(pal_.input);
  c[ImGuiCol_TitleBg] = f4(pal_.header);
  c[ImGuiCol_TitleBgActive] = f4(pal_.header);
  c[ImGuiCol_TitleBgCollapsed] = f4(pal_.header);
  c[ImGuiCol_MenuBarBg] = f4(pal_.panel);
  c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_ScrollbarGrab] = f4(light ? rgb(0xc3cdd1) : rgb(0x1a1b1e));
  c[ImGuiCol_ScrollbarGrabHovered] = f4(light ? rgb(0xaab6bb) : rgb(0x141517));
  c[ImGuiCol_ScrollbarGrabActive] = c[ImGuiCol_ScrollbarGrabHovered];
  c[ImGuiCol_CheckMark] = f4(pal_.accent);
  c[ImGuiCol_SliderGrab] = f4(pal_.accent);
  c[ImGuiCol_SliderGrabActive] = f4(pal_.accentHover);
  c[ImGuiCol_Button] = f4(light ? rgb(0xdfe7e9) : rgb(0x4e5058));
  c[ImGuiCol_ButtonHovered] = f4(light ? rgb(0xd0dbde) : rgb(0x5c5e66));
  c[ImGuiCol_ButtonActive] = f4(light ? rgb(0xc3d0d4) : rgb(0x6d6f78));
  c[ImGuiCol_Header] = f4(pal_.selected);
  c[ImGuiCol_HeaderHovered] = f4(pal_.hover);
  c[ImGuiCol_HeaderActive] = f4(pal_.selected);
  c[ImGuiCol_Separator] = f4(pal_.border);
  c[ImGuiCol_Tab] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_TabHovered] = f4(pal_.hover);
  c[ImGuiCol_TabSelected] = f4(pal_.selected);
  c[ImGuiCol_TabSelectedOverline] = f4(pal_.accent);
  c[ImGuiCol_TableHeaderBg] = f4(pal_.panel);
  c[ImGuiCol_TableBorderStrong] = f4(pal_.border);
  c[ImGuiCol_TableBorderLight] = f4(pal_.border);
  c[ImGuiCol_TableRowBgAlt] = f4(light ? IM_COL32(0, 0, 0, 8) : IM_COL32(255, 255, 255, 8));
  c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.45f);
  c[ImGuiCol_NavCursor] = f4(pal_.accent);

  st.ScaleAllSizes(fonts_.scale);
}

// -------------------------------------------------------- pomocne crtanje --

bool App::iconButton(const char* id, const char* icon, const char* tooltip, ImU32 color, bool slashed, float size) {
  float sz = px(size);
  ImVec2 p = ImGui::GetCursorScreenPos();
  bool clicked = ImGui::InvisibleButton(id, ImVec2(sz, sz));
  bool hovered = ImGui::IsItemHovered();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImU32 under = pal_.panel;
  if (hovered || ImGui::IsItemActive()) {
    under = pal_.hover;
    dl->AddRectFilled(p, ImVec2(p.x + sz, p.y + sz), pal_.hover, px(6));
  }
  ImFont* f = fonts_.icons;
  ImVec2 ts = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0.0f, icon);
  ImVec2 tp(p.x + (sz - ts.x) * 0.5f, p.y + (sz - ts.y) * 0.5f);
  dl->AddText(f, f->FontSize, tp, color, icon);
  if (slashed) {
    // Kosa crta preko ikonice, kao u Discordu kad je nesto iskljuceno.
    ImVec2 a(tp.x, tp.y + px(1)), b(tp.x + ts.x, tp.y + ts.y - px(1));
    dl->AddLine(a, b, under, px(5));
    dl->AddLine(a, b, pal_.red, px(2));
  }
  if (hovered && tooltip) ImGui::SetTooltip("%s", tooltip);
  return clicked;
}

void App::avatar(ImVec2 center, float radius, const std::string& name, bool speaking, ImU32 ringBg) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (speaking) {
    dl->AddCircle(center, radius + px(3.0f), pal_.green, 0, px(2.2f));
    dl->AddCircle(center, radius + px(1.0f), ringBg, 0, px(1.8f));
  }
  dl->AddCircleFilled(center, radius, avatarColor(name));
  std::string ini = initialOf(name);
  float fs = radius * 1.05f;
  ImVec2 ts = fonts_.bold->CalcTextSizeA(fs, FLT_MAX, 0.0f, ini.c_str());
  dl->AddText(fonts_.bold, fs, ImVec2(center.x - ts.x * 0.5f, center.y - ts.y * 0.5f), IM_COL32_WHITE, ini.c_str());
}

ImU32 App::pingColor(int ms) const {
  if (ms < 0) return pal_.dim;
  if (ms < 80) return pal_.green;
  if (ms < 160) return pal_.yellow;
  return pal_.red;
}

int App::pingOf(const Snapshot& s, uint16_t id) const {
  if (id == s.myId) return s.pingMs;  // svoj ping mjerimo sami, svjeziji je
  auto it = s.pings.find(id);
  return it == s.pings.end() ? -1 : it->second;
}

bool App::isTalking(const Snapshot& s, uint16_t id) const {
  if (id == s.myId) return audio_.transmitting.load() && s.channel != 0;
  return contains(talking_, id);
}

std::string App::channelName(const Snapshot& s, int id) const {
  for (const auto& ch : s.channels) {
    if (ch.id == id) return ch.name;
  }
  return "";
}

// ---------------------------------------------------------------- frame --

void App::frame() {
  core_.tick();
  Snapshot s = core_.snapshot();
  talking_ = mixer_.talking();

  if (!ImGui::GetIO().WantTextInput) {
    if (ImGui::IsKeyPressed(ImGuiKey_F9, false)) toggleMute();
    if (ImGui::IsKeyPressed(ImGuiKey_F10, false)) toggleDeafen();
  }

  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->WorkPos);
  ImGui::SetNextWindowSize(vp->WorkSize);
  ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                           ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;
  // Padding vazi samo za glavni prozor; tooltipovi i meniji zadrzavaju svoj.
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::Begin("##root", nullptr, flags);
  ImGui::PopStyleVar(3);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));

  drawTopBar(s);
  if (s.state == ConnState::Connected) {
    drawSidebar(s);
    ImGui::SameLine(0, 0);
    drawChat(s);
  } else {
    drawConnectScreen(s);
  }
  ImGui::PopStyleVar();
  ImGui::End();

  drawPasswordPopup();
  if (showSettings_) drawSettingsWindow();
  if (showStats_) drawStatsWindow(s);
  if (showAbout_) drawAboutWindow();
}

// ---------------------------------------------------- gornja traka (logo) --

void App::drawTopBar(const Snapshot& s) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p = ImGui::GetCursorScreenPos();
  float w = ImGui::GetContentRegionAvail().x;
  float h = px(48);
  ImGui::Dummy(ImVec2(w, h));
  dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), pal_.topBar);
  dl->AddLine(ImVec2(p.x, p.y + h - 1), ImVec2(p.x + w, p.y + h - 1), IM_COL32(0, 0, 0, 60));

  // Logo malim slovima, kao kod prvog Facebooka.
  ImFont* tf = fonts_.title;
  ImVec2 logo = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0.0f, "dormick");
  dl->AddText(tf, tf->FontSize, ImVec2(p.x + px(18), p.y + (h - logo.y) * 0.5f - px(1)), pal_.topBarText, "dormick");

  if (s.state == ConnState::Connected) {
    std::string info = s.serverName + "   " + s.url;
    ImFont* f = fonts_.small;
    dl->AddText(f, f->FontSize, ImVec2(p.x + px(34) + logo.x, p.y + (h - f->FontSize) * 0.5f), pal_.topBarDim,
                info.c_str());
  }

  // Dugmad desno. Na obojenoj traci hover je providno bijeli.
  struct Btn { const char* id; const char* icon; const char* tip; int action; };
  std::vector<Btn> btns;
  if (s.state == ConnState::Connected) {
    btns.push_back({"##stats", ICON_CHART, "Voice statistics", 1});
    btns.push_back({"##settings", ICON_GEAR, "Settings", 2});
  }
  btns.push_back({"##theme", settings_.theme == 1 ? ICON_SUN : ICON_MOON,
                  settings_.theme == 1 ? "Light theme" : "Dark theme", 3});
  btns.push_back({"##about", ICON_INFO, "About Dormick", 4});
  if (s.state == ConnState::Connected) btns.push_back({"##logout", ICON_LOGOUT, "Disconnect from server", 5});

  float bs = px(34);
  float x = p.x + w - px(12) - bs * btns.size();
  bool themeChanged = false;
  Palette saved = pal_;
  pal_.hover = IM_COL32(255, 255, 255, 40);
  pal_.panel = pal_.topBar;
  for (const Btn& b : btns) {
    ImGui::SetCursorScreenPos(ImVec2(x, p.y + (h - bs) * 0.5f));
    if (iconButton(b.id, b.icon, b.tip, pal_.topBarText, false, 34)) {
      switch (b.action) {
        case 1: showStats_ = !showStats_; break;
        case 2: showSettings_ = !showSettings_; break;
        case 3:
          settings_.theme = settings_.theme == 1 ? 0 : 1;
          settings_.save();
          themeChanged = true;
          break;
        case 4: showAbout_ = !showAbout_; break;
        case 5: core_.disconnect(); break;
      }
    }
    x += bs;
  }
  pal_ = saved;
  if (themeChanged) applyTheme();
  ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h));
}

// ------------------------------------------------------ ekran za spajanje --

void App::drawConnectScreen(const Snapshot& s) {
  ImVec2 avail = ImGui::GetContentRegionAvail();
  ImVec2 origin = ImGui::GetCursorScreenPos();
  bool wide = avail.x > px(820);
  float cardW = px(380), cardH = px(318), gap = px(56);
  float leftW = wide ? std::min(px(420), avail.x - cardW - gap - px(80)) : 0.0f;
  float totalW = wide ? leftW + gap + cardW : cardW;
  float x0 = origin.x + std::max(px(20), (avail.x - totalW) * 0.5f);
  float y0 = origin.y + std::max(px(24), (avail.y - cardH) * 0.42f);

  // Lijevo: kratak opis, kao na pocetnoj stranici starog Facebooka.
  if (wide) {
    ImGui::SetCursorScreenPos(ImVec2(x0, y0 + px(18)));
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + leftW);
    ImGui::PushFont(fonts_.title);
    ImGui::PushStyleColor(ImGuiCol_Text, f4(pal_.accent));
    ImGui::TextUnformatted("Talk with your friends.");
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, px(8)));
    ImGui::PushStyleColor(ImGuiCol_Text, f4(pal_.dim));
    ImGui::TextWrapped("Dormick is a small voice chat with channels. It runs on your own server, "
                       "and one address works for both the web page and the desktop app.");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, px(14)));
    const char* points[][2] = {
        {ICON_VOLUME, "Voice channels with low delay (Opus, 20 ms frames)"},
        {ICON_LOCK, "Channels can have a password"},
        {ICON_SIGNAL, "See everyone's ping next to their name"},
        {ICON_SERVER, "Works behind a Cloudflare Tunnel, no open ports"},
    };
    float colX = ImGui::GetCursorPosX();
    for (auto& pt : points) {
      ImGui::PushStyleColor(ImGuiCol_Text, f4(pal_.accent));
      ImGui::TextUnformatted(pt[0]);
      ImGui::PopStyleColor();
      ImGui::SameLine();
      ImGui::SetCursorPosX(colX + px(28));  // tekst poravnat bez obzira na sirinu ikonice
      ImGui::TextUnformatted(pt[1]);
      ImGui::Dummy(ImVec2(0, px(4)));
    }
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
  }

  // Desno: kartica za prijavu.
  ImGui::SetCursorScreenPos(ImVec2(x0 + (wide ? leftW + gap : 0.0f), y0));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, f4(pal_.chat));
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, px(8));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(24), px(20)));
  ImGui::BeginChild("##card", ImVec2(cardW, cardH), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding,
                    ImGuiWindowFlags_NoScrollbar);
  ImGui::PopStyleVar(2);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(8), px(6)));

  ImGui::PushFont(fonts_.bold);
  ImGui::TextUnformatted("Connect to a server");
  ImGui::PopFont();
  ImGui::PushFont(fonts_.small);
  ImGui::TextColored(f4(pal_.dim), "Enter the server address and pick a name.");
  ImGui::PopFont();
  ImGui::Dummy(ImVec2(0, px(10)));

  bool busy = s.state == ConnState::Connecting || s.state == ConnState::LoggingIn;
  sectionLabel(fonts_.smallBold, pal_.dim, "SERVER ADDRESS");
  ImGui::SetNextItemWidth(-1);
  bool enter = ImGui::InputTextWithHint("##server", "dormick.example.com", serverBuf_, sizeof(serverBuf_),
                                        ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::Dummy(ImVec2(0, px(4)));
  sectionLabel(fonts_.smallBold, pal_.dim, "YOUR NAME");
  ImGui::SetNextItemWidth(-1);
  enter |= ImGui::InputTextWithHint("##name", "Name", nameBuf_, sizeof(nameBuf_), ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::Dummy(ImVec2(0, px(10)));

  ImGui::PushStyleColor(ImGuiCol_Button, f4(pal_.accent));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, f4(pal_.accentHover));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, f4(pal_.accent));
  ImGui::PushStyleColor(ImGuiCol_Text, f4(pal_.accentText));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  ImGui::PushFont(fonts_.bold);
  ImGui::BeginDisabled(busy);
  if (ImGui::Button(busy ? "Connecting..." : ICON_LOGIN "  Connect", ImVec2(-1, px(40))) || (enter && !busy)) {
    doConnect();
  }
  ImGui::EndDisabled();
  ImGui::PopFont();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(4);

  if (busy) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    if (ImGui::Button("Cancel", ImVec2(-1, 0))) core_.disconnect();
    ImGui::PopStyleColor();
  }

  ImGui::Dummy(ImVec2(0, px(4)));
  ImGui::PushFont(fonts_.small);
  if (busy) {
    ImGui::TextColored(f4(pal_.dim), "%s %s", connStateText(s.state), s.url.c_str());
  } else if (!s.lastError.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, f4(pal_.red));
    ImGui::TextWrapped(ICON_INFO "  %s", s.lastError.c_str());
    ImGui::PopStyleColor();
  } else {
    ImGui::TextColored(f4(pal_.dim), "Example: dormick.example.com or localhost:3000");
  }
  if (!audioStatus_.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, f4(pal_.yellow));
    ImGui::TextWrapped(ICON_MIC "  %s", audioStatus_.c_str());
    ImGui::PopStyleColor();
  }
  ImGui::PopFont();

  ImGui::PopStyleVar();
  ImGui::EndChild();
  ImGui::PopStyleColor();
}

// ------------------------------------------------------------ lijeva kolona --

void App::drawSidebar(const Snapshot& s) {
  float w = px(280);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, f4(pal_.sidebar));
  ImGui::BeginChild("##sidebar", ImVec2(w, 0), ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImDrawList* dl = ImGui::GetWindowDrawList();

  // Naziv servera i broj korisnika.
  ImVec2 p = ImGui::GetCursorScreenPos();
  float hh = px(48);
  ImGui::Dummy(ImVec2(w, hh));
  ImFont* bf = fonts_.bold;
  dl->AddText(bf, bf->FontSize, ImVec2(p.x + px(16), p.y + (hh - bf->FontSize) * 0.5f), pal_.text,
              s.serverName.c_str());
  std::size_t online = s.lobby.size();
  for (const auto& ch : s.channels) online += ch.users.size();
  char cnt[32];
  std::snprintf(cnt, sizeof(cnt), ICON_USERS " %zu", online);
  ImFont* sf = fonts_.small;
  ImVec2 cs = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0.0f, cnt);
  dl->AddText(sf, sf->FontSize, ImVec2(p.x + w - px(16) - cs.x, p.y + (hh - cs.y) * 0.5f), pal_.dim, cnt);
  dl->AddLine(ImVec2(p.x, p.y + hh - 1), ImVec2(p.x + w, p.y + hh - 1), pal_.border);

  float bottom = px(58) + (s.channel != 0 ? px(56) : 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(8), px(10)));
  ImGui::BeginChild("##channels", ImVec2(0, ImGui::GetContentRegionAvail().y - bottom),
                    ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::PopStyleVar();
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, px(2)));
  drawChannelList(s);
  ImGui::PopStyleVar();
  ImGui::EndChild();

  if (s.channel != 0) drawVoicePanel(s);
  drawUserPanel(s);

  ImGui::EndChild();
  ImGui::PopStyleColor();
}

void App::drawChannelList(const Snapshot& s) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImGui::Indent(px(6));
  sectionLabel(fonts_.smallBold, pal_.dim, ICON_CARET_DOWN "  VOICE CHANNELS");
  ImGui::Unindent(px(6));
  ImGui::Dummy(ImVec2(0, px(4)));

  for (const auto& ch : s.channels) {
    ImGui::PushID(ch.id);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    float h = px(34);
    bool current = ch.id == s.channel;
    bool clicked = ImGui::InvisibleButton("##ch", ImVec2(w, h));
    bool hovered = ImGui::IsItemHovered();
    if (clicked && !current) requestJoin(ch);
    if (hovered) {
      ImGui::SetTooltip("%s", current ? "You are in this channel"
                                      : (ch.hasPassword ? "Click to join (password needed)" : "Click to join"));
    }
    if (ImGui::BeginPopupContextItem("##menu")) {
      if (ImGui::MenuItem(ICON_VOLUME "  Join channel", nullptr, false, !current)) requestJoin(ch);
      if (ImGui::MenuItem(ICON_PHONE_SLASH "  Leave channel", nullptr, false, current)) core_.leave();
      ImGui::EndPopup();
    }

    if (current || hovered) dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), current ? pal_.selected : pal_.hover, px(5));
    ImFont* f = current ? fonts_.bold : fonts_.regular;
    ImU32 col = (current || hovered) ? pal_.text : pal_.dim;
    float ty = p.y + (h - f->FontSize) * 0.5f;
    dl->AddText(fonts_.regular, fonts_.regular->FontSize, ImVec2(p.x + px(10), ty), pal_.dim,
                ch.hasPassword ? ICON_LOCK : ICON_VOLUME);
    dl->AddText(f, f->FontSize, ImVec2(p.x + px(34), ty), col, ch.name.c_str());
    char count[16];
    std::snprintf(count, sizeof(count), "%zu/%u", ch.users.size(), ch.maxUsers);
    ImFont* sf = fonts_.small;
    ImVec2 cs = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0.0f, count);
    dl->AddText(sf, sf->FontSize, ImVec2(p.x + w - px(10) - cs.x, p.y + (h - cs.y) * 0.5f), pal_.dim, count);

    for (const auto& u : ch.users) drawUserRow(s, u, px(26));
    ImGui::PopID();
  }

  if (!s.lobby.empty()) {
    ImGui::Dummy(ImVec2(0, px(14)));
    char label[64];
    std::snprintf(label, sizeof(label), ICON_CARET_DOWN "  NOT IN A CHANNEL - %zu", s.lobby.size());
    ImGui::Indent(px(6));
    sectionLabel(fonts_.smallBold, pal_.dim, label);
    ImGui::Unindent(px(6));
    ImGui::Dummy(ImVec2(0, px(4)));
    ImGui::PushID("lobby");
    for (const auto& u : s.lobby) drawUserRow(s, u, px(4));
    ImGui::PopID();
  }
}

void App::drawUserRow(const Snapshot& s, const proto::UserInfo& u, float indent) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImGui::PushID(u.id);
  ImVec2 p = ImGui::GetCursorScreenPos();
  float w = ImGui::GetContentRegionAvail().x;
  float h = px(30);
  ImGui::InvisibleButton("##user", ImVec2(w, h));
  bool hovered = ImGui::IsItemHovered();
  bool me = u.id == s.myId;
  bool talk = isTalking(s, u.id);
  bool muted = (u.flags & proto::kFlagMicMuted) != 0;
  bool deaf = (u.flags & proto::kFlagDeafened) != 0;
  int ping = pingOf(s, u.id);

  if (hovered) dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), pal_.hover, px(5));
  avatar(ImVec2(p.x + indent + px(12), p.y + h * 0.5f), px(11), u.name, talk, hovered ? pal_.hover : pal_.sidebar);
  ImFont* f = me ? fonts_.bold : fonts_.regular;
  dl->AddText(f, f->FontSize, ImVec2(p.x + indent + px(30), p.y + (h - f->FontSize) * 0.5f),
              talk ? pal_.text : (me ? pal_.text : pal_.dim), u.name.c_str());

  // Desno: ping, pa ikonice za ugasen mikrofon i zvucnike.
  float xr = p.x + w - px(8);
  ImFont* sf = fonts_.small;
  char pingText[16];
  if (ping >= 0) {
    std::snprintf(pingText, sizeof(pingText), "%d ms", ping);
  } else {
    std::snprintf(pingText, sizeof(pingText), "- ms");
  }
  ImVec2 ps = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0.0f, pingText);
  xr -= ps.x;
  dl->AddText(sf, sf->FontSize, ImVec2(xr, p.y + (h - ps.y) * 0.5f), pingColor(ping), pingText);
  xr -= px(8);

  ImFont* rf = fonts_.regular;
  if (deaf) {
    ImVec2 is = rf->CalcTextSizeA(rf->FontSize, FLT_MAX, 0.0f, ICON_HEADPHONES);
    xr -= is.x;
    ImVec2 ip(xr, p.y + (h - is.y) * 0.5f);
    dl->AddText(rf, rf->FontSize, ip, pal_.red, ICON_HEADPHONES);
    dl->AddLine(ImVec2(ip.x, ip.y + px(1)), ImVec2(ip.x + is.x, ip.y + is.y - px(1)), pal_.red, px(1.6f));
    xr -= px(6);
  }
  if (muted) {
    ImVec2 is = rf->CalcTextSizeA(rf->FontSize, FLT_MAX, 0.0f, ICON_MIC_SLASH);
    xr -= is.x;
    dl->AddText(rf, rf->FontSize, ImVec2(xr, p.y + (h - is.y) * 0.5f), pal_.red, ICON_MIC_SLASH);
  }

  if (hovered) {
    std::string tip = u.name + (me ? " (you)" : "");
    tip += ping >= 0 ? "\nPing: " + std::to_string(ping) + " ms" : "\nPing: not measured yet";
    if (talk) tip += "\nSpeaking";
    if (muted) tip += "\nMicrophone muted";
    if (deaf) tip += "\nDeafened";
    ImGui::SetTooltip("%s", tip.c_str());
  }
  ImGui::PopID();
}

void App::drawVoicePanel(const Snapshot& s) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p = ImGui::GetCursorScreenPos();
  float w = ImGui::GetContentRegionAvail().x;
  float h = px(56);
  ImGui::Dummy(ImVec2(w, h));
  dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), pal_.panel);
  dl->AddLine(p, ImVec2(p.x + w, p.y), pal_.border);

  ImFont* rf = fonts_.regular;
  ImFont* bf = fonts_.bold;
  ImFont* sf = fonts_.small;
  dl->AddText(rf, rf->FontSize, ImVec2(p.x + px(14), p.y + px(10)), pingColor(s.pingMs), ICON_SIGNAL);
  dl->AddText(bf, bf->FontSize, ImVec2(p.x + px(38), p.y + px(10)), pal_.green, "Voice Connected");
  std::string sub = channelName(s, s.channel) + "  /  " + s.serverName;
  dl->AddText(sf, sf->FontSize, ImVec2(p.x + px(14), p.y + px(32)), pal_.dim, sub.c_str());

  // Lebdenje iznad signala pokazuje ping.
  if (ImGui::IsMouseHoveringRect(ImVec2(p.x, p.y), ImVec2(p.x + w - px(50), p.y + h))) {
    if (s.pingMs >= 0) {
      ImGui::SetTooltip("Ping to server: %d ms", s.pingMs);
    } else {
      ImGui::SetTooltip("Ping to server: measuring...");
    }
  }

  ImGui::SetCursorScreenPos(ImVec2(p.x + w - px(46), p.y + (h - px(34)) * 0.5f));
  if (iconButton("##leave", ICON_PHONE_SLASH, "Leave channel", pal_.text, false, 34)) core_.leave();
  ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h));
}

void App::drawUserPanel(const Snapshot& s) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p = ImGui::GetCursorScreenPos();
  float w = ImGui::GetContentRegionAvail().x;
  float h = px(58);
  ImGui::Dummy(ImVec2(w, h));
  dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), pal_.panel);
  if (s.channel == 0) dl->AddLine(p, ImVec2(p.x + w, p.y), pal_.border);

  bool speaking = audio_.transmitting.load() && s.channel != 0;
  avatar(ImVec2(p.x + px(26), p.y + h * 0.5f), px(16), s.myName, speaking, pal_.panel);

  const char* status = "Online";
  ImU32 statusCol = pal_.dim;
  if (!audioStatus_.empty()) {
    status = "Audio problem";
    statusCol = pal_.yellow;
  } else if (audio_.deafened) {
    status = "Deafened";
  } else if (audio_.micMuted) {
    status = "Muted";
  } else if (speaking) {
    status = "Speaking";
    statusCol = pal_.green;
  }
  ImFont* bf = fonts_.bold;
  ImFont* sf = fonts_.small;
  dl->AddText(bf, bf->FontSize, ImVec2(p.x + px(50), p.y + px(12)), pal_.text, s.myName.c_str());
  dl->AddText(sf, sf->FontSize, ImVec2(p.x + px(50), p.y + px(32)), statusCol, status);
  if (!audioStatus_.empty() && ImGui::IsMouseHoveringRect(p, ImVec2(p.x + w - px(110), p.y + h))) {
    ImGui::SetTooltip("%s", audioStatus_.c_str());
  }

  float bs = px(34);
  ImGui::SetCursorScreenPos(ImVec2(p.x + w - px(8) - bs * 3, p.y + (h - bs) * 0.5f));
  bool mic = audio_.micMuted;
  bool deaf = audio_.deafened;
  if (iconButton("##mic", mic ? ICON_MIC_SLASH : ICON_MIC, mic ? "Unmute (F9)" : "Mute (F9)", mic ? pal_.red : pal_.text,
                 false, 34)) {
    toggleMute();
  }
  ImGui::SameLine(0, 0);
  if (iconButton("##deaf", ICON_HEADPHONES, deaf ? "Undeafen (F10)" : "Deafen (F10)", deaf ? pal_.red : pal_.text, deaf,
                 34)) {
    toggleDeafen();
  }
  ImGui::SameLine(0, 0);
  if (iconButton("##usersettings", ICON_GEAR, "Voice settings", pal_.text, false, 34)) showSettings_ = !showSettings_;
  ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h));
}

// ------------------------------------------------------------------ chat --

void App::drawChat(const Snapshot& s) {
  ImGui::PushStyleColor(ImGuiCol_ChildBg, f4(pal_.chat));
  ImGui::BeginChild("##chatpane", ImVec2(0, 0), ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImDrawList* dl = ImGui::GetWindowDrawList();

  // Zaglavlje: naziv kanala.
  ImVec2 p = ImGui::GetCursorScreenPos();
  float w = ImGui::GetContentRegionAvail().x;
  float hh = px(48);
  ImGui::Dummy(ImVec2(w, hh));
  ImFont* rf = fonts_.regular;
  ImFont* bf = fonts_.bold;
  ImFont* sf = fonts_.small;
  if (s.channel != 0) {
    std::size_t members = 0;
    for (const auto& ch : s.channels) {
      if (ch.id == s.channel) members = ch.users.size();
    }
    dl->AddText(rf, rf->FontSize, ImVec2(p.x + px(18), p.y + (hh - rf->FontSize) * 0.5f), pal_.dim, ICON_VOLUME);
    std::string name = channelName(s, s.channel);
    dl->AddText(bf, bf->FontSize, ImVec2(p.x + px(44), p.y + (hh - bf->FontSize) * 0.5f), pal_.text, name.c_str());
    char right[48];
    std::snprintf(right, sizeof(right), ICON_USERS "  %zu in channel", members);
    ImVec2 rs = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0.0f, right);
    dl->AddText(sf, sf->FontSize, ImVec2(p.x + w - px(18) - rs.x, p.y + (hh - rs.y) * 0.5f), pal_.dim, right);
  } else {
    dl->AddText(rf, rf->FontSize, ImVec2(p.x + px(18), p.y + (hh - rf->FontSize) * 0.5f), pal_.dim, ICON_COMMENTS);
    const char* title = "Not in a channel";
    float tw = bf->CalcTextSizeA(bf->FontSize, FLT_MAX, 0.0f, title).x;
    dl->AddText(bf, bf->FontSize, ImVec2(p.x + px(44), p.y + (hh - bf->FontSize) * 0.5f), pal_.text, title);
    dl->AddText(sf, sf->FontSize, ImVec2(p.x + px(60) + tw, p.y + (hh - sf->FontSize) * 0.5f), pal_.dim,
                "Pick a voice channel on the left to talk and chat.");
  }
  dl->AddLine(ImVec2(p.x, p.y + hh - 1), ImVec2(p.x + w, p.y + hh - 1), pal_.border);

  // Poruke
  uint64_t v = core_.chatVersion();
  if (v != chatVersion_) {
    chatCache_ = core_.chatLines();
    chatVersion_ = v;
    scrollChat_ = true;
  }
  float inputArea = px(68);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(18), px(8)));
  ImGui::BeginChild("##messages", ImVec2(0, ImGui::GetContentRegionAvail().y - inputArea),
                    ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::PopStyleVar();
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(8), px(2)));
  ImDrawList* mdl = ImGui::GetWindowDrawList();
  const float textX = px(52);
  for (std::size_t i = 0; i < chatCache_.size(); i++) {
    const ChatLine& l = chatCache_[i];
    float baseX = ImGui::GetCursorPosX();
    if (l.kind == ChatLine::Kind::User) {
      const ChatLine* prev = i > 0 ? &chatCache_[i - 1] : nullptr;
      bool grouped = prev && prev->kind == ChatLine::Kind::User && prev->who == l.who && prev->time == l.time;
      if (!grouped) {
        ImGui::Dummy(ImVec2(0, px(10)));
        ImVec2 sp = ImGui::GetCursorScreenPos();
        avatar(ImVec2(sp.x + px(18), sp.y + px(18)), px(18), l.who, false, pal_.chat);
        ImGui::SetCursorPosX(baseX + textX);
        ImGui::PushFont(fonts_.bold);
        ImGui::TextColored(f4(l.who == s.myName ? pal_.accent : pal_.text), "%s", l.who.c_str());
        ImGui::PopFont();
        ImGui::SameLine(0, px(8));
        ImGui::PushFont(fonts_.small);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(2));
        ImGui::TextColored(f4(pal_.dim), "Today at %s", l.time.c_str());
        ImGui::PopFont();
        ImGui::SetCursorPosX(baseX + textX);
        ImGui::TextWrapped("%s", l.text.c_str());
        float minY = sp.y + px(38);
        if (ImGui::GetCursorScreenPos().y < minY) ImGui::Dummy(ImVec2(0, minY - ImGui::GetCursorScreenPos().y));
      } else {
        ImGui::SetCursorPosX(baseX + textX);
        ImGui::TextWrapped("%s", l.text.c_str());
      }
    } else {
      // Sistemska poruka ili greska: ikonica u koloni avatara, tekst sivo.
      bool err = l.kind == ChatLine::Kind::Error;
      ImGui::Dummy(ImVec2(0, px(6)));
      ImVec2 sp = ImGui::GetCursorScreenPos();
      const char* icon = err ? ICON_INFO : ICON_LOGIN;
      mdl->AddText(fonts_.regular, fonts_.regular->FontSize, ImVec2(sp.x + px(10), sp.y), err ? pal_.red : pal_.green,
                   icon);
      ImGui::SetCursorPosX(baseX + textX);
      ImGui::PushStyleColor(ImGuiCol_Text, f4(err ? pal_.red : pal_.dim));
      ImGui::TextWrapped("%s", l.text.c_str());
      ImGui::PopStyleColor();
      ImGui::SameLine(0, px(8));
      ImGui::PushFont(fonts_.small);
      ImGui::TextColored(f4(pal_.dim), "%s", l.time.c_str());
      ImGui::PopFont();
    }
  }
  ImGui::Dummy(ImVec2(0, px(8)));
  if (scrollChat_) {
    ImGui::SetScrollHereY(1.0f);
    scrollChat_ = false;
  }
  ImGui::PopStyleVar();
  ImGui::EndChild();

  // Polje za poruku, zaobljeno kao u Discordu, sa dugmetom za slanje.
  ImVec2 ip = ImGui::GetCursorScreenPos();
  float pad = px(18), ih = px(46);
  ImVec2 r0(ip.x + pad, ip.y + px(4)), r1(ip.x + w - pad, ip.y + px(4) + ih);
  dl->AddRectFilled(r0, r1, pal_.input, px(8));
  if (settings_.theme != 1) dl->AddRect(r0, r1, pal_.border, px(8));

  ImGui::BeginDisabled(s.channel == 0);
  ImGui::SetCursorScreenPos(ImVec2(r0.x + px(8), r0.y + (ih - ImGui::GetFrameHeight()) * 0.5f));
  ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  ImGui::SetNextItemWidth(r1.x - r0.x - px(8) - px(46));
  if (focusChat_) {
    ImGui::SetKeyboardFocusHere();
    focusChat_ = false;
  }
  std::string hint = s.channel ? "Message " + channelName(s, s.channel) : "Join a channel to chat";
  bool send = ImGui::InputTextWithHint("##message", hint.c_str(), chatBuf_, sizeof(chatBuf_),
                                       ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(3);

  ImGui::SetCursorScreenPos(ImVec2(r1.x - px(42), r0.y + (ih - px(34)) * 0.5f));
  Palette saved = pal_;
  pal_.panel = pal_.input;
  send |= iconButton("##send", ICON_SEND, "Send (Enter)", chatBuf_[0] ? pal_.accent : pal_.dim, false, 34);
  pal_ = saved;
  ImGui::EndDisabled();
  if (send) {
    core_.sendChat(chatBuf_);
    chatBuf_[0] = 0;
    focusChat_ = true;
  }

  ImGui::EndChild();
  ImGui::PopStyleColor();
}

// -------------------------------------------------------------- prozori --

void App::drawPasswordPopup() {
  if (openPasswordPopup_) {
    ImGui::OpenPopup(ICON_LOCK "  Channel password###password");
    openPasswordPopup_ = false;
  }
  ImGui::SetNextWindowSize(ImVec2(px(360), 0));
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  if (ImGui::BeginPopupModal(ICON_LOCK "  Channel password###password", nullptr, ImGuiWindowFlags_NoResize)) {
    ImGui::TextColored(f4(pal_.dim), "This channel needs a password.");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    bool enter = ImGui::InputTextWithHint("##password", "Password", passwordBuf_, sizeof(passwordBuf_),
                                          ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::Dummy(ImVec2(0, px(4)));
    ImGui::PushStyleColor(ImGuiCol_Button, f4(pal_.accent));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, f4(pal_.accentHover));
    ImGui::PushStyleColor(ImGuiCol_Text, f4(pal_.accentText));
    bool ok = ImGui::Button("Join", ImVec2(px(100), 0));
    ImGui::PopStyleColor(3);
    if (ok || enter) {
      if (pendingJoin_ > 0) core_.join(static_cast<uint8_t>(pendingJoin_), passwordBuf_);
      pendingJoin_ = -1;
      std::memset(passwordBuf_, 0, sizeof(passwordBuf_));
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(px(100), 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
      pendingJoin_ = -1;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
}

void App::drawSettingsWindow() {
  ImGui::SetNextWindowSize(ImVec2(px(540), px(520)), ImGuiCond_Appearing);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  if (!ImGui::Begin(ICON_GEAR "  Settings###settings", &showSettings_,
                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
    ImGui::End();
    return;
  }

  auto deviceCombo = [&](const char* id, const std::vector<AudioEngine::Device>& list, std::string& chosen) {
    bool changed = false;
    const char* preview = chosen.empty() ? "System default" : chosen.c_str();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo(id, preview)) {
      if (ImGui::Selectable("System default", chosen.empty())) {
        chosen.clear();
        changed = true;
      }
      for (const auto& d : list) {
        if (ImGui::Selectable(d.name.c_str(), d.name == chosen)) {
          chosen = d.name;
          changed = true;
        }
      }
      ImGui::EndCombo();
    }
    return changed;
  };

  if (ImGui::BeginTabBar("##tabs")) {
    if (ImGui::BeginTabItem(ICON_MIC "  Voice & Audio")) {
      ImGui::Dummy(ImVec2(0, px(6)));
      bool restart = false;
      sectionLabel(fonts_.smallBold, pal_.dim, "INPUT DEVICE");
      restart |= deviceCombo("##input", audio_.inputDevices(), settings_.inputDevice);
      ImGui::Dummy(ImVec2(0, px(4)));
      sectionLabel(fonts_.smallBold, pal_.dim, "OUTPUT DEVICE");
      restart |= deviceCombo("##output", audio_.outputDevices(), settings_.outputDevice);
      if (restart) {
        restartAudio();
        settings_.save();
      }

      ImGui::Dummy(ImVec2(0, px(10)));
      sectionLabel(fonts_.smallBold, pal_.dim, "INPUT SENSITIVITY");
      // Mjerac: zuto ispod praga (ne salje se), zeleno iznad (salje se).
      {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x, h = px(10);
        auto toX = [&](float db) { return (std::max(-70.0f, std::min(0.0f, db)) + 70.0f) / 70.0f * w; };
        float level = audio_.micMuted ? -90.0f : audio_.inputLevelDb.load();
        float thr = audio_.vadThresholdDb.load();
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), pal_.input, h * 0.5f);
        float lx = toX(level);
        if (lx > 1) dl->AddRectFilled(p, ImVec2(p.x + lx, p.y + h), level >= thr ? pal_.green : pal_.yellow, h * 0.5f);
        float tx = p.x + toX(thr);
        dl->AddRectFilled(ImVec2(tx - px(1.5f), p.y - px(3)), ImVec2(tx + px(1.5f), p.y + h + px(3)), pal_.text);
        ImGui::Dummy(ImVec2(w, h + px(4)));
      }
      float vad = audio_.vadThresholdDb.load();
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SliderFloat("##vad", &vad, -70.0f, -10.0f, "Threshold: %.0f dB")) {
        audio_.vadThresholdDb = vad;
        settings_.vadThresholdDb = vad;
      }
      ImGui::PushFont(fonts_.small);
      ImGui::PushStyleColor(ImGuiCol_Text, f4(pal_.dim));
      ImGui::TextWrapped("Sound quieter than the threshold is not sent. Move it left if people cannot hear "
                         "you, right if they hear your keyboard or fan.");
      ImGui::PopStyleColor();
      ImGui::PopFont();

      ImGui::Dummy(ImVec2(0, px(8)));
      sectionLabel(fonts_.smallBold, pal_.dim, "MICROPHONE GAIN");
      float gain = audio_.inputGain.load();
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SliderFloat("##gain", &gain, 0.0f, 4.0f, "%.1fx")) {
        audio_.inputGain = gain;
        settings_.inputGain = gain;
      }
      sectionLabel(fonts_.smallBold, pal_.dim, "OUTPUT VOLUME");
      float vol = mixer_.volume();
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SliderFloat("##vol", &vol, 0.0f, 2.0f, "%.1fx")) {
        mixer_.setVolume(vol);
        settings_.outputVolume = vol;
      }

      ImGui::Dummy(ImVec2(0, px(8)));
      if (!audioStatus_.empty()) ImGui::TextColored(f4(pal_.red), ICON_INFO "  %s", audioStatus_.c_str());
      if (ImGui::Button("Restart audio")) restartAudio();
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(ICON_SUN "  Appearance")) {
      ImGui::Dummy(ImVec2(0, px(6)));
      sectionLabel(fonts_.smallBold, pal_.dim, "THEME");
      int theme = settings_.theme;
      ImGui::RadioButton("Light", &theme, 0);
      ImGui::RadioButton("Dark", &theme, 1);
      if (theme != settings_.theme) {
        settings_.theme = theme;
        applyTheme();
        settings_.save();
      }
      ImGui::Dummy(ImVec2(0, px(10)));
      sectionLabel(fonts_.smallBold, pal_.dim, "KEYBOARD SHORTCUTS");
      ImGui::TextUnformatted("F9     Mute / unmute microphone");
      ImGui::TextUnformatted("F10    Deafen / undeafen");
      ImGui::TextUnformatted("Enter  Send message");
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
  ImGui::End();
  if (!showSettings_) settings_.save();
}

void App::drawStatsWindow(const Snapshot& s) {
  ImGui::SetNextWindowSize(ImVec2(px(640), px(300)), ImGuiCond_Appearing);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  if (!ImGui::Begin(ICON_CHART "  Voice statistics###stats", &showStats_,
                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
    ImGui::End();
    return;
  }
  ImGui::Text("Packets sent: %llu", static_cast<unsigned long long>(audio_.packetsSent.load()));
  ImGui::SameLine(0, px(24));
  if (s.pingMs >= 0) {
    ImGui::Text("Ping: %d ms", s.pingMs);
  } else {
    ImGui::TextUnformatted("Ping: -");
  }
  ImGui::Dummy(ImVec2(0, px(4)));
  auto stats = mixer_.stats();
  if (stats.empty()) {
    ImGui::TextColored(f4(pal_.dim), "Nobody has spoken in this channel yet.");
  } else if (ImGui::BeginTable("##stats", 8, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
    ImGui::TableSetupColumn("User");
    ImGui::TableSetupColumn("Ping");
    ImGui::TableSetupColumn("Received");
    ImGui::TableSetupColumn("Played");
    ImGui::TableSetupColumn("Lost");
    ImGui::TableSetupColumn("Late");
    ImGui::TableSetupColumn("Underruns");
    ImGui::TableSetupColumn("Buffered");
    ImGui::TableHeadersRow();
    for (const auto& st : stats) {
      std::string name = "#" + std::to_string(st.id);
      for (const auto& ch : s.channels) {
        for (const auto& u : ch.users) {
          if (u.id == st.id) name = u.name;
        }
      }
      int ping = pingOf(s, st.id);
      ImGui::TableNextRow();
      ImGui::TableNextColumn(); ImGui::TextUnformatted(name.c_str());
      ImGui::TableNextColumn();
      if (ping >= 0) ImGui::TextColored(f4(pingColor(ping)), "%d ms", ping); else ImGui::TextUnformatted("-");
      ImGui::TableNextColumn(); ImGui::Text("%llu", static_cast<unsigned long long>(st.jitter.received));
      ImGui::TableNextColumn(); ImGui::Text("%llu", static_cast<unsigned long long>(st.jitter.played));
      ImGui::TableNextColumn(); ImGui::Text("%llu", static_cast<unsigned long long>(st.jitter.lost));
      ImGui::TableNextColumn(); ImGui::Text("%llu", static_cast<unsigned long long>(st.jitter.late));
      ImGui::TableNextColumn(); ImGui::Text("%llu", static_cast<unsigned long long>(st.jitter.underruns));
      ImGui::TableNextColumn(); ImGui::Text("%zu", st.buffered);
    }
    ImGui::EndTable();
  }
  ImGui::End();
}

void App::drawAboutWindow() {
  ImGui::SetNextWindowSize(ImVec2(px(440), 0), ImGuiCond_Appearing);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  if (!ImGui::Begin(ICON_INFO "  About###about", &showAbout_,
                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize)) {
    ImGui::End();
    return;
  }
  ImGui::PushFont(fonts_.title);
  ImGui::TextColored(f4(pal_.accent), "dormick");
  ImGui::PopFont();
  ImGui::TextColored(f4(pal_.dim), "Version 0.3, protocol %d", proto::kVersion);
  ImGui::Dummy(ImVec2(0, px(4)));
  ImGui::TextWrapped("A small voice chat with channels. Audio is sent as Opus (48 kHz, 20 ms frames) "
                     "over a WebSocket, so it works through a Cloudflare Tunnel.");
  ImGui::Dummy(ImVec2(0, px(4)));
  ImGui::PushFont(fonts_.small);
  ImGui::TextColored(f4(pal_.dim), "Libraries: Dear ImGui, GLFW, PortAudio, Opus, IXWebSocket.");
  ImGui::TextColored(f4(pal_.dim), "Fonts: DejaVu Sans, Font Awesome Free (SIL OFL 1.1).");
  ImGui::TextColored(f4(pal_.dim), "github.com/hodzicmirza/dormick");
  ImGui::PopFont();
  ImGui::Dummy(ImVec2(0, px(4)));
  if (ImGui::Button("Close", ImVec2(px(90), 0))) showAbout_ = false;
  ImGui::End();
}

}  // namespace dormick
