#include "gui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "icons.h"
#include "imgui_internal.h"  // gradient inside a rounded rectangle

namespace dormick {

namespace {

constexpr ImU32 rgb(uint32_t hex) {
  return IM_COL32((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF, 0xFF);
}

// Light red theme: white cards on a warm, almost white background.
Palette lightPalette() {
  Palette p;
  p.bg = rgb(0xf8eeee);
  p.panel = rgb(0xffffff);
  p.panelAlt = rgb(0xfbf3f3);
  p.border = rgb(0xecd8d9);
  p.hover = rgb(0xfaf0f0);
  p.text = rgb(0x2b1a1c);
  p.dim = rgb(0x8a6e70);
  p.faint = rgb(0xdfcdce);
  p.accent = rgb(0xd6454f);
  p.accentHover = rgb(0xe25a63);
  p.accentText = rgb(0xffffff);
  p.accentSoft = rgb(0xfbe2e4);
  p.banner1 = rgb(0xcf3f49);
  p.banner2 = rgb(0xec7f86);
  p.green = rgb(0x1c9a52);
  p.red = rgb(0xd0353b);
  p.yellow = rgb(0xc07a0c);
  return p;
}

// Dark variant of the same layout, with the same red accent.
Palette darkPalette() {
  Palette p;
  p.bg = rgb(0x171213);
  p.panel = rgb(0x211a1c);
  p.panelAlt = rgb(0x2b2325);
  p.border = rgb(0x392d2f);
  p.hover = rgb(0x2a2123);
  p.text = rgb(0xf1e4e5);
  p.dim = rgb(0xa79294);
  p.faint = rgb(0x4d3e40);
  p.accent = rgb(0xdc4f59);
  p.accentHover = rgb(0xe8666f);
  p.accentText = rgb(0xffffff);
  p.accentSoft = rgb(0x45262a);
  p.banner1 = rgb(0x8f2b33);
  p.banner2 = rgb(0xd2505a);
  p.green = rgb(0x3ecf7a);
  p.red = rgb(0xff6b6b);
  p.yellow = rgb(0xf0b94a);
  return p;
}

ImVec4 f4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

// The same color, but see-through (alpha 0-255).
ImU32 alpha(ImU32 c, int a) { return (c & 0x00FFFFFF) | (static_cast<ImU32>(a) << 24); }

void copyTo(char* buf, std::size_t size, const std::string& s) { std::snprintf(buf, size, "%s", s.c_str()); }

bool contains(const std::vector<uint16_t>& v, uint16_t x) { return std::find(v.begin(), v.end(), x) != v.end(); }

ImVec2 textSize(ImFont* f, const char* t) { return f->CalcTextSizeA(f->FontSize, FLT_MAX, 0.0f, t); }

// A steady color for each name, so people are easy to tell apart in the lists and the chat.
ImU32 nameColor(const std::string& name, bool dark) {
  static const ImU32 light[] = {rgb(0x8a3ffc), rgb(0x0b6e99), rgb(0x9a5b00), rgb(0x2b7a3d), rgb(0xa8327d), rgb(0x3b5bb5)};
  static const ImU32 onDark[] = {rgb(0xc3a0ff), rgb(0x6cc7ea), rgb(0xe7b368), rgb(0x86d29a), rgb(0xf095cf), rgb(0x9db6ff)};
  unsigned h = 0;
  for (unsigned char c : name) h = h * 31 + c;
  return (dark ? onDark : light)[h % 6];
}

// Label above a field in windows ("Server address:").
void label(ImU32 color, const char* text) {
  ImGui::PushStyleColor(ImGuiCol_Text, color);
  ImGui::TextUnformatted(text);
  ImGui::PopStyleColor();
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
  mixer_.setLeveling(settings_.leveling);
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

void App::setTheme(int theme) {
  if (theme == settings_.theme) return;
  settings_.theme = theme;
  settings_.save();
  applyTheme();
}

void App::setLeveling(bool on) {
  mixer_.setLeveling(on);
  settings_.leveling = on;
  settings_.save();
}

bool App::animating() const {
  return !talking_.empty() || audio_.transmitting.load() || showSettings_ || prevState_ == ConnState::Connecting ||
         prevState_ == ConnState::LoggingIn;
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

// ---------------------------------------------------------------- theme --

void App::applyTheme() {
  pal_ = settings_.theme == 1 ? darkPalette() : lightPalette();

  ImGuiStyle& st = ImGui::GetStyle();
  st = ImGuiStyle();
  st.WindowRounding = 12;
  st.ChildRounding = 10;
  st.FrameRounding = 8;
  st.PopupRounding = 10;
  st.ScrollbarRounding = 8;
  st.GrabRounding = 8;
  st.TabRounding = 8;
  st.WindowBorderSize = 1;
  st.ChildBorderSize = 1;
  st.FrameBorderSize = 1;
  st.PopupBorderSize = 1;
  st.WindowPadding = ImVec2(16, 14);
  st.FramePadding = ImVec2(11, 6);
  st.ItemSpacing = ImVec2(8, 7);
  st.ItemInnerSpacing = ImVec2(8, 4);
  st.ScrollbarSize = 10;
  st.GrabMinSize = 16;
  st.WindowTitleAlign = ImVec2(0.0f, 0.5f);
  st.TabBarBorderSize = 1;

  ImVec4* c = st.Colors;
  c[ImGuiCol_Text] = f4(pal_.text);
  c[ImGuiCol_TextDisabled] = f4(pal_.dim);
  c[ImGuiCol_WindowBg] = f4(pal_.panel);
  c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_PopupBg] = f4(pal_.panel);
  c[ImGuiCol_Border] = f4(pal_.border);
  c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_FrameBg] = f4(pal_.panelAlt);
  c[ImGuiCol_FrameBgHovered] = f4(pal_.hover);
  c[ImGuiCol_FrameBgActive] = f4(pal_.hover);
  c[ImGuiCol_TitleBg] = f4(pal_.panel);
  c[ImGuiCol_TitleBgActive] = f4(pal_.panel);
  c[ImGuiCol_TitleBgCollapsed] = f4(pal_.panel);
  c[ImGuiCol_MenuBarBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_ScrollbarGrab] = f4(pal_.faint);
  c[ImGuiCol_ScrollbarGrabHovered] = f4(pal_.dim);
  c[ImGuiCol_ScrollbarGrabActive] = f4(pal_.accent);
  c[ImGuiCol_CheckMark] = f4(pal_.accent);
  c[ImGuiCol_SliderGrab] = f4(pal_.accent);
  c[ImGuiCol_SliderGrabActive] = f4(pal_.accentHover);
  c[ImGuiCol_Button] = f4(pal_.panelAlt);
  c[ImGuiCol_ButtonHovered] = f4(pal_.accentSoft);
  c[ImGuiCol_ButtonActive] = f4(pal_.accentSoft);
  c[ImGuiCol_Header] = f4(pal_.accentSoft);
  c[ImGuiCol_HeaderHovered] = f4(pal_.hover);
  c[ImGuiCol_HeaderActive] = f4(pal_.accentSoft);
  c[ImGuiCol_Separator] = f4(pal_.border);
  c[ImGuiCol_ResizeGrip] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_ResizeGripHovered] = f4(pal_.faint);
  c[ImGuiCol_ResizeGripActive] = f4(pal_.accent);
  c[ImGuiCol_Tab] = f4(pal_.panel);
  c[ImGuiCol_TabHovered] = f4(pal_.hover);
  c[ImGuiCol_TabSelected] = f4(pal_.accentSoft);
  c[ImGuiCol_TabSelectedOverline] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_TableHeaderBg] = f4(pal_.panelAlt);
  c[ImGuiCol_TableBorderStrong] = f4(pal_.border);
  c[ImGuiCol_TableBorderLight] = f4(pal_.border);
  c[ImGuiCol_TableRowBgAlt] = f4(alpha(pal_.text, 6));
  c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.35f);
  c[ImGuiCol_NavCursor] = f4(pal_.accent);
  c[ImGuiCol_TextSelectedBg] = f4(alpha(pal_.accent, 80));

