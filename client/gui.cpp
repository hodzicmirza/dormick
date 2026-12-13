#include "gui.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "imgui.h"

namespace dormick {

namespace {

// Boje koje koristimo i za temu i za tekst.
struct Palette {
  ImVec4 text, dim, system, error, talking, me, accent;
};

Palette palette(int theme) {
  if (theme == 1) {  // terminal
    return {ImVec4(0.25f, 1.0f, 0.35f, 1), ImVec4(0.15f, 0.55f, 0.2f, 1), ImVec4(0.55f, 0.8f, 0.55f, 1),
            ImVec4(1.0f, 0.35f, 0.3f, 1), ImVec4(1.0f, 1.0f, 0.3f, 1), ImVec4(0.6f, 1.0f, 1.0f, 1),
            ImVec4(0.25f, 1.0f, 0.35f, 1)};
  }
  // klasicna siva (Windows 95/98 stil)
  return {ImVec4(0, 0, 0, 1), ImVec4(0.35f, 0.35f, 0.35f, 1), ImVec4(0.0f, 0.0f, 0.5f, 1),
          ImVec4(0.7f, 0.0f, 0.0f, 1), ImVec4(0.0f, 0.5f, 0.0f, 1), ImVec4(0.0f, 0.0f, 0.55f, 1),
          ImVec4(0.0f, 0.0f, 0.5f, 1)};
}

void copyTo(char* buf, std::size_t size, const std::string& s) {
  std::snprintf(buf, size, "%s", s.c_str());
}

bool contains(const std::vector<uint16_t>& v, uint16_t x) { return std::find(v.begin(), v.end(), x) != v.end(); }

// Retro "LED" lampica: obojen kvadratic.
void led(bool on, const ImVec4& color) {
  ImVec2 p = ImGui::GetCursorScreenPos();
  float h = ImGui::GetTextLineHeight();
  ImU32 fill = on ? ImGui::GetColorU32(color) : ImGui::GetColorU32(ImVec4(0.3f, 0.3f, 0.3f, 1));
  ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(p.x, p.y + 3), ImVec2(p.x + h - 6, p.y + h - 3), fill);
  ImGui::GetWindowDrawList()->AddRect(ImVec2(p.x, p.y + 3), ImVec2(p.x + h - 6, p.y + h - 3),
                                      ImGui::GetColorU32(ImGuiCol_Border));
  ImGui::Dummy(ImVec2(h - 4, h));
}

// Mjerac glasnoce u stilu starih programa: niz kockica.
void levelMeter(float db, float thresholdDb, float width) {
  const int boxes = 24;
  float h = ImGui::GetTextLineHeight();
  ImVec2 p = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  float boxW = width / boxes;
  // -60 dB .. 0 dB
  auto toX = [&](float d) { return (std::max(-60.0f, std::min(0.0f, d)) + 60.0f) / 60.0f * width; };
  float lit = toX(db);
  for (int i = 0; i < boxes; i++) {
    float x0 = p.x + i * boxW + 1, x1 = p.x + (i + 1) * boxW - 1;
    bool on = (i + 0.5f) * boxW <= lit;
    ImVec4 c = i < boxes * 0.6f ? ImVec4(0.1f, 0.7f, 0.1f, 1)
                                : (i < boxes * 0.85f ? ImVec4(0.85f, 0.75f, 0.0f, 1) : ImVec4(0.85f, 0.1f, 0.1f, 1));
    if (!on) c = ImVec4(c.x * 0.3f, c.y * 0.3f, c.z * 0.3f, 1);
    dl->AddRectFilled(ImVec2(x0, p.y + 2), ImVec2(x1, p.y + h - 2), ImGui::GetColorU32(c));
  }
  float tx = p.x + toX(thresholdDb);
  dl->AddLine(ImVec2(tx, p.y), ImVec2(tx, p.y + h), ImGui::GetColorU32(ImGuiCol_Text), 2.0f);
  ImGui::Dummy(ImVec2(width, h));
}

}  // namespace

App::App() = default;
App::~App() = default;

