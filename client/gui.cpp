#include "gui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "icons.h"

namespace dormick {

namespace {

constexpr ImU32 rgb(uint32_t hex) {
  return IM_COL32((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF, 0xFF);
}

// Light red theme: the classic look of desktop programs from the 2000s
// (raised buttons, sunken white panels), but in pink-red tones.
Palette lightPalette() {
  Palette p;
  p.face = rgb(0xf4e1e1);
  p.faceDark = rgb(0xe8c8c9);
  p.faceTop = rgb(0xfdf3f3);
  p.mine = rgb(0xfdeaea);
  p.well = rgb(0xffffff);
  p.wellAlt = rgb(0xfff8f8);
  p.hi = rgb(0xffffff);
  p.shadow = rgb(0xb98b8e);
  p.border = rgb(0x8f5f62);
  p.text = rgb(0x2a1617);
  p.dim = rgb(0x8c6b6d);
  p.treeLine = rgb(0xd5b3b5);
  p.accent = rgb(0xc9424b);
  p.accentHover = rgb(0xd95a62);
  p.accentText = rgb(0xffffff);
  p.hover = rgb(0xf8dfe0);
  p.banner1 = rgb(0xc9424b);
  p.banner2 = rgb(0xf3aaae);
  p.green = rgb(0x23933f);
  p.red = rgb(0xc62828);
  p.yellow = rgb(0xb7790b);
  p.info = rgb(0x2f7d4a);
  return p;
}

// Dark variant of the same layout, with the same red accent.
Palette darkPalette() {
  Palette p;
  p.face = rgb(0x2c2425);
  p.faceDark = rgb(0x241d1e);
  p.faceTop = rgb(0x3a3031);
  p.mine = rgb(0x2b1f20);
  p.well = rgb(0x1b1516);
  p.wellAlt = rgb(0x211a1b);
  p.hi = rgb(0x4a3c3d);
  p.shadow = rgb(0x140e0f);
  p.border = rgb(0x0c0909);
  p.text = rgb(0xeedcdc);
  p.dim = rgb(0xa08b8c);
  p.treeLine = rgb(0x4d3c3d);
  p.accent = rgb(0xc9424b);
  p.accentHover = rgb(0xd95a62);
  p.accentText = rgb(0xffffff);
  p.hover = rgb(0x3a2c2d);
  p.banner1 = rgb(0x8f2b32);
  p.banner2 = rgb(0xc9424b);
  p.green = rgb(0x3ec46b);
  p.red = rgb(0xff5d5d);
  p.yellow = rgb(0xe8b13a);
  p.info = rgb(0x72cf91);
  return p;
}

ImVec4 f4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

void copyTo(char* buf, std::size_t size, const std::string& s) { std::snprintf(buf, size, "%s", s.c_str()); }

bool contains(const std::vector<uint16_t>& v, uint16_t x) { return std::find(v.begin(), v.end(), x) != v.end(); }

ImVec2 textSize(ImFont* f, const char* t) { return f->CalcTextSizeA(f->FontSize, FLT_MAX, 0.0f, t); }

// A steady color for each name in the chat, so it is easy to see who wrote what.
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
  // Classic look: no rounded corners, thin borders everywhere.
  st.WindowRounding = 0;
  st.ChildRounding = 0;
  st.FrameRounding = 0;
  st.PopupRounding = 0;
  st.ScrollbarRounding = 0;
  st.GrabRounding = 0;
  st.TabRounding = 0;
  st.WindowBorderSize = 1;
  st.ChildBorderSize = 1;
  st.FrameBorderSize = 1;
  st.PopupBorderSize = 1;
  st.WindowPadding = ImVec2(12, 10);
  st.FramePadding = ImVec2(7, 4);
  st.ItemSpacing = ImVec2(8, 5);
  st.ItemInnerSpacing = ImVec2(6, 4);
  st.ScrollbarSize = 14;
  st.GrabMinSize = 12;
  st.WindowTitleAlign = ImVec2(0.0f, 0.5f);

  bool light = settings_.theme != 1;
  ImVec4* c = st.Colors;
  c[ImGuiCol_Text] = f4(pal_.text);
  c[ImGuiCol_TextDisabled] = f4(pal_.dim);
  c[ImGuiCol_WindowBg] = f4(pal_.face);
  c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_PopupBg] = f4(pal_.wellAlt);
  c[ImGuiCol_Border] = f4(pal_.shadow);
  c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_FrameBg] = f4(pal_.well);
  c[ImGuiCol_FrameBgHovered] = f4(pal_.well);
  c[ImGuiCol_FrameBgActive] = f4(pal_.well);
  c[ImGuiCol_TitleBg] = f4(pal_.faceDark);
  c[ImGuiCol_TitleBgActive] = f4(light ? rgb(0xeab4b7) : rgb(0x5a2a2e));
  c[ImGuiCol_TitleBgCollapsed] = f4(pal_.faceDark);
  c[ImGuiCol_MenuBarBg] = f4(pal_.face);
  c[ImGuiCol_ScrollbarBg] = f4(pal_.faceDark);
  c[ImGuiCol_ScrollbarGrab] = f4(light ? rgb(0xd3a9ab) : rgb(0x4a3a3b));
  c[ImGuiCol_ScrollbarGrabHovered] = f4(light ? rgb(0xc4959a) : rgb(0x5a4748));
  c[ImGuiCol_ScrollbarGrabActive] = f4(pal_.accent);
  c[ImGuiCol_CheckMark] = f4(pal_.accent);
  c[ImGuiCol_SliderGrab] = f4(pal_.accent);
  c[ImGuiCol_SliderGrabActive] = f4(pal_.accentHover);
  c[ImGuiCol_Button] = f4(pal_.faceDark);
  c[ImGuiCol_ButtonHovered] = f4(light ? rgb(0xf0cfd0) : rgb(0x3d2f30));
  c[ImGuiCol_ButtonActive] = f4(light ? rgb(0xdcb3b5) : rgb(0x1f1819));
  c[ImGuiCol_Header] = f4(pal_.accent);
  c[ImGuiCol_HeaderHovered] = f4(pal_.hover);
  c[ImGuiCol_HeaderActive] = f4(pal_.accent);
  c[ImGuiCol_Separator] = f4(pal_.shadow);
  c[ImGuiCol_ResizeGrip] = f4(pal_.treeLine);
  c[ImGuiCol_ResizeGripHovered] = f4(pal_.accentHover);
  c[ImGuiCol_ResizeGripActive] = f4(pal_.accent);
  c[ImGuiCol_Tab] = f4(pal_.faceDark);
  c[ImGuiCol_TabHovered] = f4(pal_.hover);
  c[ImGuiCol_TabSelected] = f4(pal_.wellAlt);
  c[ImGuiCol_TabSelectedOverline] = f4(pal_.accent);
  c[ImGuiCol_TableHeaderBg] = f4(pal_.faceDark);
  c[ImGuiCol_TableBorderStrong] = f4(pal_.shadow);
  c[ImGuiCol_TableBorderLight] = f4(pal_.treeLine);
  c[ImGuiCol_TableRowBgAlt] = f4(light ? IM_COL32(201, 66, 75, 12) : IM_COL32(255, 255, 255, 8));
  c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.35f);
  c[ImGuiCol_NavCursor] = f4(pal_.accent);
  c[ImGuiCol_TextSelectedBg] = f4(light ? rgb(0xf3b9bc) : rgb(0x7a3036));

  st.ScaleAllSizes(fonts_.scale);
}