  st.ScaleAllSizes(fonts_.scale);
}

// ------------------------------------------------------ drawing helpers --

// Rounded rectangle with a color gradient from left to right.
// (ImGui has no such shape, so we draw a plain one and then recolor its corners.)
void App::drawBanner(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, bool allCorners) const {
  int first = dl->VtxBuffer.Size;
  dl->AddRectFilled(a, b, IM_COL32_WHITE, rounding, allCorners ? ImDrawFlags_RoundCornersAll : ImDrawFlags_RoundCornersTop);
  ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, first, dl->VtxBuffer.Size, a, ImVec2(b.x, a.y), pal_.banner1,
                                                pal_.banner2);
}

// A person: colored circle with the first letter of the name, and a green ring while they speak.
void App::drawAvatar(ImDrawList* dl, ImVec2 center, float radius, const proto::UserInfo& u, bool talking) const {
  ImU32 color = nameColor(u.name, settings_.theme == 1);
  dl->AddCircleFilled(center, radius, alpha(color, 45));
  // The first letter can be more than one byte (Đ, Č); following bytes start with the bits 10.
  std::size_t n = 1;
  while (n < u.name.size() && (static_cast<unsigned char>(u.name[n]) & 0xC0) == 0x80) n++;
  std::string letter = u.name.substr(0, n);
  if (n == 1 && letter[0] >= 'a' && letter[0] <= 'z') letter[0] = static_cast<char>(letter[0] - 'a' + 'A');
  ImFont* f = fonts_.smallBold;
  ImVec2 ts = textSize(f, letter.c_str());
  dl->AddText(f, f->FontSize, ImVec2(center.x - ts.x * 0.5f, center.y - ts.y * 0.5f), color, letter.c_str());
  if (talking) dl->AddCircle(center, radius + px(1.5f), pal_.green, 0, px(2));
}

// Muted microphone and deafened icons after a name. Returns where the next thing can go.
float App::drawStateIcons(ImDrawList* dl, float x, float centerY, uint8_t flags) const {
  ImFont* f = fonts_.small;
  if (flags & proto::kFlagMicMuted) {
    ImVec2 ts = textSize(f, ICON_MIC_SLASH);
    dl->AddText(f, f->FontSize, ImVec2(x, centerY - ts.y * 0.5f), pal_.red, ICON_MIC_SLASH);
    x += ts.x + px(5);
  }
  if (flags & proto::kFlagDeafened) {
    ImVec2 ts = textSize(f, ICON_HEADPHONES);
    dl->AddText(f, f->FontSize, ImVec2(x, centerY - ts.y * 0.5f), pal_.red, ICON_HEADPHONES);
    dl->AddLine(ImVec2(x, centerY - px(6)), ImVec2(x + ts.x, centerY + px(6)), pal_.red, px(1.6f));
    x += ts.x + px(5);
  }
  return x;
}

// Toolbar button: icon only. It gets a soft background under the mouse and a red one
// while it is on (e.g. muted microphone).
bool App::toolButton(const char* id, const char* icon, const char* tooltip, ImU32 color, bool pressed, bool slashed,
                     bool enabled) {
  float sz = px(36);
  ImVec2 p = ImGui::GetCursorScreenPos();
  bool clicked = ImGui::InvisibleButton(id, ImVec2(sz, sz)) && enabled;
  bool hovered = ImGui::IsItemHovered() && enabled;
  bool held = ImGui::IsItemActive() && enabled;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImU32 under = pressed || held ? pal_.accentSoft : hovered ? pal_.panel : pal_.bg;
  dl->AddRectFilled(p, ImVec2(p.x + sz, p.y + sz), under, px(9));
  ImFont* f = fonts_.icons;
  ImVec2 ts = textSize(f, icon);
  ImVec2 tp(p.x + (sz - ts.x) * 0.5f, p.y + (sz - ts.y) * 0.5f);
  dl->AddText(f, f->FontSize, tp, enabled ? color : pal_.faint, icon);
  if (slashed) {
    ImVec2 a(tp.x, p.y + px(10)), b(tp.x + ts.x, p.y + sz - px(10));
    dl->AddLine(a, b, under, px(5));
    dl->AddLine(a, b, pal_.red, px(2));
  }
  if (ImGui::IsItemHovered() && tooltip) ImGui::SetTooltip("%s", tooltip);
  return clicked;
}

void App::toolSeparator() {
  ImGui::SameLine(0, px(7));
  ImVec2 p = ImGui::GetCursorScreenPos();
  float x = std::floor(p.x) + 0.5f;
  ImGui::GetWindowDrawList()->AddLine(ImVec2(x, p.y + px(9)), ImVec2(x, p.y + px(27)), pal_.faint);
  ImGui::Dummy(ImVec2(px(1), px(36)));
  ImGui::SameLine(0, px(7));
}

// Three small bars like on a phone, and the number: "||| 23 ms", aligned to the right.
void App::drawPing(ImDrawList* dl, float right, float centerY, int ms, ImU32 textColor) const {
  char text[16];
  if (ms >= 0) {
    std::snprintf(text, sizeof(text), "%d ms", ms);
  } else {
    std::snprintf(text, sizeof(text), "- ms");
  }
  ImFont* f = fonts_.small;
  ImVec2 ts = textSize(f, text);
  ImU32 color = textColor ? textColor : pingColor(ms);
  dl->AddText(f, f->FontSize, ImVec2(right - ts.x, centerY - ts.y * 0.5f), color, text);
  int bars = ms < 0 ? 0 : ms < 80 ? 3 : ms < 160 ? 2 : 1;
  float x = std::floor(right - px(62));
  float bottom = std::floor(centerY + px(5));
  for (int i = 0; i < 3; i++) {
    float h = px(4.0f + 3.0f * i);
    dl->AddRectFilled(ImVec2(x, bottom - h), ImVec2(x + px(3), bottom), i < bars ? color : pal_.faint, px(1));
    x += px(5);
  }
}

// Level meter: a thin rounded bar, green, then yellow and red when it gets too loud.
void App::drawMeter(ImDrawList* dl, ImVec2 a, ImVec2 b, float db) const {
  float r = (b.y - a.y) * 0.5f;
  dl->AddRectFilled(a, b, pal_.faint, r);
  float part = (std::max(-50.0f, std::min(0.0f, db)) + 50.0f) / 50.0f;  // -50 dB .. 0 dB
  float w = (b.x - a.x) * part;
  if (w < r * 2) return;
  ImU32 color = part < 0.72f ? pal_.green : part < 0.88f ? pal_.yellow : pal_.red;
  dl->AddRectFilled(a, ImVec2(a.x + w, b.y), color, r);
}

// Title in the info panel: icon, name in bold and what it is ("voice channel").
void App::heading(const char* icon, const std::string& title, const char* kind) {
  ImGui::PushFont(fonts_.bold);
  ImGui::PushStyleColor(ImGuiCol_Text, pal_.accent);
  ImGui::TextUnformatted(icon);
  ImGui::PopStyleColor();
  ImGui::SameLine();
  ImGui::TextUnformatted(title.c_str());
  ImGui::PopFont();
  ImGui::SameLine();
  ImGui::PushFont(fonts_.small);
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(3));
  ImGui::TextColored(f4(pal_.dim), "%s", kind);
  ImGui::PopFont();
  ImGui::Dummy(ImVec2(0, px(2)));
}