void App::init() {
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

// ---------------------------------------------------------------- tema --

void App::applyTheme() {
  ImGuiStyle& st = ImGui::GetStyle();
  st = ImGuiStyle();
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
  st.WindowPadding = ImVec2(6, 6);
  st.FramePadding = ImVec2(6, 3);
  st.ItemSpacing = ImVec2(6, 4);
  st.ScrollbarSize = 16;
  st.IndentSpacing = 18;

  ImVec4* c = st.Colors;
  if (settings_.theme == 1) {
    // Terminal: zeleno na crnom.
    ImVec4 g(0.25f, 1.0f, 0.35f, 1), gd(0.1f, 0.45f, 0.15f, 1), bg(0.02f, 0.04f, 0.02f, 1);
    ImGui::StyleColorsDark(&st);
    c[ImGuiCol_Text] = g;
    c[ImGuiCol_TextDisabled] = gd;
    c[ImGuiCol_WindowBg] = bg;
    c[ImGuiCol_ChildBg] = bg;
    c[ImGuiCol_PopupBg] = ImVec4(0.03f, 0.08f, 0.03f, 1);
    c[ImGuiCol_Border] = gd;
    c[ImGuiCol_FrameBg] = ImVec4(0.04f, 0.12f, 0.05f, 1);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.06f, 0.2f, 0.08f, 1);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.08f, 0.28f, 0.1f, 1);
    c[ImGuiCol_Button] = ImVec4(0.05f, 0.16f, 0.06f, 1);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.08f, 0.3f, 0.1f, 1);
    c[ImGuiCol_ButtonActive] = ImVec4(0.12f, 0.45f, 0.15f, 1);
    c[ImGuiCol_Header] = ImVec4(0.08f, 0.3f, 0.1f, 1);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.1f, 0.38f, 0.13f, 1);
    c[ImGuiCol_HeaderActive] = ImVec4(0.12f, 0.45f, 0.15f, 1);
    c[ImGuiCol_MenuBarBg] = ImVec4(0.03f, 0.1f, 0.04f, 1);
    c[ImGuiCol_TitleBg] = ImVec4(0.03f, 0.1f, 0.04f, 1);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.05f, 0.2f, 0.07f, 1);
    c[ImGuiCol_ScrollbarBg] = bg;
    c[ImGuiCol_ScrollbarGrab] = gd;
    c[ImGuiCol_SliderGrab] = g;
    c[ImGuiCol_SliderGrabActive] = g;
    c[ImGuiCol_CheckMark] = g;
    c[ImGuiCol_Separator] = gd;
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.6f);
  } else {
    // Klasicna siva, kao Windows 95 / stari TeamSpeak i Ventrilo.
    ImGui::StyleColorsLight(&st);
    ImVec4 grey(0.753f, 0.753f, 0.753f, 1), white(1, 1, 1, 1), navy(0, 0, 0.5f, 1);
    c[ImGuiCol_Text] = ImVec4(0, 0, 0, 1);
    c[ImGuiCol_TextDisabled] = ImVec4(0.5f, 0.5f, 0.5f, 1);
    c[ImGuiCol_WindowBg] = grey;
    c[ImGuiCol_ChildBg] = white;
    c[ImGuiCol_PopupBg] = grey;
    c[ImGuiCol_Border] = ImVec4(0.25f, 0.25f, 0.25f, 1);
    c[ImGuiCol_BorderShadow] = ImVec4(1, 1, 1, 1);
    c[ImGuiCol_FrameBg] = white;
    c[ImGuiCol_FrameBgHovered] = white;
    c[ImGuiCol_FrameBgActive] = white;
    c[ImGuiCol_Button] = grey;
    c[ImGuiCol_ButtonHovered] = ImVec4(0.83f, 0.83f, 0.83f, 1);
    c[ImGuiCol_ButtonActive] = ImVec4(0.6f, 0.6f, 0.6f, 1);
    c[ImGuiCol_Header] = ImVec4(0.65f, 0.72f, 0.9f, 1);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.78f, 0.83f, 0.95f, 1);
    c[ImGuiCol_HeaderActive] = ImVec4(0.55f, 0.62f, 0.85f, 1);
    c[ImGuiCol_MenuBarBg] = grey;
    c[ImGuiCol_TitleBg] = ImVec4(0.5f, 0.5f, 0.5f, 1);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.55f, 0.65f, 0.9f, 1);  // svijetloplava: crni tekst ostaje citljiv
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.85f, 0.85f, 0.85f, 1);
    c[ImGuiCol_ScrollbarGrab] = grey;
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.7f, 0.7f, 0.7f, 1);
    c[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.6f, 0.6f, 0.6f, 1);
    c[ImGuiCol_SliderGrab] = navy;
    c[ImGuiCol_SliderGrabActive] = navy;
    c[ImGuiCol_CheckMark] = ImVec4(0, 0, 0, 1);
    c[ImGuiCol_Separator] = ImVec4(0.5f, 0.5f, 0.5f, 1);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.2f, 0.2f, 0.2f, 0.35f);
  }
}

