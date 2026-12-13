// Dormick desktop klijent: GLFW prozor + OpenGL + Dear ImGui.

#include <GLFW/glfw3.h>

#include <cstdio>

#include "connection.h"
#include "gui.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "icons.h"

// Fontovi ugradjeni u program (vidi cmake/EmbedFile.cmake).
extern const unsigned char dormick_font_regular_data[];
extern const std::size_t dormick_font_regular_size;
extern const unsigned char dormick_font_bold_data[];
extern const std::size_t dormick_font_bold_size;
extern const unsigned char dormick_font_icons_data[];
extern const std::size_t dormick_font_icons_size;

static void glfwError(int code, const char* text) { std::fprintf(stderr, "GLFW error %d: %s\n", code, text); }

// Ucita jedan font i u njega "umijesa" ikonice, da se tekst i ikonice mogu
// pisati u istom stringu (npr. ICON_MIC " Mute").
static ImFont* loadFont(const unsigned char* data, std::size_t size, float px, float iconPx) {
  // Latinica + prosirena latinica (č ć š đ ž) + interpunkcija.
  static const ImWchar textRanges[] = {0x0020, 0x017F, 0x2010, 0x205E, 0x20AC, 0x20AC, 0};
  static const ImWchar iconRanges[] = {ICON_MIN, ICON_MAX, 0};
  ImGuiIO& io = ImGui::GetIO();

  ImFontConfig fc;
  fc.FontDataOwnedByAtlas = false;  // podaci su staticki niz u programu
  ImFont* font = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(data), static_cast<int>(size), px, &fc,
                                                textRanges);
  ImFontConfig ic;
  ic.FontDataOwnedByAtlas = false;
  ic.MergeMode = true;
  ic.PixelSnapH = true;
  ic.GlyphMinAdvanceX = iconPx;  // sve ikonice iste sirine, da se lijepo poravnaju
  ic.GlyphOffset = ImVec2(0, (px - iconPx) * 0.5f);
  io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(dormick_font_icons_data),
                                 static_cast<int>(dormick_font_icons_size), iconPx, &ic, iconRanges);
  return font;
}

int main(int, char**) {
  glfwSetErrorCallback(glfwError);
  if (!glfwInit()) return 1;

  // OpenGL verzija: macOS trazi 3.2 "core" profil, ostali rade sa 3.0.
#if defined(__APPLE__)
  const char* glsl = "#version 150";
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#else
  const char* glsl = "#version 130";
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
#endif

  GLFWwindow* window = glfwCreateWindow(1100, 700, "Dormick", nullptr, nullptr);
  if (!window) {
    glfwTerminate();
    return 1;
  }
  glfwMakeContextCurrent(window);
  glfwSwapInterval(1);
  glfwSetWindowSizeLimits(window, 760, 480, GLFW_DONT_CARE, GLFW_DONT_CARE);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;  // raspored prozora ne pamtimo, postavke su u settings.txt

  // Na ekranima sa vecom gustinom piksela (Windows/Linux) povecaj font.
  float scale = 1.0f;
#if !defined(__APPLE__)
  float sx = 1, sy = 1;
  glfwGetWindowContentScale(window, &sx, &sy);
  if (sx > 1.0f) scale = sx;
#endif

  dormick::Fonts fonts;
  fonts.regular = loadFont(dormick_font_regular_data, dormick_font_regular_size, 15.0f * scale, 14.0f * scale);
  fonts.bold = loadFont(dormick_font_bold_data, dormick_font_bold_size, 15.0f * scale, 14.0f * scale);
  fonts.small = loadFont(dormick_font_regular_data, dormick_font_regular_size, 12.5f * scale, 11.5f * scale);
  fonts.smallBold = loadFont(dormick_font_bold_data, dormick_font_bold_size, 12.0f * scale, 11.0f * scale);
  fonts.icons = loadFont(dormick_font_regular_data, dormick_font_regular_size, 18.0f * scale, 17.0f * scale);
  fonts.title = loadFont(dormick_font_bold_data, dormick_font_bold_size, 24.0f * scale, 20.0f * scale);
  fonts.scale = scale;

  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init(glsl);

  dormick::initNetworking();
  dormick::App app;
  app.init(fonts);

  while (!glfwWindowShouldClose(window) && !app.wantsQuit()) {
    // Cekaj dogadjaje, ali najvise 1/30 s: lampice "ko prica" se moraju osvjezavati.
    glfwWaitEventsTimeout(1.0 / 30.0);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.frame();
    ImGui::Render();

    int w, h;
    glfwGetFramebufferSize(window, &w, &h);
    glViewport(0, 0, w, h);
    ImVec4 bg = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
    glClearColor(bg.x, bg.y, bg.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glfwSwapBuffers(window);
  }

  app.shutdown();
  dormick::shutdownNetworking();

  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
  glfwDestroyWindow(window);
  glfwTerminate();
  return 0;
}