// ------------------------------------------------------ drawing helpers --

// 3D border: raised (light top-left, dark bottom-right) or sunken.
void App::bevel(ImDrawList* dl, ImVec2 a, ImVec2 b, bool raised) const {
  ImU32 tl = raised ? pal_.hi : pal_.shadow;
  ImU32 br = raised ? pal_.shadow : pal_.hi;
  float x0 = a.x + 0.5f, y0 = a.y + 0.5f, x1 = b.x - 0.5f, y1 = b.y - 0.5f;
  dl->AddLine(ImVec2(x0, y1), ImVec2(x0, y0), tl);
  dl->AddLine(ImVec2(x0, y0), ImVec2(x1, y0), tl);
  dl->AddLine(ImVec2(x1, y0), ImVec2(x1, y1 + 1), br);
  dl->AddLine(ImVec2(x1, y1), ImVec2(x0, y1), br);
}

// Toolbar button: icon only. It is raised when the mouse is over it, and
// looks pressed in while it is on (e.g. muted microphone).
bool App::toolButton(const char* id, const char* icon, const char* tooltip, ImU32 color, bool pressed, bool slashed,
                     bool enabled) {
  float sz = px(30);
  ImVec2 p = ImGui::GetCursorScreenPos();
  bool clicked = ImGui::InvisibleButton(id, ImVec2(sz, sz)) && enabled;
  bool hovered = ImGui::IsItemHovered() && enabled;
  bool held = ImGui::IsItemActive() && enabled;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 q(p.x + sz, p.y + sz);
  ImU32 under = pal_.face;
  if (pressed || held) {
    under = pal_.faceDark;
    dl->AddRectFilled(p, q, under);
    bevel(dl, p, q, false);
  } else if (hovered) {
    bevel(dl, p, q, true);
  }
  ImFont* f = fonts_.icons;
  ImVec2 ts = textSize(f, icon);
  float off = (pressed || held) ? px(1) : 0.0f;
  ImVec2 tp(p.x + (sz - ts.x) * 0.5f + off, p.y + (sz - ts.y) * 0.5f + off);
  dl->AddText(f, f->FontSize, tp, enabled ? color : pal_.treeLine, icon);
  if (slashed) {
    ImVec2 a(tp.x, tp.y + px(1)), b(tp.x + ts.x, tp.y + ts.y - px(1));
    dl->AddLine(a, b, under, px(5));
    dl->AddLine(a, b, pal_.red, px(2));
  }
  if (ImGui::IsItemHovered() && tooltip) ImGui::SetTooltip("%s", tooltip);
  return clicked;
}