// ---------------------------------------------------------------- frame --

void App::frame() {
  core_.tick();
  Snapshot s = core_.snapshot();
  talking_ = mixer_.talking();

  // Precice kao u starim programima.
  if (!ImGui::GetIO().WantTextInput) {
    if (ImGui::IsKeyPressed(ImGuiKey_F9, false)) {
      audio_.micMuted = !audio_.micMuted;
      updateFlags();
    }
    if (ImGui::IsKeyPressed(ImGuiKey_F10, false)) {
      audio_.deafened = !audio_.deafened;
      updateFlags();
    }
  }

  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->WorkPos);
  ImGui::SetNextWindowSize(vp->WorkSize);
  ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                           ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar |
                           ImGuiWindowFlags_NoBringToFrontOnFocus;
  ImGui::Begin("##glavni", nullptr, flags);
  drawMenuBar();
  if (s.state == ConnState::Connected) {
    drawMainScreen(s);
  } else {
    drawConnectScreen(s);
  }
  ImGui::End();

  drawPasswordPopup();
  if (showSettings_) drawSettingsWindow();
  if (showStats_) drawStatsWindow(s);
  if (showAbout_) drawAboutWindow();
}

void App::drawMenuBar() {
  if (!ImGui::BeginMenuBar()) return;
  bool connected = core_.state() != ConnState::Disconnected;
  if (ImGui::BeginMenu("Veza")) {
    if (ImGui::MenuItem("Prekini vezu", nullptr, false, connected)) core_.disconnect();
    ImGui::Separator();
    if (ImGui::MenuItem("Izlaz", "Alt+F4")) quit_ = true;
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("Postavke")) {
    if (ImGui::MenuItem("Zvuk i mikrofon...")) showSettings_ = true;
    ImGui::Separator();
    if (ImGui::MenuItem("Tema: klasicna", nullptr, settings_.theme == 0)) {
      settings_.theme = 0;
      applyTheme();
      settings_.save();
    }
    if (ImGui::MenuItem("Tema: terminal", nullptr, settings_.theme == 1)) {
      settings_.theme = 1;
      applyTheme();
      settings_.save();
    }
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("Pomoc")) {
    if (ImGui::MenuItem("Statistika zvuka")) showStats_ = true;
    if (ImGui::MenuItem("O programu")) showAbout_ = true;
    ImGui::EndMenu();
  }
  ImGui::EndMenuBar();
}

// ------------------------------------------------------ ekran za spajanje --