// The red button for the main action (Connect, Join).
bool App::accentButton(const char* text, ImVec2 size) {
  ImGui::PushStyleColor(ImGuiCol_Button, f4(pal_.accent));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, f4(pal_.accentHover));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, f4(pal_.accent));
  ImGui::PushStyleColor(ImGuiCol_Text, f4(pal_.accentText));
  ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
  bool clicked = ImGui::Button(text, size);
  ImGui::PopStyleColor(5);
  return clicked;
}

// One row in the info panel: "Ping:      23 ms".
void App::infoRow(const char* name, const char* value, ImU32 color) {
  ImGui::PushStyleColor(ImGuiCol_Text, pal_.dim);
  ImGui::TextUnformatted(name);
  ImGui::PopStyleColor();
  ImGui::SameLine(px(150));
  ImGui::PushStyleColor(ImGuiCol_Text, color ? color : pal_.text);
  ImGui::TextUnformatted(value);
  ImGui::PopStyleColor();
}

ImU32 App::pingColor(int ms) const {
  if (ms < 0) return pal_.dim;
  if (ms < 80) return pal_.green;
  if (ms < 160) return pal_.yellow;
  return pal_.red;
}

int App::pingOf(const Snapshot& s, uint16_t id) const {
  if (id == s.myId) return s.pingMs;  // we measure our own ping, it is fresher
  auto it = s.pings.find(id);
  return it == s.pings.end() ? -1 : it->second;
}

bool App::isTalking(const Snapshot& s, uint16_t id) const {
  if (id == s.myId) return audio_.transmitting.load() && s.channel != 0;
  return contains(talking_, id);
}

// How loud somebody is right now (for the meters), in decibels.
float App::levelOf(const Snapshot& s, uint16_t id) const {
  if (!isTalking(s, id)) return -90.0f;
  if (id == s.myId) return audio_.inputLevelDb.load();
  for (const auto& v : voices_) {
    if (v.id == id) return v.levelDb;
  }
  return -90.0f;
}

// What the same-loudness feature does with this person: "+12 dB", or "" if nothing is known yet.
std::string App::gainText(uint16_t id) const {
  if (!settings_.leveling) return "";
  for (const auto& v : voices_) {
    if (v.id != id) continue;
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%+.0f dB", v.gainDb);
    return buf;
  }
  return "";
}

std::string App::channelName(const Snapshot& s, int id) const {
  const proto::ChannelInfo* ch = findChannel(s, id);
  return ch ? ch->name : "";
}

const proto::ChannelInfo* App::findChannel(const Snapshot& s, int id) const {
  for (const auto& ch : s.channels) {
    if (ch.id == id) return &ch;
  }
  return nullptr;
}

const proto::UserInfo* App::findUser(const Snapshot& s, uint16_t id, int* channelOut) const {
  for (const auto& ch : s.channels) {
    for (const auto& u : ch.users) {
      if (u.id == id) {
        if (channelOut) *channelOut = ch.id;
        return &u;
      }
    }
  }
  for (const auto& u : s.lobby) {
    if (u.id == id) {
      if (channelOut) *channelOut = 0;
      return &u;
    }
  }
  return nullptr;
}

// ---------------------------------------------------------------- frame --

void App::frame() {
  core_.tick();
  Snapshot s = core_.snapshot();
  talking_ = mixer_.talking();
  voices_ = mixer_.stats();

  // When we connect, the connect window closes by itself; when the connection drops, it opens.
  if (s.state == ConnState::Connected && prevState_ != ConnState::Connected) {
    showConnect_ = false;
    sel_ = Sel::Server;
    focusChat_ = true;
  }
  if (s.state == ConnState::Disconnected && prevState_ == ConnState::Connected) showConnect_ = true;
  prevState_ = s.state;

  if (!ImGui::GetIO().WantTextInput) {
    if (ImGui::IsKeyPressed(ImGuiKey_F9, false)) toggleMute();
    if (ImGui::IsKeyPressed(ImGuiKey_F10, false)) toggleDeafen();
  }

  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->WorkPos);
  ImGui::SetNextWindowSize(vp->WorkSize);
  ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                           ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse |
                           ImGuiWindowFlags_MenuBar;
  // Padding applies only to the main window; tooltips and menus keep their own.
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(12), px(6)));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, f4(pal_.bg));
  ImGui::Begin("##root", nullptr, flags);
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(3);

  drawMenuBar(s);
  float gap = px(10);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
  drawToolbar(s);

  // Layout: tree and info panel at the top, the log with chat below, the status bar at the very bottom.
  ImVec2 avail = ImGui::GetContentRegionAvail();
  float statusH = px(20);
  float mainH = avail.y - statusH - gap;
  float logH = std::max(px(160), mainH * 0.32f);
  float topH = mainH - logH - gap;
  float treeW = std::clamp(avail.x * 0.38f, px(270), px(420));

  // A card: a panel with rounded corners and a thin border.
  auto beginCard = [&](const char* id, ImVec2 size, float padding, ImGuiWindowFlags cardFlags) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, f4(pal_.panel));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padding, padding));
    ImGui::BeginChild(id, size, ImGuiChildFlags_Borders, cardFlags);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
  };
  const ImGuiWindowFlags still = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

  beginCard("##tree", ImVec2(treeW, topH), px(8), ImGuiWindowFlags_None);
  drawTree(s);
  ImGui::EndChild();
  ImGui::SameLine();
  beginCard("##info", ImVec2(0, topH), 0, still);
  drawInfo(s);
  ImGui::EndChild();
  beginCard("##logpane", ImVec2(0, logH), px(10), still);
  drawLog(s);
  ImGui::EndChild();
  drawStatusBar(s);

  ImGui::PopStyleVar();
  ImGui::End();

  if (showConnect_ && s.state != ConnState::Connected) drawConnectWindow(s);
  drawPasswordPopup();
  if (showSettings_) drawSettingsWindow();
  if (showStats_) drawStatsWindow(s);
  if (showAbout_) drawAboutWindow();
}

// ----------------------------------------------------------------- menu --