void App::toolSeparator() {
  ImGui::SameLine(0, px(6));
  ImVec2 p = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  float x = p.x + 0.5f;
  dl->AddLine(ImVec2(x, p.y + px(4)), ImVec2(x, p.y + px(26)), pal_.shadow);
  dl->AddLine(ImVec2(x + 1, p.y + px(4)), ImVec2(x + 1, p.y + px(26)), pal_.hi);
  ImGui::Dummy(ImVec2(px(2), px(30)));
  ImGui::SameLine(0, px(6));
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
    dl->AddRectFilled(ImVec2(x, bottom - h), ImVec2(x + px(3), bottom), i < bars ? color : pal_.treeLine);
    x += px(5);
  }
}

// Level meter made of small blocks, like on an old cassette player.
void App::drawMeter(ImDrawList* dl, ImVec2 a, ImVec2 b, float db) const {
  dl->AddRectFilled(a, b, pal_.well);
  dl->AddRect(a, b, pal_.shadow);
  const int blocks = 16;
  float part = (std::max(-50.0f, std::min(0.0f, db)) + 50.0f) / 50.0f;  // -50 dB .. 0 dB
  float w = (b.x - a.x - px(4)) / blocks;
  for (int i = 0; i < blocks; i++) {
    if (part * blocks <= i) break;
    ImU32 c = i < 11 ? pal_.green : i < 14 ? pal_.yellow : pal_.red;
    float x = a.x + px(2) + w * i;
    dl->AddRectFilled(ImVec2(x, a.y + px(2)), ImVec2(x + w - px(1), b.y - px(2)), c);
  }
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
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(2));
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
  bool clicked = ImGui::Button(text, size);
  ImGui::PopStyleColor(4);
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
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(5), px(4)));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::Begin("##root", nullptr, flags);
  ImGui::PopStyleVar(2);

  drawMenuBar(s);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(5), px(5)));
  drawToolbar(s);

  // Layout: tree and info panel at the top, the log with chat below, the status bar at the very bottom.
  ImVec2 avail = ImGui::GetContentRegionAvail();
  float gap = px(5);
  float statusH = px(22);
  float mainH = avail.y - statusH - gap;
  float logH = std::max(px(150), mainH * 0.36f);
  float topH = mainH - logH - gap;
  float treeW = std::clamp(avail.x * 0.42f, px(270), px(460));

  ImDrawList* rootDl = ImGui::GetWindowDrawList();
  auto sunken = [&]() {
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    bevel(rootDl, ImVec2(a.x - 2, a.y - 2), ImVec2(b.x + 2, b.y + 2), false);
    rootDl->AddRect(ImVec2(a.x - 1, a.y - 1), ImVec2(b.x + 1, b.y + 1), pal_.border);
  };

  ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + 2, ImGui::GetCursorPosY() + 2));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, f4(pal_.well));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(4), px(4)));
  ImGui::BeginChild("##tree", ImVec2(treeW - 4, topH - 4), ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::PopStyleVar();
  drawTree(s);
  ImGui::EndChild();
  ImGui::PopStyleColor();
  sunken();

  ImGui::SameLine(0, gap + 4);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, f4(pal_.wellAlt));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::BeginChild("##info", ImVec2(avail.x - treeW - gap - 4, topH - 4), ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoScrollbar);
  ImGui::PopStyleVar();
  drawInfo(s);
  ImGui::EndChild();
  ImGui::PopStyleColor();
  sunken();

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 2);
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 4);
  ImGui::BeginChild("##logpane", ImVec2(avail.x - 4, logH - 4), ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  drawLog(s);
  ImGui::EndChild();

  ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2);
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
  // The toolbar gets lighter toward the top, and there is a sunken line under the menu.
  dl->AddRectFilledMultiColor(ImVec2(p.x - px(5), p.y - px(2)), ImVec2(p.x + w + px(5), p.y + px(33)), pal_.faceTop,
                              pal_.faceTop, pal_.face, pal_.face);
  bevel(dl, ImVec2(p.x - px(5), p.y - px(3)), ImVec2(p.x + w + px(5), p.y - px(1)), false);

  bool connected = s.state == ConnState::Connected;
  bool mic = audio_.micMuted, deaf = audio_.deafened;
  ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + px(1)));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(2), 0));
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

  // Right: a small light that is on while your voice is going to the server, and its level.
  bool speaking = connected && s.channel != 0 && audio_.transmitting.load();
  ImFont* f = speaking ? fonts_.smallBold : fonts_.small;
  const char* txt = !connected       ? "Offline"
                    : s.channel == 0 ? "Not in a channel"
                    : speaking       ? "Transmitting"
                    : deaf           ? "Deafened"
                    : mic            ? "Microphone muted"
                                     : "Voice ready";
  ImVec2 ts = textSize(f, txt);
  float cy = p.y + px(16);
  float x = p.x + w - px(8);
  if (connected && s.channel != 0) {
    drawMeter(dl, ImVec2(x - px(90), cy - px(6)), ImVec2(x, cy + px(6)), speaking ? audio_.inputLevelDb.load() : -90.0f);
    x -= px(100);
  }
  x -= ts.x;
  dl->AddText(f, f->FontSize, ImVec2(x, cy - ts.y * 0.5f), speaking ? pal_.green : pal_.dim, txt);
  ImU32 lamp = speaking ? pal_.green : (connected && (mic || deaf)) ? pal_.red : pal_.treeLine;
  if (speaking) dl->AddCircleFilled(ImVec2(x - px(10), cy), px(7), (pal_.green & 0x00FFFFFF) | 0x40000000);
  dl->AddCircleFilled(ImVec2(x - px(10), cy), px(4.5f), lamp);
  dl->AddCircle(ImVec2(x - px(10), cy), px(4.5f), pal_.shadow);

  ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + px(34)));
}

