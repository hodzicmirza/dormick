// Dormick desktop klijent: GLFW prozor + OpenGL + Dear ImGui.

#include <GLFW/glfw3.h>

#include <cstdio>

#include "connection.h"
#include "gui.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

// Font ugradjen u program (vidi cmake/EmbedFile.cmake).
extern const unsigned char dormick_font_data[];
extern const std::size_t dormick_font_size;

static void glfwError(int code, const char* text) { std::fprintf(stderr, "GLFW greska %d: %s\n", code, text); }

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

  GLFWwindow* window = glfwCreateWindow(960, 620, "Dormick", nullptr, nullptr);
  if (!window) {
    glfwTerminate();
    return 1;
  }
  glfwMakeContextCurrent(window);
  glfwSwapInterval(1);
  glfwSetWindowSizeLimits(window, 640, 420, GLFW_DONT_CARE, GLFW_DONT_CARE);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;  // raspored prozora ne pamtimo, postavke su u postavke.txt

  // Na ekranima sa vecom gustinom piksela (Windows/Linux) povecaj font.
  float scale = 1.0f;
#if !defined(__APPLE__)
  float sx = 1, sy = 1;
  glfwGetWindowContentScale(window, &sx, &sy);
  if (sx > 1.0f) scale = sx;
#endif

  // Latinica + prosirena latinica (č ć š đ ž i ostala slova iz regije).
  static const ImWchar ranges[] = {0x0020, 0x00FF, 0x0100, 0x017F, 0x2010, 0x205E, 0};
  ImFontConfig fc;
  fc.FontDataOwnedByAtlas = false;
  io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(dormick_font_data), static_cast<int>(dormick_font_size),
                                 15.0f * scale, &fc, ranges);
  if (scale > 1.0f) ImGui::GetStyle().ScaleAllSizes(scale);

  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init(glsl);

  dormick::initNetworking();
  dormick::App app;
  app.init();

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