void App::drawMenuBar(const Snapshot& s) {
  if (!ImGui::BeginMenuBar()) return;
  bool connected = s.state == ConnState::Connected;
  if (ImGui::BeginMenu("Connection")) {
    if (ImGui::MenuItem("Connect...", nullptr, false, !connected)) showConnect_ = true;
    if (ImGui::MenuItem("Disconnect", nullptr, false, s.state != ConnState::Disconnected)) {
      core_.disconnect();
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Quit")) quit_ = true;
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("Self")) {
    if (ImGui::MenuItem("Mute microphone", "F9", audio_.micMuted)) toggleMute();
    if (ImGui::MenuItem("Deafen", "F10", audio_.deafened)) toggleDeafen();
    ImGui::Separator();
    if (ImGui::MenuItem("Leave channel", nullptr, false, connected && s.channel != 0)) {
      core_.leave();
    }
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("Settings")) {
    if (ImGui::MenuItem("Voice & audio...")) showSettings_ = true;
    if (ImGui::BeginMenu("Theme")) {
      if (ImGui::MenuItem("Light red", nullptr, settings_.theme != 1)) setTheme(0);
      if (ImGui::MenuItem("Dark", nullptr, settings_.theme == 1)) setTheme(1);
      ImGui::EndMenu();
    }
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("Help")) {
    if (ImGui::MenuItem("Voice statistics")) showStats_ = true;
    if (ImGui::MenuItem("About Dormick")) showAbout_ = true;
    ImGui::EndMenu();
  }
  ImGui::EndMenuBar();
}

// -------------------------------------------------------------- toolbar --

void App::drawToolbar(const Snapshot& s) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p = ImGui::GetCursorScreenPos();
  float w = ImGui::GetContentRegionAvail().x;
  bool connected = s.state == ConnState::Connected;
  bool mic = audio_.micMuted, deaf = audio_.deafened;
  ImGui::SetCursorScreenPos(ImVec2(p.x - px(6), p.y));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(3), 0));
  if (toolButton("##connect", ICON_PLUG, "Connect to a server", pal_.text, false, false, !connected)) {
    showConnect_ = true;
  }
  ImGui::SameLine();
  if (toolButton("##disconnect", ICON_LOGOUT, "Disconnect", pal_.text, false, false,
                 s.state != ConnState::Disconnected)) {
    core_.disconnect();
  }
  toolSeparator();
  if (toolButton("##mic", mic ? ICON_MIC_SLASH : ICON_MIC, mic ? "Unmute microphone (F9)" : "Mute microphone (F9)",
                 mic ? pal_.red : pal_.text, mic)) {
    toggleMute();
  }
  ImGui::SameLine();
  if (toolButton("##deaf", ICON_HEADPHONES, deaf ? "Undeafen (F10)" : "Deafen (F10)", deaf ? pal_.red : pal_.text, deaf,
                 deaf)) {
    toggleDeafen();
  }
  ImGui::SameLine();
  if (toolButton("##leave", ICON_PHONE_SLASH, "Leave channel", pal_.text, false, false,
                 connected && s.channel != 0)) {
    core_.leave();
  }
  toolSeparator();
  if (toolButton("##settings", ICON_GEAR, "Voice & audio settings", pal_.text, showSettings_)) {
    showSettings_ = !showSettings_;
  }
  ImGui::SameLine();
  if (toolButton("##stats", ICON_CHART, "Voice statistics", pal_.text, showStats_)) showStats_ = !showStats_;
  ImGui::SameLine();
  bool level = settings_.leveling;
  if (toolButton("##level", ICON_SLIDERS,
                 level ? "Same loudness for everyone: on" : "Same loudness for everyone: off",
                 level ? pal_.accent : pal_.text, level)) {
    setLeveling(!level);
  }
  toolSeparator();
  bool dark = settings_.theme == 1;
  if (toolButton("##theme", dark ? ICON_SUN : ICON_MOON, dark ? "Light red theme" : "Dark theme", pal_.text)) {
    setTheme(dark ? 0 : 1);
  }
  ImGui::SameLine();
  if (toolButton("##about", ICON_INFO, "About Dormick", pal_.text, showAbout_)) showAbout_ = !showAbout_;
  ImGui::PopStyleVar();

  // Right: a pill with a light that is on while your voice is going to the server, and its level.
  bool inChannel = connected && s.channel != 0;
  bool speaking = inChannel && audio_.transmitting.load();
  ImFont* f = fonts_.small;
  const char* txt = !connected   ? "Offline"
                    : !inChannel ? "Not in a channel"
                    : speaking   ? "Transmitting"
                    : deaf       ? "Deafened"
                    : mic        ? "Microphone muted"
                                 : "Voice ready";
  ImVec2 ts = textSize(f, txt);
  float meterW = inChannel ? px(80) : 0.0f;
  float pillW = px(14) + px(16) + ts.x + (inChannel ? px(10) + meterW : 0.0f) + px(14);
  ImVec2 a(p.x + w - pillW, p.y + px(3)), b(p.x + w, p.y + px(33));
  float cy = (a.y + b.y) * 0.5f;
  dl->AddRectFilled(a, b, pal_.panel, px(15));
  dl->AddRect(a, b, speaking ? pal_.green : pal_.border, px(15));
  ImU32 lamp = speaking ? pal_.green : (connected && (mic || deaf)) ? pal_.red : inChannel ? pal_.dim : pal_.faint;
  float x = a.x + px(18);
  if (speaking) dl->AddCircleFilled(ImVec2(x, cy), px(7), alpha(pal_.green, 70));
  dl->AddCircleFilled(ImVec2(x, cy), px(4), lamp);
  x += px(12);
  dl->AddText(f, f->FontSize, ImVec2(x, cy - ts.y * 0.5f), speaking ? pal_.green : pal_.text, txt);
  if (inChannel) {
    x += ts.x + px(10);
    drawMeter(dl, ImVec2(x, cy - px(3)), ImVec2(x + meterW, cy + px(3)),
              speaking ? audio_.inputLevelDb.load() : -90.0f);
  }

  ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + px(36) + ImGui::GetStyle().ItemSpacing.y));
}

// ----------------------------------------------------------------- tree --

void App::drawTreeRow(int level, const char* icon, const proto::UserInfo* avatarOf, const std::string& text,
                      const char* right, bool current, bool selected, int pingMs, bool talking, bool* clicked,
                      bool* doubleClicked) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p = ImGui::GetCursorScreenPos();
  float w = ImGui::GetContentRegionAvail().x;
  float h = px(28);
  ImGui::InvisibleButton("##row", ImVec2(w, h));
  bool hovered = ImGui::IsItemHovered();
  *clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left) || ImGui::IsItemClicked(ImGuiMouseButton_Right);
  *doubleClicked = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);

  if (selected || hovered) {
    dl->AddRectFilled(ImVec2(p.x, p.y + px(1)), ImVec2(p.x + w, p.y + h - px(1)),
                      selected ? pal_.accentSoft : pal_.hover, px(7));
  }

  float cy = p.y + h * 0.5f;
  float ix = p.x + px(17) + level * px(18);
  if (avatarOf) {
    drawAvatar(dl, ImVec2(ix, cy), px(10), *avatarOf, talking);
  } else {
    ImFont* rf = fonts_.regular;
    ImVec2 is = textSize(rf, icon);
    dl->AddText(rf, rf->FontSize, ImVec2(ix - is.x * 0.5f, cy - is.y * 0.5f), current ? pal_.accent : pal_.dim, icon);
  }

  // Ping of a person, or the number of users in a channel, on the far right.
  float end = p.x + w - px(8);
  if (right) {
    ImFont* sf = fonts_.small;
    ImVec2 rs = textSize(sf, right);
    dl->AddText(sf, sf->FontSize, ImVec2(end - rs.x, cy - rs.y * 0.5f), pal_.dim, right);
    end -= rs.x + px(8);
  } else if (avatarOf) {
    drawPing(dl, end, cy, pingMs);
    end -= px(70);
  }

  // A long name must not run into what is on the right.
  ImFont* f = current ? fonts_.bold : fonts_.regular;
  float tx = ix + px(18);
  ImVec2 ts = textSize(f, text.c_str());
  dl->PushClipRect(p, ImVec2(end, p.y + h), true);
  dl->AddText(f, f->FontSize, ImVec2(tx, cy - ts.y * 0.5f), talking ? pal_.green : pal_.text, text.c_str());
  if (avatarOf) drawStateIcons(dl, tx + ts.x + px(8), cy, avatarOf->flags);
  dl->PopClipRect();
}