// ----------------------------------------------------------------- tree --

void App::drawTreeRow(int level, bool last, const char* icon, ImU32 iconCol, const std::string& text,
                      const char* extra, bool bold, bool selected, int pingMs, uint8_t flags, bool talking,
                      bool* clicked, bool* doubleClicked) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p = ImGui::GetCursorScreenPos();
  float w = ImGui::GetContentRegionAvail().x;
  float h = px(23), step = px(20);
  ImGui::InvisibleButton("##row", ImVec2(w, h));
  bool hovered = ImGui::IsItemHovered();
  *clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left) || ImGui::IsItemClicked(ImGuiMouseButton_Right);
  *doubleClicked = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);

  // Background from the icon to the right edge: selected, under the mouse, or my channel.
  float x0 = p.x + px(9);
  float ix = x0 + level * step;
  ImVec2 r0(ix - px(11), p.y + px(1)), r1(p.x + w, p.y + h - px(1));
  if (selected) {
    dl->AddRectFilledMultiColor(r0, r1, pal_.accentHover, pal_.accentHover, pal_.accent, pal_.accent);
  } else if (hovered) {
    dl->AddRectFilled(r0, r1, pal_.hover);
  } else if (bold && level > 0) {
    dl->AddRectFilled(r0, r1, pal_.mine);
  }
  ImU32 textCol = selected ? pal_.accentText : pal_.text;
  ImU32 dimCol = selected ? pal_.accentText : pal_.dim;
  ImU32 redCol = selected ? pal_.accentText : pal_.red;

  // Tree lines: down from the parent, then across to the icon.
  float midY = std::floor(p.y + h * 0.5f) + 0.5f;
  if (level >= 1) {
    float lx = std::floor(x0 + (level - 1) * step) + 0.5f;
    dl->AddLine(ImVec2(lx, p.y), ImVec2(lx, last ? midY : p.y + h), pal_.treeLine);
    dl->AddLine(ImVec2(lx, midY), ImVec2(lx + step - px(11), midY), pal_.treeLine);
  }
  if (level >= 2 && treeMore_) {
    float lx = std::floor(x0) + 0.5f;
    dl->AddLine(ImVec2(lx, p.y), ImVec2(lx, p.y + h), pal_.treeLine);
  }

  ImFont* rf = fonts_.regular;
  ImVec2 is = textSize(rf, icon);
  // A soft ring around the light of whoever is speaking.
  if (talking) dl->AddCircleFilled(ImVec2(ix, midY), px(10), (pal_.green & 0x00FFFFFF) | 0x50000000);
  dl->AddText(rf, rf->FontSize, ImVec2(ix - is.x * 0.5f, p.y + (h - is.y) * 0.5f),
              selected && pingMs == -2 ? pal_.accentText : iconCol, icon);

  ImFont* f = bold || talking ? fonts_.bold : rf;
  float tx = ix + px(14);
  ImVec2 ts = textSize(f, text.c_str());
  // A long name must not run into the ping on the right.
  float right = p.x + w - (pingMs != -2 ? px(72) : px(4));
  dl->PushClipRect(ImVec2(p.x, p.y), ImVec2(right, p.y + h), true);
  dl->AddText(f, f->FontSize, ImVec2(tx, p.y + (h - ts.y) * 0.5f), talking && !selected ? pal_.green : textCol,
              text.c_str());
  float fx = tx + ts.x + px(8);

  if (extra) {
    ImFont* sf = fonts_.small;
    ImVec2 es = textSize(sf, extra);
    dl->AddText(sf, sf->FontSize, ImVec2(fx, p.y + (h - es.y) * 0.5f), dimCol, extra);
    fx += es.x + px(8);
  }
  // Icons right after the name: muted microphone, deafened.
  if (flags & proto::kFlagMicMuted) {
    ImVec2 s2 = textSize(rf, ICON_MIC_SLASH);
    dl->AddText(rf, rf->FontSize, ImVec2(fx, p.y + (h - s2.y) * 0.5f), redCol, ICON_MIC_SLASH);
    fx += s2.x + px(6);
  }
  if (flags & proto::kFlagDeafened) {
    ImVec2 s2 = textSize(rf, ICON_HEADPHONES);
    ImVec2 ip(fx, p.y + (h - s2.y) * 0.5f);
    dl->AddText(rf, rf->FontSize, ip, redCol, ICON_HEADPHONES);
    dl->AddLine(ImVec2(ip.x, ip.y + px(1)), ImVec2(ip.x + s2.x, ip.y + s2.y - px(1)), redCol, px(1.6f));
  }
  dl->PopClipRect();

  // Ping on the far right (only for users; -2 means "do not show").
  if (pingMs != -2) drawPing(dl, p.x + w - px(6), midY, pingMs, selected ? pal_.accentText : 0);
}

