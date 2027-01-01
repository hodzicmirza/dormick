// Dormick desktop client: GLFW window + OpenGL + Dear ImGui.

#include <GLFW/glfw3.h>

#include <cstdio>

#include "connection.h"
#include "gui.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "icons.h"

// Fonts embedded in the program (see cmake/EmbedFile.cmake).
extern const unsigned char dormick_font_regular_data[];
extern const std::size_t dormick_font_regular_size;
extern const unsigned char dormick_font_bold_data[];
extern const std::size_t dormick_font_bold_size;
extern const unsigned char dormick_font_icons_data[];
extern const std::size_t dormick_font_icons_size;
extern const unsigned char dormick_icon_data[];  // 48x48 RGBA (see tools/make_icon.py)

static void glfwError(int code, const char* text) { std::fprintf(stderr, "GLFW error %d: %s\n", code, text); }

// Loads one font and "merges" the icons into it, so text and icons can be
// written in the same string (e.g. ICON_MIC " Mute").
static ImFont* loadFont(const unsigned char* data, std::size_t size, float px, float iconPx) {
  // Latin + Latin Extended (č ć š đ ž) + punctuation.
  static const ImWchar textRanges[] = {0x0020, 0x017F, 0x2010, 0x205E, 0x20AC, 0x20AC, 0};
  static const ImWchar iconRanges[] = {ICON_MIN, ICON_MAX, 0};
  ImGuiIO& io = ImGui::GetIO();

  ImFontConfig fc;
  fc.FontDataOwnedByAtlas = false;  // the data is a static array in the program
  ImFont* font = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(data), static_cast<int>(size), px, &fc,
                                                textRanges);
  ImFontConfig ic;
  ic.FontDataOwnedByAtlas = false;
  ic.MergeMode = true;
  ic.PixelSnapH = true;
  ic.GlyphMinAdvanceX = iconPx;  // all icons the same width, so they line up nicely
  ic.GlyphOffset = ImVec2(0, (px - iconPx) * 0.5f - px * 0.08f);  // on the same height as the letters
  io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(dormick_font_icons_data),
                                 static_cast<int>(dormick_font_icons_size), iconPx, &ic, iconRanges);
  return font;
}

int main(int, char**) {
  glfwSetErrorCallback(glfwError);
  if (!glfwInit()) return 1;

  // OpenGL version: macOS needs a 3.2 "core" profile, the others work with 3.0.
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

  GLFWwindow* window = glfwCreateWindow(1100, 740, "Dormick", nullptr, nullptr);
  if (!window) {
    glfwTerminate();
    return 1;
  }
#if !defined(__APPLE__)  // on macOS the icon comes from the .app
  GLFWimage icon{48, 48, const_cast<unsigned char*>(dormick_icon_data)};
  glfwSetWindowIcon(window, 1, &icon);
#endif
  glfwMakeContextCurrent(window);
  glfwSwapInterval(1);
  glfwSetWindowSizeLimits(window, 760, 480, GLFW_DONT_CARE, GLFW_DONT_CARE);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.MouseDoubleClickTime = 0.5f;  // like Windows and most desktops; ImGui's own 0.3 s is too fast for many people
  io.IniFilename = nullptr;  // we do not save the window layout, settings are in settings.txt

  // On screens with a higher pixel density (Windows/Linux) make the font larger.
  float scale = 1.0f;
#if !defined(__APPLE__)
  float sx = 1, sy = 1;
  glfwGetWindowContentScale(window, &sx, &sy);
  if (sx > 1.0f) scale = sx;
#endif

  dormick::Fonts fonts;
  fonts.regular = loadFont(dormick_font_regular_data, dormick_font_regular_size, 18.0f * scale, 14.0f * scale);
  fonts.bold = loadFont(dormick_font_bold_data, dormick_font_bold_size, 18.0f * scale, 14.0f * scale);
  fonts.small = loadFont(dormick_font_regular_data, dormick_font_regular_size, 15.5f * scale, 12.0f * scale);
  fonts.smallBold = loadFont(dormick_font_bold_data, dormick_font_bold_size, 15.5f * scale, 12.0f * scale);
  fonts.icons = loadFont(dormick_font_regular_data, dormick_font_regular_size, 20.0f * scale, 16.0f * scale);
  fonts.title = loadFont(dormick_font_bold_data, dormick_font_bold_size, 27.0f * scale, 20.0f * scale);
  fonts.scale = scale;

  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init(glsl);

  dormick::initNetworking();
  dormick::App app;
  app.init(fonts);

  double lastInput = glfwGetTime();
  while (!glfwWindowShouldClose(window) && !app.wantsQuit()) {
    // Drawing costs processor time, so we draw only as often as needed:
    //   30 times per second while somebody speaks or the mouse/keyboard is used,
    //   6 times per second when nothing is happening (new chat still appears),
    //   not at all while the window is minimized.
    bool minimized = glfwGetWindowAttrib(window, GLFW_ICONIFIED) != 0;
    double before = glfwGetTime();
    double wait = minimized ? 0.5 : (app.animating() || before - lastInput < 1.0) ? 1.0 / 30.0 : 1.0 / 6.0;
    glfwWaitEventsTimeout(wait);
    if (glfwGetTime() - before < wait * 0.9) lastInput = glfwGetTime();  // woken up early: an event came
    if (minimized) {
      app.tick();
      continue;
    }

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