void App::drawTree(const Snapshot& s) {
  if (s.state != ConnState::Connected) {
    ImGui::SetCursorPos(ImVec2(px(16), px(14)));
    ImGui::BeginGroup();
    ImGui::TextUnformatted(s.state == ConnState::Disconnected ? "Not connected" : connStateText(s.state));
    ImGui::PushFont(fonts_.small);
    ImGui::PushStyleColor(ImGuiCol_Text, pal_.dim);
    ImGui::TextWrapped("Channels appear here when you connect.");
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImGui::EndGroup();
    return;
  }

  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
  bool clicked = false, dbl = false;

  // Root of the tree: the server.
  std::size_t online = s.lobby.size();
  for (const auto& ch : s.channels) online += ch.users.size();
  char right[48];
  std::snprintf(right, sizeof(right), "%zu online", online);
  ImGui::PushID("server");
  drawTreeRow(0, ICON_SERVER, nullptr, s.serverName, right, true, sel_ == Sel::Server, 0, false, &clicked, &dbl);
  if (clicked) sel_ = Sel::Server;
  ImGui::PopID();

  auto userRows = [&](const std::vector<proto::UserInfo>& users) {
    for (const auto& u : users) {
      bool me = u.id == s.myId;
      bool talk = isTalking(s, u.id);
      ImGui::PushID(u.id);
      bool sel = sel_ == Sel::User && selId_ == u.id;
      drawTreeRow(1, nullptr, &u, me ? u.name + " (you)" : u.name, nullptr, me, sel, pingOf(s, u.id), talk, &clicked,
                  &dbl);
      if (clicked) {
        sel_ = Sel::User;
        selId_ = u.id;
      }
      if (ImGui::IsItemHovered()) {
        int ping = pingOf(s, u.id);
        std::string tip = u.name + (me ? " (you)" : "");
        tip += ping >= 0 ? "\nPing: " + std::to_string(ping) + " ms" : "\nPing: not measured yet";
        if (talk) tip += "\nSpeaking";
        std::string gain = gainText(u.id);
        if (!gain.empty()) tip += "\nLoudness changed by " + gain;
        if (u.flags & proto::kFlagMicMuted) tip += "\nMicrophone muted";
        if (u.flags & proto::kFlagDeafened) tip += "\nDeafened";
        ImGui::SetTooltip("%s", tip.c_str());
      }
      if (me && ImGui::BeginPopupContextItem("##userctx")) {
        if (ImGui::MenuItem("Mute microphone", "F9", audio_.micMuted)) toggleMute();
        if (ImGui::MenuItem("Deafen", "F10", audio_.deafened)) toggleDeafen();
        if (s.channel != 0 && ImGui::MenuItem("Leave channel")) core_.leave();
        ImGui::EndPopup();
      }
      ImGui::PopID();
    }
  };

  // Channels, and under each one the users in it.
  for (const auto& ch : s.channels) {
    bool current = ch.id == s.channel;
    std::snprintf(right, sizeof(right), "%zu / %u", ch.users.size(), ch.maxUsers);
    ImGui::PushID(1000 + ch.id);
    bool sel = sel_ == Sel::Channel && selId_ == ch.id;
    drawTreeRow(0, ch.hasPassword ? ICON_LOCK : ICON_VOLUME, nullptr, ch.name, right, current, sel, 0, false, &clicked,
                &dbl);
    if (clicked) {
      sel_ = Sel::Channel;
      selId_ = ch.id;
    }
    if (dbl && !current) requestJoin(ch);
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s", current ? "You are in this channel" : "Double-click to join");
    }
    if (ImGui::BeginPopupContextItem("##chctx")) {
      if (ImGui::MenuItem("Join channel", nullptr, false, !current)) requestJoin(ch);
      if (ImGui::MenuItem("Leave channel", nullptr, false, current)) core_.leave();
      ImGui::EndPopup();
    }
    userRows(ch.users);
    ImGui::PopID();
  }

  // Users who are in no channel.
  if (!s.lobby.empty()) {
    std::snprintf(right, sizeof(right), "%zu", s.lobby.size());
    ImGui::PushID("lobby");
    drawTreeRow(0, ICON_USERS, nullptr, "Not in a channel", right, false, false, 0, false, &clicked, &dbl);
    userRows(s.lobby);
    ImGui::PopID();
  }
  ImGui::PopStyleVar();
}

// ------------------------------------------------------------ info panel --

// One person in the channel view: avatar, name, level meter, loudness change and ping.
void App::drawPerson(const Snapshot& s, const proto::UserInfo& u, bool sameChannel, float width) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p = ImGui::GetCursorScreenPos();
  float h = px(34);
  ImGui::PushID(u.id);
  if (ImGui::InvisibleButton("##person", ImVec2(width, h))) {
    sel_ = Sel::User;
    selId_ = u.id;
  }
  ImGui::PopID();
  ImVec2 q(p.x + width, p.y + h);
  bool me = u.id == s.myId, talk = isTalking(s, u.id);
  std::string gain = me ? "" : gainText(u.id);
  if (ImGui::IsItemHovered()) {
    dl->AddRectFilled(p, q, pal_.hover, px(8));
    if (sameChannel && !gain.empty()) {
      ImGui::SetTooltip("Loudness changed by %s, so everyone sounds the same.", gain.c_str());
    }
  }

  float cy = p.y + h * 0.5f;
  drawAvatar(dl, ImVec2(p.x + px(20), cy), px(12), u, talk);

  // The meter is shown only in my channel: I do not hear the others.
  float meterW = sameChannel ? std::min(px(150), width * 0.30f) : 0.0f;
  float meterX = q.x - px(138) - meterW;
  ImFont* f = me ? fonts_.bold : fonts_.regular;
  std::string name = u.name + (me ? " (you)" : "");
  float tx = p.x + px(42);
  dl->PushClipRect(p, ImVec2(sameChannel ? meterX - px(8) : q.x - px(76), q.y), true);
  dl->AddText(f, f->FontSize, ImVec2(tx, cy - f->FontSize * 0.5f), talk ? pal_.green : pal_.text, name.c_str());
  drawStateIcons(dl, tx + textSize(f, name.c_str()).x + px(8), cy, u.flags);
  dl->PopClipRect();
  if (sameChannel) {
    drawMeter(dl, ImVec2(meterX, cy - px(3)), ImVec2(meterX + meterW, cy + px(3)), levelOf(s, u.id));
    ImFont* sf = fonts_.small;
    dl->AddText(sf, sf->FontSize, ImVec2(meterX + meterW + px(10), cy - sf->FontSize * 0.5f), pal_.dim, gain.c_str());
  }
  drawPing(dl, q.x - px(8), cy, pingOf(s, u.id));
}