void App::drawConnectScreen(const Snapshot& s) {
  Palette pal = palette(settings_.theme);
  ImVec2 avail = ImGui::GetContentRegionAvail();
  ImVec2 box(440, 200);
  ImGui::SetCursorPos(ImVec2(std::max(0.0f, (avail.x - box.x) * 0.5f),
                             ImGui::GetCursorPosY() + std::max(0.0f, (avail.y - box.y) * 0.4f)));

  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_WindowBg));
  ImGui::BeginChild("##spajanje", box, ImGuiChildFlags_Borders);
  ImGui::PopStyleColor();

  ImGui::TextColored(pal.accent, "D O R M I C K");
  ImGui::SameLine();
  ImGui::TextDisabled(" v0.2  glasovni chat");
  ImGui::Separator();
  ImGui::Spacing();

  bool busy = s.state == ConnState::Connecting || s.state == ConnState::LoggingIn;
  float labelW = 70;
  ImGui::Text("Server:");
  ImGui::SameLine(labelW);
  ImGui::SetNextItemWidth(-1);
  bool enter = ImGui::InputText("##server", serverBuf_, sizeof(serverBuf_), ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::Text("Ime:");
  ImGui::SameLine(labelW);
  ImGui::SetNextItemWidth(-1);
  enter |= ImGui::InputText("##ime", nameBuf_, sizeof(nameBuf_), ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::TextDisabled("npr. dormick.tvojadomena.com ili localhost:3000");
  ImGui::Spacing();

  ImGui::BeginDisabled(busy);
  if (ImGui::Button(busy ? "  Spajam se...  " : "  Spoji se  ") || (enter && !busy)) doConnect();
  ImGui::EndDisabled();
  if (busy) {
    ImGui::SameLine();
    if (ImGui::Button("Odustani")) core_.disconnect();
  }

  ImGui::Spacing();
  if (busy) {
    ImGui::TextWrapped("%s %s", connStateText(s.state), s.url.c_str());
  } else if (!s.lastError.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, pal.error);
    ImGui::TextWrapped("%s", s.lastError.c_str());
    ImGui::PopStyleColor();
  }
  if (!audioStatus_.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, pal.dim);
    ImGui::TextWrapped("Zvuk: %s", audioStatus_.c_str());
    ImGui::PopStyleColor();
  }
  ImGui::EndChild();
}

// -------------------------------------------------------- glavni ekran --

void App::drawMainScreen(const Snapshot& s) {
  drawToolbar(s);
  ImGui::Separator();

  float statusH = ImGui::GetFrameHeightWithSpacing() + 2;
  float h = ImGui::GetContentRegionAvail().y - statusH;
  float leftW = std::max(220.0f, ImGui::GetContentRegionAvail().x * 0.32f);

  ImGui::BeginChild("##kanali", ImVec2(leftW, h), ImGuiChildFlags_Borders);
  drawChannelTree(s);
  ImGui::EndChild();
  ImGui::SameLine();
  ImGui::BeginGroup();
  drawChat(s);
  ImGui::EndGroup();

  drawStatusBar(s);
}

void App::drawToolbar(const Snapshot& s) {
  Palette pal = palette(settings_.theme);
  bool mic = !audio_.micMuted;
  bool spk = !audio_.deafened;

  if (ImGui::Button(mic ? "Mikrofon: UKLJ" : "Mikrofon: ISKLJ")) {
    audio_.micMuted = !audio_.micMuted;
    updateFlags();
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("F9");
  ImGui::SameLine();
  if (ImGui::Button(spk ? "Zvucnici: UKLJ" : "Zvucnici: ISKLJ")) {
    audio_.deafened = !audio_.deafened;
    updateFlags();
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("F10");
  ImGui::SameLine();
  ImGui::BeginDisabled(s.channel == 0);
  if (ImGui::Button("Izadji iz kanala")) core_.leave();
  ImGui::EndDisabled();

  // "Saljem" svijetli samo kad zvuk stvarno ide na server (u kanalu smo).
  bool sending = audio_.transmitting && s.channel != 0;
  ImGui::SameLine(0, 18);
  led(sending, pal.talking);
  ImGui::SameLine();
  ImGui::TextUnformatted(sending ? "SALJEM" : "      ");
  ImGui::SameLine(0, 12);
  float w = std::min(220.0f, std::max(80.0f, ImGui::GetContentRegionAvail().x - 10));
  levelMeter(audio_.micMuted ? -90.0f : audio_.inputLevelDb.load(), audio_.vadThresholdDb.load(), w);
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Mikrofon: %.0f dB\nCrta = prag za slanje (%.0f dB)", audio_.inputLevelDb.load(),
                      audio_.vadThresholdDb.load());
  }
}