void App::drawTree(const Snapshot& s) {
  if (s.state != ConnState::Connected) {
    ImGui::Dummy(ImVec2(0, px(4)));
    ImGui::PushStyleColor(ImGuiCol_Text, pal_.dim);
    ImGui::TextUnformatted(s.state == ConnState::Disconnected ? "Not connected." : connStateText(s.state));
    ImGui::PushFont(fonts_.small);
    ImGui::TextWrapped("Use Connection > Connect, or the plug button on the toolbar.");
    ImGui::PopFont();
    ImGui::PopStyleColor();
    return;
  }

  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
  bool clicked = false, dbl = false;
  treeMore_ = false;

  // Root of the tree: the server.
  std::size_t online = s.lobby.size();
  for (const auto& ch : s.channels) online += ch.users.size();
  char extra[48];
  std::snprintf(extra, sizeof(extra), "(%zu online)", online);
  ImGui::PushID("server");
  drawTreeRow(0, true, ICON_SERVER, pal_.accent, s.serverName, extra, true, sel_ == Sel::Server, -2, 0, false, &clicked,
              &dbl);
  if (clicked) sel_ = Sel::Server;
  ImGui::PopID();

  auto userRows = [&](const std::vector<proto::UserInfo>& users) {
    for (std::size_t i = 0; i < users.size(); i++) {
      const auto& u = users[i];
      bool me = u.id == s.myId;
      bool talk = isTalking(s, u.id);
      ImU32 ball = talk ? pal_.green : (u.flags & proto::kFlagMicMuted ? pal_.red : pal_.treeLine);
      if (!talk && !(u.flags & proto::kFlagMicMuted)) ball = settings_.theme == 1 ? rgb(0x7a6667) : rgb(0xbfa3a5);
      ImGui::PushID(u.id);
      bool sel = sel_ == Sel::User && selId_ == u.id;
      drawTreeRow(2, i + 1 == users.size(), ICON_CIRCLE, ball, u.name, me ? "(you)" : nullptr, me, sel,
                  pingOf(s, u.id), u.flags, talk, &clicked, &dbl);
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
  for (std::size_t i = 0; i < s.channels.size(); i++) {
    const auto& ch = s.channels[i];
    bool lastChannel = i + 1 == s.channels.size() && s.lobby.empty();
    bool current = ch.id == s.channel;
    std::snprintf(extra, sizeof(extra), "(%zu/%u)", ch.users.size(), ch.maxUsers);
    ImGui::PushID(1000 + ch.id);
    bool sel = sel_ == Sel::Channel && selId_ == ch.id;
    drawTreeRow(1, lastChannel, ch.hasPassword ? ICON_LOCK : ICON_VOLUME, current ? pal_.accent : pal_.dim, ch.name,
                extra, current, sel, -2, 0, false, &clicked, &dbl);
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
    treeMore_ = !lastChannel;
    userRows(ch.users);
    ImGui::PopID();
  }

  // Users who are in no channel.
  if (!s.lobby.empty()) {
    std::snprintf(extra, sizeof(extra), "(%zu)", s.lobby.size());
    ImGui::PushID("lobby");
    drawTreeRow(1, true, ICON_USERS, pal_.dim, "Not in a channel", extra, false, false, -2, 0, false, &clicked,
                &dbl);
    treeMore_ = false;
    userRows(s.lobby);
    ImGui::PopID();
  }
  ImGui::PopStyleVar();
}

// ------------------------------------------------------------ info panel --

// One person in the channel view: light, name, level meter, loudness change and ping.
void App::drawPerson(const Snapshot& s, const proto::UserInfo& u, bool sameChannel, float width) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p = ImGui::GetCursorScreenPos();
  float h = px(24);
  ImGui::PushID(u.id);
  if (ImGui::InvisibleButton("##person", ImVec2(width, h))) {
    sel_ = Sel::User;
    selId_ = u.id;
  }
  ImGui::PopID();
  ImVec2 q(p.x + width, p.y + h);
  bool me = u.id == s.myId, talk = isTalking(s, u.id), muted = (u.flags & proto::kFlagMicMuted) != 0;
  std::string gain = me ? "" : gainText(u.id);
  if (ImGui::IsItemHovered()) {
    dl->AddRectFilled(p, q, pal_.hover);
    if (sameChannel && !gain.empty()) {
      ImGui::SetTooltip("Loudness changed by %s, so everyone sounds the same.", gain.c_str());
    }
  }
  dl->AddLine(ImVec2(p.x, q.y - 0.5f), ImVec2(q.x, q.y - 0.5f), pal_.treeLine);

  float cy = std::floor(p.y + h * 0.5f);
  ImVec2 c(p.x + px(10), cy);
  if (talk) dl->AddCircleFilled(c, px(8), (pal_.green & 0x00FFFFFF) | 0x50000000);
  dl->AddCircleFilled(c, px(5), talk ? pal_.green : muted ? pal_.red : pal_.treeLine);

  // The meter is shown only in my channel: I do not hear the others.
  float meterW = sameChannel ? std::min(px(150), width * 0.32f) : 0.0f;
  float meterX = q.x - px(140) - meterW;
  ImFont* f = me || talk ? fonts_.bold : fonts_.regular;
  dl->PushClipRect(p, ImVec2(sameChannel ? meterX - px(6) : q.x - px(72), q.y), true);
  std::string name = u.name + (me ? " (you)" : "");
  dl->AddText(f, f->FontSize, ImVec2(p.x + px(24), cy - f->FontSize * 0.5f), pal_.text, name.c_str());
  dl->PopClipRect();
  if (sameChannel) {
    drawMeter(dl, ImVec2(meterX, cy - px(6)), ImVec2(meterX + meterW, cy + px(6)), levelOf(s, u.id));
    ImFont* sf = fonts_.small;
    dl->AddText(sf, sf->FontSize, ImVec2(meterX + meterW + px(8), cy - sf->FontSize * 0.5f), pal_.dim, gain.c_str());
  }
  drawPing(dl, q.x - px(6), cy, pingOf(s, u.id));
}

void App::drawInfo(const Snapshot& s) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 p = ImGui::GetCursorScreenPos();
  float w = ImGui::GetContentRegionAvail().x;

  // Banner: gradient from red to light red, with the logo.
  float bh = px(64);
  dl->AddRectFilledMultiColor(p, ImVec2(p.x + w, p.y + bh), pal_.banner1, pal_.banner2, pal_.banner2, pal_.banner1);
  dl->AddLine(ImVec2(p.x, p.y + bh - 0.5f), ImVec2(p.x + w, p.y + bh - 0.5f), pal_.shadow);
  ImFont* tf = fonts_.title;
  dl->AddText(tf, tf->FontSize, ImVec2(p.x + px(16), p.y + px(10)), IM_COL32_WHITE, "dormick");
  ImFont* sf = fonts_.small;
  dl->AddText(sf, sf->FontSize, ImVec2(p.x + px(17), p.y + px(40)), IM_COL32(255, 255, 255, 215), "voice chat");
  if (s.state == ConnState::Connected) {
    ImFont* bf = fonts_.bold;
    ImVec2 ns = textSize(bf, s.serverName.c_str());
    float nx = std::max(p.x + px(140), p.x + w - ns.x - px(16));
    dl->AddText(bf, bf->FontSize, ImVec2(nx, p.y + px(14)), IM_COL32(255, 255, 255, 235), s.serverName.c_str());
    ImVec2 us = textSize(sf, s.url.c_str());
    float ux = std::max(p.x + px(140), p.x + w - us.x - px(16));
    dl->AddText(sf, sf->FontSize, ImVec2(ux, p.y + px(36)), IM_COL32(255, 255, 255, 200), s.url.c_str());
  }
  ImGui::Dummy(ImVec2(w, bh));

  ImGui::SetCursorPos(ImVec2(px(16), bh + px(12)));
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
    std::snprintf(buf, sizeof(buf), "%zu / %u", ch->users.size(), ch->maxUsers);
    infoRow("Users:", buf);
    infoRow("Password:", ch->hasPassword ? "yes" : "no");
    ImGui::Dummy(ImVec2(0, px(2)));
    if (current) {
      if (ImGui::Button(ICON_PHONE_SLASH "  Leave channel")) core_.leave();
    } else {
      bool full = ch->users.size() >= ch->maxUsers;
      ImGui::BeginDisabled(full);
      if (accentButton(full ? "Channel is full" : ICON_VOLUME "  Join channel")) requestJoin(*ch);
      ImGui::EndDisabled();
    }
    ImGui::Dummy(ImVec2(0, px(4)));
    if (ch->users.empty()) {
      ImGui::TextColored(f4(pal_.dim), "Nobody is here yet.");
    } else {
      // The list scrolls by itself, so a full channel does not push anything out.
      ImGui::BeginChild("##people", ImVec2(w - px(32), ImGui::GetContentRegionAvail().y - px(8)));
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

  float inputH = ImGui::GetFrameHeight() + px(12);  // the message field and the gaps around it
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImGui::SetCursorPos(ImVec2(2, 2));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, f4(pal_.well));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(8), px(6)));
  ImGui::BeginChild("##lines", ImVec2(ImGui::GetContentRegionAvail().x - 2, ImGui::GetContentRegionAvail().y - inputH),
                    ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::PopStyleVar();
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(6), px(2)));
  for (const ChatLine& l : chatCache_) {
    ImGui::PushFont(fonts_.small);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(1));
    ImGui::TextColored(f4(pal_.dim), "[%s]", l.time.c_str());
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(1));
    if (l.kind == ChatLine::Kind::User) {
      ImGui::PushFont(fonts_.bold);
      ImGui::TextColored(f4(l.who == s.myName ? pal_.accent : nameColor(l.who, settings_.theme == 1)), "%s:",
                         l.who.c_str());
      ImGui::PopFont();
      ImGui::SameLine();
      ImGui::TextWrapped("%s", l.text.c_str());
    } else {
      ImGui::PushStyleColor(ImGuiCol_Text, l.kind == ChatLine::Kind::Error ? pal_.red : pal_.info);
      ImGui::TextWrapped("%s", l.text.c_str());
      ImGui::PopStyleColor();
    }
  }
  if (scrollChat_) {
    ImGui::SetScrollHereY(1.0f);
    scrollChat_ = false;
  }
  ImGui::PopStyleVar();
  ImGui::EndChild();
  ImGui::PopStyleColor();
  ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  bevel(dl, ImVec2(a.x - 2, a.y - 2), ImVec2(b.x + 2, b.y + 2), false);
  dl->AddRect(ImVec2(a.x - 1, a.y - 1), ImVec2(b.x + 1, b.y + 1), pal_.border);

  // Message field and the "Send" button.
  ImGui::SetCursorPos(ImVec2(0, ImGui::GetCursorPosY() + px(5)));
  bool canChat = s.state == ConnState::Connected && s.channel != 0;
  ImGui::BeginDisabled(!canChat);
  float sendW = px(84);
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - sendW - px(6));
  if (focusChat_ && canChat) {
    ImGui::SetKeyboardFocusHere();
    focusChat_ = false;
  }
  std::string hint = canChat ? "Message to " + channelName(s, s.channel) + " (Enter to send)"
                             : (s.state == ConnState::Connected ? "Join a channel to chat" : "Not connected");
  bool send = ImGui::InputTextWithHint("##message", hint.c_str(), chatBuf_, sizeof(chatBuf_),
                                       ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::SameLine(0, px(6));
  send |= ImGui::Button(ICON_SEND "  Send", ImVec2(sendW, 0));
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
  float h = px(22);
  ImGui::Dummy(ImVec2(w, h));
  ImFont* f = fonts_.small;

  std::string state;
  if (s.state == ConnState::Connected) {
    state = "Connected to " + s.serverName + " as " + s.myName;
  } else if (s.state == ConnState::Disconnected) {
    state = "Not connected";
  } else {
    state = std::string(connStateText(s.state)) + " " + s.url;
  }
  std::string chan = s.state == ConnState::Connected && s.channel ? "Channel: " + channelName(s, s.channel)
                                                                  : "Channel: -";
  char ping[32];
  if (s.state == ConnState::Connected && s.pingMs >= 0) {
    std::snprintf(ping, sizeof(ping), "Ping: %d ms", s.pingMs);
  } else {
    std::snprintf(ping, sizeof(ping), "Ping: -");
  }
  const char* voice = !audioStatus_.empty() ? "Audio problem"
                      : audio_.deafened     ? "Deafened"
                      : audio_.micMuted     ? "Mic muted"
                                            : "Mic on";

  struct Seg { std::string text; float width; ImU32 color; };
  Seg segs[] = {
      {state, w * 0.46f, pal_.text},
      {chan, w * 0.22f, pal_.text},
      {ping, w * 0.14f, s.state == ConnState::Connected ? pingColor(s.pingMs) : pal_.dim},
      {voice, 0.0f, (!audioStatus_.empty() || audio_.micMuted || audio_.deafened) ? pal_.red : pal_.text},
  };
  float x = p.x;
  for (int i = 0; i < 4; i++) {
    float sw = i == 3 ? p.x + w - x : segs[i].width - px(3);
    ImVec2 a(x, p.y), b(x + sw, p.y + h);
    bevel(dl, a, b, false);
    dl->PushClipRect(ImVec2(a.x + 2, a.y), ImVec2(b.x - 2, b.y), true);
    dl->AddText(f, f->FontSize, ImVec2(a.x + px(6), p.y + (h - f->FontSize) * 0.5f), segs[i].color,
                segs[i].text.c_str());
    dl->PopClipRect();
    x += sw + px(3);
  }
  if (!audioStatus_.empty() && ImGui::IsMouseHoveringRect(ImVec2(x - w * 0.18f, p.y), ImVec2(p.x + w, p.y + h))) {
    ImGui::SetTooltip("%s", audioStatus_.c_str());
  }
}