void App::drawInfo(const Snapshot& s) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p = ImGui::GetCursorScreenPos();
  float w = ImGui::GetContentRegionAvail().x;

  // Banner: gradient from red to light red, with the logo.
  float bh = px(64);
  drawBanner(dl, p, ImVec2(p.x + w, p.y + bh), ImGui::GetStyle().ChildRounding);
  ImFont* tf = fonts_.title;
  dl->AddText(tf, tf->FontSize, ImVec2(p.x + px(18), p.y + px(9)), IM_COL32_WHITE, "dormick");
  ImFont* sf = fonts_.small;
  dl->AddText(sf, sf->FontSize, ImVec2(p.x + px(19), p.y + px(37)), IM_COL32(255, 255, 255, 225), "voice chat");
  if (s.state == ConnState::Connected) {
    ImFont* bf = fonts_.bold;
    ImVec2 ns = textSize(bf, s.serverName.c_str());
    float nx = std::max(p.x + px(140), p.x + w - ns.x - px(16));
    dl->AddText(bf, bf->FontSize, ImVec2(nx, p.y + px(12)), IM_COL32_WHITE, s.serverName.c_str());
    ImVec2 us = textSize(sf, s.url.c_str());
    float ux = std::max(p.x + px(140), p.x + w - us.x - px(16));
    dl->AddText(sf, sf->FontSize, ImVec2(ux, p.y + px(37)), IM_COL32(255, 255, 255, 225), s.url.c_str());
  }
  ImGui::Dummy(ImVec2(w, bh));

  ImGui::SetCursorPos(ImVec2(px(18), bh + px(14)));
  ImGui::BeginGroup();
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(8), px(5)));
  char buf[160];

  if (s.state != ConnState::Connected) {
    bool busy = s.state != ConnState::Disconnected;
    heading(ICON_PLUG, busy ? connStateText(s.state) : "Not connected", "");
    infoRow("Server:", serverBuf_[0] ? serverBuf_ : "-");
    infoRow("Nickname:", nameBuf_[0] ? nameBuf_ : "-");
    if (!s.lastError.empty()) {
      ImGui::Dummy(ImVec2(0, px(4)));
      ImGui::PushStyleColor(ImGuiCol_Text, pal_.red);
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - px(32));
      ImGui::TextWrapped("%s", s.lastError.c_str());
      ImGui::PopTextWrapPos();
      ImGui::PopStyleColor();
    }
    ImGui::Dummy(ImVec2(0, px(6)));
    ImGui::BeginDisabled(busy);
    if (accentButton(ICON_PLUG "  Connect...")) showConnect_ = true;
    ImGui::EndDisabled();
    ImGui::PopStyleVar();
    ImGui::EndGroup();
    return;
  }

  // If the selected channel or user is gone, go back to the server.
  int userChannel = 0;
  const proto::ChannelInfo* ch = sel_ == Sel::Channel ? findChannel(s, selId_) : nullptr;
  const proto::UserInfo* u = sel_ == Sel::User ? findUser(s, static_cast<uint16_t>(selId_), &userChannel) : nullptr;
  if ((sel_ == Sel::Channel && !ch) || (sel_ == Sel::User && !u)) sel_ = Sel::Server;

  if (sel_ == Sel::Server) {
    std::size_t online = s.lobby.size();
    for (const auto& c : s.channels) online += c.users.size();
    heading(ICON_SERVER, s.serverName, "server");
    infoRow("Address:", s.url.c_str());
    std::snprintf(buf, sizeof(buf), "%zu", online);
    infoRow("Users online:", buf);
    std::snprintf(buf, sizeof(buf), "%zu", s.channels.size());
    infoRow("Channels:", buf);
    std::snprintf(buf, sizeof(buf), "%d", proto::kVersion);
    infoRow("Protocol version:", buf);
    infoRow("Logged in as:", s.myName.c_str());
    if (s.pingMs >= 0) {
      std::snprintf(buf, sizeof(buf), "%d ms", s.pingMs);
    } else {
      std::snprintf(buf, sizeof(buf), "measuring...");
    }
    infoRow("Your ping:", buf, pingColor(s.pingMs));
    infoRow("Your channel:", s.channel ? channelName(s, s.channel).c_str() : "none", s.channel ? 0 : pal_.dim);
    infoRow("Same loudness:", settings_.leveling ? "on" : "off", settings_.leveling ? pal_.green : pal_.dim);
    ImGui::Dummy(ImVec2(0, px(6)));
    ImGui::PushFont(fonts_.small);
    ImGui::TextColored(f4(pal_.dim), "Double-click a channel in the tree to join it.");
    ImGui::PopFont();
  } else if (sel_ == Sel::Channel) {
    bool current = ch->id == s.channel;
    heading(ch->hasPassword ? ICON_LOCK : ICON_VOLUME, ch->name, "voice channel");
    std::snprintf(buf, sizeof(buf), "%zu of %u people%s", ch->users.size(), ch->maxUsers,
                  ch->hasPassword ? ", needs a password" : "");
    ImGui::PushFont(fonts_.small);
    ImGui::TextColored(f4(pal_.dim), "%s", buf);
    ImGui::PopFont();

    // The Join / Leave button is in the top right corner, next to the name.
    ImVec2 back = ImGui::GetCursorPos();
    float bw = px(140);
    ImGui::SetCursorPos(ImVec2(w - px(18) - bw, bh + px(16)));
    if (current) {
      if (ImGui::Button(ICON_PHONE_SLASH "  Leave", ImVec2(bw, 0))) core_.leave();
    } else {
      bool full = ch->users.size() >= ch->maxUsers;
      ImGui::BeginDisabled(full);
      if (accentButton(full ? "Channel is full" : ICON_VOLUME "  Join", ImVec2(bw, 0))) requestJoin(*ch);
      ImGui::EndDisabled();
    }
    ImGui::SetCursorPos(ImVec2(back.x, back.y + px(6)));
    if (ch->users.empty()) {
      ImGui::TextColored(f4(pal_.dim), "Nobody is here yet.");
    } else {
      // The list scrolls by itself, so a full channel does not push anything out.
      // It starts a little to the left, so the avatars line up with the title.
      ImGui::SetCursorPosX(px(10));
      ImGui::BeginChild("##people", ImVec2(w - px(20), ImGui::GetContentRegionAvail().y - px(8)));
      ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
      float rowW = ImGui::GetContentRegionAvail().x;
      for (const auto& cu : ch->users) drawPerson(s, cu, current, rowW);
      ImGui::PopStyleVar();
      ImGui::EndChild();
    }
  } else {
    bool me = u->id == s.myId;
    bool talk = isTalking(s, u->id);
    bool muted = (u->flags & proto::kFlagMicMuted) != 0;
    bool deaf = (u->flags & proto::kFlagDeafened) != 0;
    int ping = pingOf(s, u->id);
    heading(ICON_USER, u->name, me ? "you" : "user");
    std::snprintf(buf, sizeof(buf), "%u", u->id);
    infoRow("User ID:", buf);
    infoRow("Channel:", userChannel ? channelName(s, userChannel).c_str() : "not in a channel",
            userChannel ? 0 : pal_.dim);
    if (ping >= 0) {
      std::snprintf(buf, sizeof(buf), "%d ms", ping);
    } else {
      std::snprintf(buf, sizeof(buf), "not measured yet");
    }
    infoRow("Ping:", buf, pingColor(ping));
    infoRow("Microphone:", muted ? "muted" : "on", muted ? pal_.red : pal_.green);
    infoRow("Speakers:", deaf ? "deafened" : "on", deaf ? pal_.red : pal_.green);
    infoRow("Speaking:", talk ? "yes" : "no", talk ? pal_.green : pal_.dim);
    std::string gain = me ? "" : gainText(u->id);
    if (!gain.empty()) infoRow("Same loudness:", (gain + " (automatic)").c_str());
    if (me) {
      ImGui::Dummy(ImVec2(0, px(6)));
      if (ImGui::Button(audio_.micMuted ? ICON_MIC "  Unmute" : ICON_MIC_SLASH "  Mute")) toggleMute();
      ImGui::SameLine();
      if (ImGui::Button(audio_.deafened ? ICON_HEADPHONES "  Undeafen" : ICON_HEADPHONES "  Deafen")) toggleDeafen();
    }
  }
  ImGui::PopStyleVar();
  ImGui::EndGroup();
}

// ---------------------------------------------------------- log and chat --