void App::drawChannelTree(const Snapshot& s) {
  Palette pal = palette(settings_.theme);

  auto drawUser = [&](const proto::UserInfo& u) {
    bool me = u.id == s.myId;
    bool talk = me ? (audio_.transmitting.load() && s.channel != 0) : contains(talking_, u.id);
    ImGui::Indent();
    ImGui::PushID(u.id);
    led(talk, pal.talking);
    ImGui::SameLine();
    if (me) ImGui::PushStyleColor(ImGuiCol_Text, pal.me);
    ImGui::Text("%s%s", u.name.c_str(), me ? " (ti)" : "");
    if (me) ImGui::PopStyleColor();
    if (u.flags & proto::kFlagMicMuted) {
      ImGui::SameLine();
      ImGui::TextColored(pal.error, "[M]");
    }
    if (u.flags & proto::kFlagDeafened) {
      ImGui::SameLine();
      ImGui::TextColored(pal.error, "[Z]");
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("ID %u%s%s", u.id, (u.flags & proto::kFlagMicMuted) ? "\nmikrofon ugasen" : "",
                        (u.flags & proto::kFlagDeafened) ? "\nzvucnici ugaseni" : "");
    }
    ImGui::PopID();
    ImGui::Unindent();
  };

  ImGui::TextColored(pal.accent, "%s", s.serverName.c_str());
  ImGui::Separator();

  for (const auto& ch : s.channels) {
    ImGui::PushID(ch.id);
    char label[128];
    std::snprintf(label, sizeof(label), "%s %s%s  (%zu/%u)", ch.id == s.channel ? ">" : " ", ch.name.c_str(),
                  ch.hasPassword ? " *" : "", ch.users.size(), ch.maxUsers);
    bool selected = ch.id == s.channel;
    if (ImGui::Selectable(label, selected, ImGuiSelectableFlags_AllowDoubleClick)) {
      if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && ch.id != s.channel) requestJoin(ch);
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Dupli klik za ulazak%s", ch.hasPassword ? "\nKanal ima lozinku" : "");
    }
    if (ImGui::BeginPopupContextItem("##meni")) {
      if (ImGui::MenuItem("Udji u kanal", nullptr, false, ch.id != s.channel)) requestJoin(ch);
      if (ImGui::MenuItem("Izadji iz kanala", nullptr, false, ch.id == s.channel)) core_.leave();
      ImGui::EndPopup();
    }
    for (const auto& u : ch.users) drawUser(u);
    ImGui::PopID();
  }

  ImGui::Spacing();
  ImGui::PushStyleColor(ImGuiCol_Text, pal.dim);
  ImGui::Text("  Predvorje (%zu)", s.lobby.size());
  ImGui::PopStyleColor();
  for (const auto& u : s.lobby) drawUser(u);
}

void App::drawChat(const Snapshot& s) {
  Palette pal = palette(settings_.theme);

  uint64_t v = core_.chatVersion();
  if (v != chatVersion_) {
    chatCache_ = core_.chatLines();
    chatVersion_ = v;
    scrollChat_ = true;
  }

  float inputH = ImGui::GetFrameHeightWithSpacing();
  float statusH = ImGui::GetFrameHeightWithSpacing() + 2;
  float h = ImGui::GetContentRegionAvail().y - inputH - statusH;
  ImGui::BeginChild("##chat", ImVec2(0, h), ImGuiChildFlags_Borders);
  for (const auto& l : chatCache_) {
    ImGui::PushStyleColor(ImGuiCol_Text, pal.dim);
    ImGui::Text("[%s]", l.time.c_str());
    ImGui::PopStyleColor();
    ImGui::SameLine();
    if (l.kind == ChatLine::Kind::User) {
      ImGui::PushStyleColor(ImGuiCol_Text, l.who == s.myName ? pal.me : pal.accent);
      ImGui::Text("<%s>", l.who.c_str());
      ImGui::PopStyleColor();
      ImGui::SameLine();
      ImGui::TextWrapped("%s", l.text.c_str());
    } else {
      ImGui::PushStyleColor(ImGuiCol_Text, l.kind == ChatLine::Kind::Error ? pal.error : pal.system);
      ImGui::TextWrapped("*** %s", l.text.c_str());
      ImGui::PopStyleColor();
    }
  }
  if (scrollChat_) {
    ImGui::SetScrollHereY(1.0f);
    scrollChat_ = false;
  }
  ImGui::EndChild();

  float btnW = ImGui::CalcTextSize("Posalji").x + ImGui::GetStyle().FramePadding.x * 2;
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - btnW - ImGui::GetStyle().ItemSpacing.x);
  if (focusChat_) {
    ImGui::SetKeyboardFocusHere();
    focusChat_ = false;
  }
  bool send = ImGui::InputTextWithHint("##poruka", s.channel ? "Poruka za kanal..." : "Udji u kanal da pises",
                                       chatBuf_, sizeof(chatBuf_), ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::SameLine();
  send |= ImGui::Button("Posalji");
  if (send) {
    core_.sendChat(chatBuf_);
    chatBuf_[0] = 0;
    focusChat_ = true;
  }
}