// -------------------------------------------------------------- windows --

void App::drawConnectWindow(const Snapshot& s) {
  ImGui::SetNextWindowSize(ImVec2(px(420), 0), ImGuiCond_Always);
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
    ImVec2 pad = ImGui::GetStyle().WindowPadding;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 a(p.x - pad.x + 1, p.y - pad.y), b(a.x + ImGui::GetWindowWidth() - 2, a.y + px(52));
    dl->PushClipRect(a, b, false);
    dl->AddRectFilledMultiColor(a, b, pal_.banner1, pal_.banner2, pal_.banner2, pal_.banner1);
    dl->PopClipRect();
    dl->AddText(fonts_.title, fonts_.title->FontSize, ImVec2(p.x, a.y + px(7)), IM_COL32_WHITE, "dormick");
    dl->AddText(fonts_.small, fonts_.small->FontSize, ImVec2(p.x + px(1), a.y + px(33)), IM_COL32(255, 255, 255, 220),
                "Talk with your friends.");
    ImGui::Dummy(ImVec2(0, px(50)));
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
  ImGui::SetNextWindowSize(ImVec2(px(520), px(560)), ImGuiCond_Appearing);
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
        float w = ImGui::GetContentRegionAvail().x, h = px(14);
        auto toX = [&](float db) { return (std::max(-70.0f, std::min(0.0f, db)) + 70.0f) / 70.0f * (w - 4); };
        float level = audio_.micMuted ? -90.0f : audio_.inputLevelDb.load();
        float thr = audio_.vadThresholdDb.load();
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), pal_.well);
        float lx = toX(level);
        if (lx > 1) {
          dl->AddRectFilled(ImVec2(p.x + 2, p.y + 2), ImVec2(p.x + 2 + lx, p.y + h - 2),
                            level >= thr ? pal_.green : pal_.yellow);
        }
        float tx = p.x + 2 + toX(thr);
        dl->AddRectFilled(ImVec2(tx - px(1), p.y - px(2)), ImVec2(tx + px(1), p.y + h + px(2)), pal_.text);
        bevel(dl, p, ImVec2(p.x + w, p.y + h), false);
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
  ImGui::TextColored(f4(pal_.dim), "Fonts: DejaVu Sans, Font Awesome Free (SIL OFL 1.1).");
  ImGui::TextColored(f4(pal_.dim), "github.com/hodzicmirza/dormick");
  ImGui::PopFont();
  ImGui::Separator();
  if (ImGui::Button("Close", ImVec2(px(90), 0))) showAbout_ = false;
  ImGui::End();
}

}  // namespace dormick