void App::drawLog(const Snapshot& s) {
  uint64_t v = core_.chatVersion();
  if (v != chatVersion_) {
    chatCache_ = core_.chatLines();
    chatVersion_ = v;
    scrollChat_ = true;
  }

  float inputH = ImGui::GetFrameHeight() + px(8);  // the message field and the gap above it
  ImGui::BeginChild("##lines", ImVec2(0, ImGui::GetContentRegionAvail().y - inputH));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(7), px(3)));
  for (const ChatLine& l : chatCache_) {
    bool user = l.kind == ChatLine::Kind::User;
    // System messages are smaller and gray, so the chat between them stands out.
    ImGui::PushFont(fonts_.small);
    if (user) ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(1.5f));
    ImGui::TextColored(f4(pal_.dim), "%s", l.time.c_str());
    ImGui::SameLine(px(44));
    if (!user) {
      ImGui::PushStyleColor(ImGuiCol_Text, l.kind == ChatLine::Kind::Error ? pal_.red : pal_.dim);
      ImGui::TextWrapped("%s", l.text.c_str());
      ImGui::PopStyleColor();
      ImGui::PopFont();
      continue;
    }
    ImGui::PopFont();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(1.5f));
    ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(f4(l.who == s.myName ? pal_.accent : nameColor(l.who, settings_.theme == 1)), "%s",
                       l.who.c_str());
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(1.5f));
    ImGui::TextWrapped("%s", l.text.c_str());
  }
  if (scrollChat_) {
    ImGui::SetScrollHereY(1.0f);
    scrollChat_ = false;
  }
  ImGui::PopStyleVar();
  ImGui::EndChild();

  // Message field and the "Send" button.
  ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ImGui::GetFrameHeight() - px(10));
  bool canChat = s.state == ConnState::Connected && s.channel != 0;
  ImGui::BeginDisabled(!canChat);
  float sendW = px(96);
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - sendW - px(8));
  if (focusChat_ && canChat) {
    ImGui::SetKeyboardFocusHere();
    focusChat_ = false;
  }
  std::string hint = canChat ? "Message to " + channelName(s, s.channel) + " (Enter to send)"
                             : (s.state == ConnState::Connected ? "Join a channel to chat" : "Not connected");
  bool send = ImGui::InputTextWithHint("##message", hint.c_str(), chatBuf_, sizeof(chatBuf_),
                                       ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::SameLine(0, px(8));
  send |= accentButton(ICON_SEND "  Send", ImVec2(sendW, 0));
  ImGui::EndDisabled();
  if (send && canChat && chatBuf_[0]) {
    core_.sendChat(chatBuf_);
    chatBuf_[0] = 0;
    focusChat_ = true;
  }
}

// ----------------------------------------------------------- status bar --

void App::drawStatusBar(const Snapshot& s) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p = ImGui::GetCursorScreenPos();
  float w = ImGui::GetContentRegionAvail().x;
  float h = px(20);
  ImFont* f = fonts_.small;
  float y = p.y + (h - f->FontSize) * 0.5f;
  bool connected = s.state == ConnState::Connected;

  // Left: a light, and who you are connected as.
  std::string state = connected                              ? "Connected to " + s.serverName + " as " + s.myName
                      : s.state == ConnState::Disconnected ? "Not connected"
                                                           : std::string(connStateText(s.state)) + " " + s.url;
  dl->AddCircleFilled(ImVec2(p.x + px(8), p.y + h * 0.5f), px(4), connected ? pal_.green : pal_.faint);

  // Right, from the end: microphone, ping, channel.
  float x = p.x + w - px(4);
  auto add = [&](const std::string& text, ImU32 color) {
    x -= textSize(f, text.c_str()).x;
    dl->AddText(f, f->FontSize, ImVec2(x, y), color, text.c_str());
    x -= px(22);
  };
  bool problem = !audioStatus_.empty();
  const char* voice = problem            ? "Audio problem"
                      : audio_.deafened ? "Deafened"
                      : audio_.micMuted ? "Mic muted"
                                        : "Mic on";
  float voiceLeft = x - textSize(f, voice).x;
  add(voice, problem || audio_.micMuted || audio_.deafened ? pal_.red : pal_.dim);
  if (connected) {
    add(s.pingMs >= 0 ? std::to_string(s.pingMs) + " ms" : "- ms", pingColor(s.pingMs));
    add(s.channel ? channelName(s, s.channel) : "No channel", pal_.dim);
  }
  dl->PushClipRect(p, ImVec2(x, p.y + h), true);
  dl->AddText(f, f->FontSize, ImVec2(p.x + px(20), y), pal_.dim, state.c_str());
  dl->PopClipRect();
  ImGui::Dummy(ImVec2(w, h));
  if (problem && ImGui::IsMouseHoveringRect(ImVec2(voiceLeft, p.y), ImVec2(p.x + w, p.y + h))) {
    ImGui::SetTooltip("%s", audioStatus_.c_str());
  }
}

// -------------------------------------------------------------- windows --

void App::drawConnectWindow(const Snapshot& s) {
  ImGui::SetNextWindowSize(ImVec2(px(430), 0), ImGuiCond_Always);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  if (!ImGui::Begin(ICON_PLUG "  Connect to server###connect", &showConnect_,
                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
    ImGui::End();
    return;
  }
  bool busy = s.state == ConnState::Connecting || s.state == ConnState::LoggingIn;
  {
    // Banner with the logo, the same as in the info panel.
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 b(p.x + ImGui::GetContentRegionAvail().x, p.y + px(62));
    drawBanner(dl, p, b, px(10), true);
    dl->AddText(fonts_.title, fonts_.title->FontSize, ImVec2(p.x + px(16), p.y + px(8)), IM_COL32_WHITE, "dormick");
    dl->AddText(fonts_.small, fonts_.small->FontSize, ImVec2(p.x + px(17), p.y + px(36)), IM_COL32(255, 255, 255, 230),
                "Talk with your friends.");
    ImGui::Dummy(ImVec2(0, px(64)));
  }
  label(pal_.text, "Server address:");
  ImGui::SetNextItemWidth(-1);
  if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
  bool enter = ImGui::InputTextWithHint("##server", "dormick.hodzicmirza.com", serverBuf_, sizeof(serverBuf_),
                                        ImGuiInputTextFlags_EnterReturnsTrue);
  label(pal_.text, "Nickname:");
  ImGui::SetNextItemWidth(-1);
  enter |= ImGui::InputTextWithHint("##name", "Your name", nameBuf_, sizeof(nameBuf_),
                                    ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::PushFont(fonts_.small);
  if (busy) {
    ImGui::TextColored(f4(pal_.dim), "%s %s", connStateText(s.state), s.url.c_str());
  } else if (!s.lastError.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, pal_.red);
    ImGui::TextWrapped("%s", s.lastError.c_str());
    ImGui::PopStyleColor();
  } else {
    ImGui::TextColored(f4(pal_.dim), "Official server: dormick.hodzicmirza.com");
  }
  if (!audioStatus_.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, pal_.yellow);
    ImGui::TextWrapped("Audio: %s", audioStatus_.c_str());
    ImGui::PopStyleColor();
  }
  ImGui::PopFont();
  ImGui::Separator();

  float bw = px(100);
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - bw * 2 - ImGui::GetStyle().ItemSpacing.x);
  ImGui::BeginDisabled(busy);
  if (accentButton(busy ? "Connecting..." : "Connect", ImVec2(bw, 0)) || (enter && !busy)) doConnect();
  ImGui::EndDisabled();
  ImGui::SameLine();
  if (ImGui::Button(busy ? "Cancel" : "Close", ImVec2(bw, 0))) {
    if (busy) {
      core_.disconnect();
    } else {
      showConnect_ = false;
    }
  }
  ImGui::End();
}