void App::drawStatusBar(const Snapshot& s) {
  Palette pal = palette(settings_.theme);
  ImGui::Separator();
  std::string channelName = "predvorje";
  for (const auto& ch : s.channels) {
    if (ch.id == s.channel) channelName = ch.name;
  }
  ImGui::TextColored(pal.talking, "%s", connStateText(s.state));
  ImGui::SameLine();
  ImGui::TextDisabled("|");
  ImGui::SameLine();
  ImGui::Text("%s", s.url.c_str());
  ImGui::SameLine();
  ImGui::TextDisabled("|");
  ImGui::SameLine();
  ImGui::Text("kanal: %s", channelName.c_str());
  ImGui::SameLine();
  ImGui::TextDisabled("|");
  ImGui::SameLine();
  if (s.pingMs >= 0) {
    ImGui::Text("ping %d ms", s.pingMs);
  } else {
    ImGui::Text("ping --");
  }
  if (!audioStatus_.empty()) {
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    ImGui::TextColored(pal.error, "%s", audioStatus_.c_str());
  }
}

// -------------------------------------------------------------- prozori --

void App::drawPasswordPopup() {
  if (openPasswordPopup_) {
    ImGui::OpenPopup("Lozinka kanala");
    openPasswordPopup_ = false;
  }
  ImGui::SetNextWindowSize(ImVec2(320, 0));
  if (ImGui::BeginPopupModal("Lozinka kanala", nullptr, ImGuiWindowFlags_NoResize)) {
    ImGui::Text("Ovaj kanal trazi lozinku:");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    bool enter = ImGui::InputText("##lozinka", passwordBuf_, sizeof(passwordBuf_),
                                  ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
    if (ImGui::Button("  OK  ") || enter) {
      if (pendingJoin_ > 0) core_.join(static_cast<uint8_t>(pendingJoin_), passwordBuf_);
      pendingJoin_ = -1;
      std::memset(passwordBuf_, 0, sizeof(passwordBuf_));
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Odustani") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
      pendingJoin_ = -1;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
}

void App::drawSettingsWindow() {
  ImGui::SetNextWindowSize(ImVec2(520, 0), ImGuiCond_Appearing);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  if (!ImGui::Begin("Zvuk i mikrofon", &showSettings_, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
    ImGui::End();
    return;
  }

  auto deviceCombo = [&](const char* label, const std::vector<AudioEngine::Device>& list, std::string& chosen) {
    bool changed = false;
    const char* preview = chosen.empty() ? "Podrazumijevani (sistem)" : chosen.c_str();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo(label, preview)) {
      if (ImGui::Selectable("Podrazumijevani (sistem)", chosen.empty())) {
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

  bool restart = false;
  ImGui::Text("Mikrofon:");
  restart |= deviceCombo("##ulaz", audio_.inputDevices(), settings_.inputDevice);
  ImGui::Text("Zvucnici / slusalice:");
  restart |= deviceCombo("##izlaz", audio_.outputDevices(), settings_.outputDevice);
  if (restart) {
    restartAudio();
    settings_.save();
  }

  ImGui::Separator();
  ImGui::Text("Nivo mikrofona (crta je prag za slanje):");
  levelMeter(audio_.inputLevelDb.load(), audio_.vadThresholdDb.load(), ImGui::GetContentRegionAvail().x);

  float vad = audio_.vadThresholdDb.load();
  ImGui::SetNextItemWidth(-1);
  if (ImGui::SliderFloat("##vad", &vad, -70.0f, -10.0f, "Prag za slanje: %.0f dB")) {
    audio_.vadThresholdDb = vad;
    settings_.vadThresholdDb = vad;
  }
  ImGui::TextDisabled("Zvuk tisi od praga se ne salje. Pomjeri lijevo ako te ne cuju,\n"
                      "desno ako se cuje tastatura ili sum.");

  float gain = audio_.inputGain.load();
  ImGui::SetNextItemWidth(-1);
  if (ImGui::SliderFloat("##gain", &gain, 0.0f, 4.0f, "Pojacanje mikrofona: %.1fx")) {
    audio_.inputGain = gain;
    settings_.inputGain = gain;
  }
  float vol = mixer_.volume();
  ImGui::SetNextItemWidth(-1);
  if (ImGui::SliderFloat("##vol", &vol, 0.0f, 2.0f, "Glasnoca ostalih: %.1fx")) {
    mixer_.setVolume(vol);
    settings_.outputVolume = vol;
  }

  ImGui::Separator();
  if (!audioStatus_.empty()) ImGui::TextColored(palette(settings_.theme).error, "%s", audioStatus_.c_str());
  if (ImGui::Button("Ponovo pokreni zvuk")) restartAudio();
  ImGui::SameLine();
  if (ImGui::Button("Zatvori")) {
    showSettings_ = false;
    settings_.save();
  }
  ImGui::End();
}

void App::drawStatsWindow(const Snapshot& s) {
  ImGui::SetNextWindowSize(ImVec2(560, 260), ImGuiCond_Appearing);
  if (!ImGui::Begin("Statistika zvuka", &showStats_, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
    ImGui::End();
    return;
  }
  ImGui::Text("Poslano paketa: %llu", static_cast<unsigned long long>(audio_.packetsSent.load()));
  ImGui::Separator();
  auto stats = mixer_.stats();
  if (stats.empty()) {
    ImGui::TextDisabled("Jos niko nije pricao u ovom kanalu.");
  } else if (ImGui::BeginTable("##st", 7, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
    ImGui::TableSetupColumn("Korisnik");
    ImGui::TableSetupColumn("Primljeno");
    ImGui::TableSetupColumn("Pusteno");
    ImGui::TableSetupColumn("Izgubljeno");
    ImGui::TableSetupColumn("Zakasnilo");
    ImGui::TableSetupColumn("Prekidi");
    ImGui::TableSetupColumn("U baferu");
    ImGui::TableHeadersRow();
    for (const auto& st : stats) {
      std::string name = "#" + std::to_string(st.id);
      for (const auto& ch : s.channels) {
        for (const auto& u : ch.users) {
          if (u.id == st.id) name = u.name;
        }
      }
      ImGui::TableNextRow();
      ImGui::TableNextColumn(); ImGui::TextUnformatted(name.c_str());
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
  ImGui::SetNextWindowSize(ImVec2(430, 0), ImGuiCond_Appearing);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  if (!ImGui::Begin("O programu", &showAbout_, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                                                     ImGuiWindowFlags_NoResize)) {
    ImGui::End();
    return;
  }
  ImGui::Text("Dormick 0.2");
  ImGui::TextWrapped("Jednostavan glasovni chat sa kanalima. Zvuk ide kao Opus "
                     "(48 kHz, 20 ms okviri) preko WebSocket-a.");
  ImGui::Separator();
  ImGui::Text("Protokol verzija %d", proto::kVersion);
  ImGui::Text("Precice: F9 mikrofon, F10 zvucnici");
  ImGui::TextDisabled("Biblioteke: Dear ImGui, GLFW, PortAudio,\nOpus, IXWebSocket. Font: DejaVu Sans Mono.");
  if (ImGui::Button("Zatvori")) showAbout_ = false;
  ImGui::End();
}

}  // namespace dormick