void App::drawPasswordPopup() {
  if (openPasswordPopup_) {
    ImGui::OpenPopup(ICON_LOCK "  Channel password###password");
    openPasswordPopup_ = false;
  }
  ImGui::SetNextWindowSize(ImVec2(px(360), 0));
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  if (ImGui::BeginPopupModal(ICON_LOCK "  Channel password###password", nullptr, ImGuiWindowFlags_NoResize)) {
    label(pal_.text, "This channel needs a password:");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    bool enter = ImGui::InputTextWithHint("##password", "Password", passwordBuf_, sizeof(passwordBuf_),
                                          ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::Separator();
    float bw = px(100);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - bw * 2 - ImGui::GetStyle().ItemSpacing.x);
    bool ok = accentButton("Join", ImVec2(bw, 0));
    if (ok || enter) {
      if (pendingJoin_ > 0) core_.join(static_cast<uint8_t>(pendingJoin_), passwordBuf_);
      pendingJoin_ = -1;
      std::memset(passwordBuf_, 0, sizeof(passwordBuf_));
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
      pendingJoin_ = -1;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
}

void App::drawSettingsWindow() {
  ImGui::SetNextWindowSize(ImVec2(px(520), px(650)), ImGuiCond_Appearing);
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

  // Name of a slider on the left, its value on the right.
  auto valueLabel = [&](const char* name, const char* format, float value) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), format, value);
    label(pal_.text, name);
    ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(buf).x);
    label(pal_.dim, buf);
  };

  if (ImGui::BeginTabBar("##tabs")) {
    if (ImGui::BeginTabItem(ICON_MIC "  Voice & Audio")) {
      ImGui::Dummy(ImVec2(0, px(4)));
      bool restart = false;
      label(pal_.text, "Input device (microphone):");
      restart |= deviceCombo("##input", audio_.inputDevices(), settings_.inputDevice);
      label(pal_.text, "Output device (speakers):");
      restart |= deviceCombo("##output", audio_.outputDevices(), settings_.outputDevice);
      if (restart) {
        restartAudio();
        settings_.save();
      }

      ImGui::Dummy(ImVec2(0, px(6)));
      float vad = audio_.vadThresholdDb.load();
      valueLabel("Voice activation level:", "%.0f dB", vad);
      // Meter: yellow below the threshold (not sent), green above (sent).
      {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x, h = px(8), r = h * 0.5f;
        auto toX = [&](float db) { return (std::max(-70.0f, std::min(0.0f, db)) + 70.0f) / 70.0f * w; };
        float level = audio_.micMuted ? -90.0f : audio_.inputLevelDb.load();
        float thr = audio_.vadThresholdDb.load();
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), pal_.faint, r);
        float lx = toX(level);
        if (lx > h) dl->AddRectFilled(p, ImVec2(p.x + lx, p.y + h), level >= thr ? pal_.green : pal_.yellow, r);
        float tx = p.x + toX(thr);
        dl->AddRectFilled(ImVec2(tx - px(1.5f), p.y - px(3)), ImVec2(tx + px(1.5f), p.y + h + px(3)), pal_.text, px(1));
        ImGui::Dummy(ImVec2(w, h + px(2)));
      }
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SliderFloat("##vad", &vad, -70.0f, -10.0f, "")) {
        audio_.vadThresholdDb = vad;
        settings_.vadThresholdDb = vad;
      }
      ImGui::PushFont(fonts_.small);
      ImGui::PushStyleColor(ImGuiCol_Text, pal_.dim);
      ImGui::TextWrapped("Sound quieter than the threshold is not sent. Move it left if people cannot hear "
                         "you, right if they hear your keyboard or fan.");
      ImGui::PopStyleColor();
      ImGui::PopFont();

      ImGui::Dummy(ImVec2(0, px(4)));
      float gain = audio_.inputGain.load();
      valueLabel("Microphone gain:", "%.1fx", gain);
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SliderFloat("##gain", &gain, 0.0f, 4.0f, "")) {
        audio_.inputGain = gain;
        settings_.inputGain = gain;
      }
      float vol = mixer_.volume();
      valueLabel("Output volume:", "%.0f%%", vol * 100.0f);
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SliderFloat("##vol", &vol, 0.0f, 2.0f, "")) {
        mixer_.setVolume(vol);
        settings_.outputVolume = vol;
      }

      ImGui::Dummy(ImVec2(0, px(4)));
      bool leveling = settings_.leveling;
      if (ImGui::Checkbox("Same loudness for everyone in the channel", &leveling)) setLeveling(leveling);
      ImGui::PushFont(fonts_.small);
      ImGui::PushStyleColor(ImGuiCol_Text, pal_.dim);
      ImGui::TextWrapped("Turns quiet people up and loud people down, so nobody stands out. It changes only "
                         "what you hear.");
      ImGui::PopStyleColor();
      ImGui::PopFont();

      ImGui::Dummy(ImVec2(0, px(6)));
      if (!audioStatus_.empty()) ImGui::TextColored(f4(pal_.red), ICON_INFO "  %s", audioStatus_.c_str());
      if (ImGui::Button("Restart audio")) restartAudio();
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(ICON_SUN "  Appearance")) {
      ImGui::Dummy(ImVec2(0, px(4)));
      label(pal_.text, "Theme:");
      int theme = settings_.theme == 1 ? 1 : 0;
      ImGui::RadioButton("Light red", &theme, 0);
      ImGui::RadioButton("Dark", &theme, 1);
      setTheme(theme);
      ImGui::Dummy(ImVec2(0, px(8)));
      label(pal_.text, "Keyboard shortcuts:");
      ImGui::TextColored(f4(pal_.dim), "F9      Mute / unmute microphone");
      ImGui::TextColored(f4(pal_.dim), "F10     Deafen / undeafen");
      ImGui::TextColored(f4(pal_.dim), "Enter   Send message");
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
  ImGui::End();
  if (!showSettings_) settings_.save();
}

void App::drawStatsWindow(const Snapshot& s) {
  ImGui::SetNextWindowSize(ImVec2(px(740), px(300)), ImGuiCond_Appearing);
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
  const auto& stats = voices_;
  if (stats.empty()) {
    ImGui::TextColored(f4(pal_.dim), "Nobody has spoken in this channel yet.");
  } else if (ImGui::BeginTable("##stats", 9, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
    ImGui::TableSetupColumn("User");
    ImGui::TableSetupColumn("Ping");
    ImGui::TableSetupColumn("Loudness");
    ImGui::TableSetupColumn("Received");
    ImGui::TableSetupColumn("Played");
    ImGui::TableSetupColumn("Lost");
    ImGui::TableSetupColumn("Late");
    ImGui::TableSetupColumn("Underruns");
    ImGui::TableSetupColumn("Buffered");
    ImGui::TableHeadersRow();
    for (const auto& st : stats) {
      const proto::UserInfo* u = findUser(s, st.id);
      std::string name = u ? u->name : "#" + std::to_string(st.id);
      int ping = pingOf(s, st.id);
      ImGui::TableNextRow();
      ImGui::TableNextColumn(); ImGui::TextUnformatted(name.c_str());
      ImGui::TableNextColumn();
      if (ping >= 0) ImGui::TextColored(f4(pingColor(ping)), "%d ms", ping); else ImGui::TextUnformatted("-");
      ImGui::TableNextColumn(); ImGui::Text("%+.1f dB", st.gainDb);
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
  if (!ImGui::Begin(ICON_INFO "  About Dormick###about", &showAbout_,
                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize)) {
    ImGui::End();
    return;
  }
  ImGui::PushFont(fonts_.title);
  ImGui::TextColored(f4(pal_.accent), "dormick");
  ImGui::PopFont();
  ImGui::TextColored(f4(pal_.dim), "Version " DORMICK_VERSION ", protocol %d", proto::kVersion);
  ImGui::Dummy(ImVec2(0, px(4)));
  ImGui::TextWrapped("A small voice chat with channels. Audio is sent as Opus (48 kHz, 20 ms frames) "
                     "over a WebSocket, so it works through a Cloudflare Tunnel.");
  ImGui::Dummy(ImVec2(0, px(4)));
  ImGui::PushFont(fonts_.small);
  ImGui::TextColored(f4(pal_.dim), "Libraries: Dear ImGui, GLFW, PortAudio, Opus, IXWebSocket.");
  ImGui::TextColored(f4(pal_.dim), "Fonts: Noto Sans, Font Awesome Free (SIL OFL 1.1).");
  ImGui::TextColored(f4(pal_.dim), "github.com/hodzicmirza/dormick");
  ImGui::PopFont();
  ImGui::Separator();
  if (ImGui::Button("Close", ImVec2(px(90), 0))) showAbout_ = false;
  ImGui::End();
}

}  // namespace dormick
