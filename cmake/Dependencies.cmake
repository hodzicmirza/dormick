# External libraries.
#
# Rule: if a library exists on the system (Linux, pkg-config) we use it,
# and if not (Windows, macOS) CMake downloads and builds it itself (FetchContent).

include(FetchContent)
find_package(PkgConfig QUIET)
find_package(Threads REQUIRED)

set(FETCHCONTENT_QUIET ON)

# Some older libraries (PortAudio 19.7, mbedTLS 2.28) ask for CMake 2.8,
# and CMake 4 refuses such old projects without this.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

# For checking on Linux: ignore the system libraries and build everything from
# source, the same as on Windows and macOS.
option(DORMICK_FORCE_FETCH "Do not use the system Opus/PortAudio/GLFW" OFF)
option(DORMICK_USE_MBEDTLS "mbedTLS instead of OpenSSL on Linux too (for checking)" OFF)

# ---------------------------------------------------------------------------
# Server: Crow (HTTP + WebSocket) and standalone Asio. Both are header-only.
# SOURCE_SUBDIR pointing to a missing folder means "only download, do not build".
# ---------------------------------------------------------------------------
macro(dormick_fetch_server_deps)
  FetchContent_Declare(asio
    GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
    GIT_TAG        asio-1-30-2
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  _ne_gradi_)
  FetchContent_Declare(crow
    GIT_REPOSITORY https://github.com/CrowCpp/Crow.git
    GIT_TAG        v1.2.1.2
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  _ne_gradi_)
  FetchContent_MakeAvailable(asio crow)

  # Patch: Crow does not turn on TCP_NODELAY on accepted connections.
  # Without it Nagle's algorithm holds small packets (our audio is ~80 bytes)
  # for up to 40 ms, which is clearly heard as delay. We insert one line
  # right after the accept() call.
  set(_crow_srv "${crow_SOURCE_DIR}/include/crow/http_server.h")
  file(READ "${_crow_srv}" _crow_txt)
  string(FIND "${_crow_txt}" "DORMICK_NODELAY" _crow_patched)
  if(_crow_patched EQUAL -1)
    string(REPLACE
      "                      if (!ec)\n                      {\n                          asio::post(ic,"
      "                      if (!ec)\n                      {\n                          error_code nd_ec; /* DORMICK_NODELAY */\n                          p->socket().set_option(asio::ip::tcp::no_delay(true), nd_ec);\n                          asio::post(ic,"
      _crow_new "${_crow_txt}")
    if(_crow_new STREQUAL _crow_txt)
      message(FATAL_ERROR "Cannot patch Crow (TCP_NODELAY): the code has changed")
    endif()
    file(WRITE "${_crow_srv}" "${_crow_new}")
    message(STATUS "Crow: TCP_NODELAY enabled")
  endif()

  # Patch 2: when a client sends a message larger than allowed, Crow closes the connection
  # but never deletes the connection object (the is_reading flag stays true).
  # Each such attempt would leave ~4.5 KB in the server's memory.
  set(_crow_ws "${crow_SOURCE_DIR}/include/crow/websocket.h")
  file(READ "${_crow_ws}" _crow_txt)
  string(FIND "${_crow_txt}" "DORMICK_LEAKFIX" _crow_patched)
  if(_crow_patched EQUAL -1)
    string(REPLACE
      "                                error_handler_(*this, \"Message length exceeds maximum payload.\");\n                            check_destroy(MessageTooBig);"
      "                                error_handler_(*this, \"Message length exceeds maximum payload.\");\n                            is_reading = false; /* DORMICK_LEAKFIX */\n                            check_destroy(MessageTooBig);"
      _crow_new "${_crow_txt}")
    if(_crow_new STREQUAL _crow_txt)
      message(FATAL_ERROR "Cannot patch Crow (memory leak): the code has changed")
    endif()
    file(WRITE "${_crow_ws}" "${_crow_new}")
    message(STATUS "Crow: fixed the memory leak on oversized messages")
  endif()

  # Patch 3: stop() sets the shutting_down_ flag from one thread, while the thread
  # that accepts new connections reads it at the same time. A plain bool is not
  # enough there (ThreadSanitizer reports it as a data race), it needs std::atomic.
  file(READ "${_crow_srv}" _crow_txt)
  string(FIND "${_crow_txt}" "DORMICK_ATOMIC" _crow_patched)
  if(_crow_patched EQUAL -1)
    string(REPLACE
      "        bool shutting_down_ = false;"
      "        std::atomic<bool> shutting_down_{false}; /* DORMICK_ATOMIC */"
      _crow_new "${_crow_txt}")
    if(_crow_new STREQUAL _crow_txt)
      message(FATAL_ERROR "Cannot patch Crow (shutting_down_): the code has changed")
    endif()
    file(WRITE "${_crow_srv}" "${_crow_new}")
    message(STATUS "Crow: shutting_down_ is now std::atomic")
  endif()

  add_library(crow_headers INTERFACE)
  target_include_directories(crow_headers SYSTEM INTERFACE
    "${asio_SOURCE_DIR}/asio/include"
    "${crow_SOURCE_DIR}/include")
  target_compile_definitions(crow_headers INTERFACE ASIO_STANDALONE)
  target_link_libraries(crow_headers INTERFACE Threads::Threads)
endmacro()

# ---------------------------------------------------------------------------
# Client (network): IXWebSocket and Opus
# ---------------------------------------------------------------------------
macro(dormick_fetch_client_net_deps)
  # IXWebSocket: a WebSocket client that works on Linux, Windows and macOS.
  # TLS (wss://) is needed because the Cloudflare Tunnel works over HTTPS.
  set(USE_TLS ON CACHE BOOL "" FORCE)
  set(USE_ZLIB OFF CACHE BOOL "" FORCE)
  set(IXWEBSOCKET_INSTALL OFF CACHE BOOL "" FORCE)
  if(WIN32 OR DORMICK_USE_MBEDTLS)
    # On Windows we use mbedTLS, which CMake downloads itself (there is no OpenSSL).
    # DORMICK_USE_MBEDTLS=ON lets you check this on Linux too.
    set(USE_MBED_TLS ON CACHE BOOL "" FORCE)
    dormick_fetch_mbedtls()
  elseif(NOT APPLE)
    set(USE_OPEN_SSL ON CACHE BOOL "" FORCE)
  endif()
  FetchContent_Declare(ixwebsocket
    GIT_REPOSITORY https://github.com/machinezone/IXWebSocket.git
    GIT_TAG        v11.4.6
    GIT_SHALLOW    TRUE)
  FetchContent_MakeAvailable(ixwebsocket)
  if(WIN32 OR DORMICK_USE_MBEDTLS)
    # IXWebSocket sets this only when it looks for mbedTLS itself; we already provided it.
    target_compile_definitions(ixwebsocket PRIVATE IXWEBSOCKET_USE_MBED_TLS_MIN_VERSION_3)
  endif()
  # IXWebSocket has warnings that are not our concern.
  if(NOT MSVC)
    target_compile_options(ixwebsocket PRIVATE -w)
  endif()

  # Opus
  add_library(dormick_opus INTERFACE)
  set(_have_sys_opus FALSE)
  if(PKG_CONFIG_FOUND AND NOT WIN32 AND NOT DORMICK_FORCE_FETCH)
    pkg_check_modules(OPUS IMPORTED_TARGET opus)
    if(OPUS_FOUND)
      target_link_libraries(dormick_opus INTERFACE PkgConfig::OPUS)
      set(_have_sys_opus TRUE)
      message(STATUS "Opus: system library ${OPUS_VERSION}")
    endif()
  endif()
  if(NOT _have_sys_opus)
    set(OPUS_STATIC_RUNTIME ON CACHE BOOL "" FORCE)
    set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(opus
      GIT_REPOSITORY https://github.com/xiph/opus.git
      GIT_TAG        v1.5.2
      GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(opus)
    target_link_libraries(dormick_opus INTERFACE opus)
    message(STATUS "Opus: downloaded and built from source")
  endif()
endmacro()

macro(dormick_fetch_mbedtls)
  set(MSVC_STATIC_RUNTIME ON CACHE BOOL "" FORCE)
  set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
  set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
  set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(mbedtls
    GIT_REPOSITORY https://github.com/Mbed-TLS/mbedtls.git
    GIT_TAG        v3.6.2       # IXWebSocket 11.4.6 needs mbedTLS 3.6 (LTS)
    GIT_SHALLOW    TRUE)
  FetchContent_MakeAvailable(mbedtls)
  # IXWebSocket looks for mbedTLS with find_package/find_path; here we tell it where it is.
  set(MBEDTLS_INCLUDE_DIRS "${mbedtls_SOURCE_DIR}/include" CACHE PATH "" FORCE)
  set(MBEDTLS_LIBRARY mbedtls CACHE STRING "" FORCE)
  set(MBEDX509_LIBRARY mbedx509 CACHE STRING "" FORCE)
  set(MBEDCRYPTO_LIBRARY mbedcrypto CACHE STRING "" FORCE)
  set(MBEDTLS_LIBRARIES mbedtls mbedx509 mbedcrypto CACHE STRING "" FORCE)
  set(MBEDTLS_FOUND TRUE CACHE BOOL "" FORCE)
endmacro()

# ---------------------------------------------------------------------------
# Client (GUI and audio): PortAudio, GLFW, Dear ImGui
# ---------------------------------------------------------------------------
macro(dormick_fetch_client_gui_deps)
  # PortAudio
  add_library(dormick_portaudio INTERFACE)
  set(_have_sys_pa FALSE)
  if(PKG_CONFIG_FOUND AND NOT WIN32 AND NOT APPLE AND NOT DORMICK_FORCE_FETCH)
    pkg_check_modules(PORTAUDIO IMPORTED_TARGET portaudio-2.0)
    if(PORTAUDIO_FOUND)
      target_link_libraries(dormick_portaudio INTERFACE PkgConfig::PORTAUDIO)
      set(_have_sys_pa TRUE)
      message(STATUS "PortAudio: system library")
    endif()
  endif()
  if(NOT _have_sys_pa)
    set(PA_BUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(PA_BUILD_STATIC ON CACHE BOOL "" FORCE)
    set(PA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(PA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    # The whole project uses the static Visual C++ runtime (see CMakeLists.txt).
    set(PA_DLL_LINK_WITH_STATIC_RUNTIME ON CACHE BOOL "" FORCE)
    set(PA_USE_JACK OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(portaudio
      GIT_REPOSITORY https://github.com/PortAudio/portaudio.git
      GIT_TAG        v19.7.0
      GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(portaudio)
    if(TARGET portaudio_static)
      target_link_libraries(dormick_portaudio INTERFACE portaudio_static)
    else()
      target_link_libraries(dormick_portaudio INTERFACE portaudio)
    endif()
    message(STATUS "PortAudio: downloaded and built from source")
  endif()

  # GLFW (window + OpenGL context)
  if(NOT DORMICK_FORCE_FETCH)
    find_package(glfw3 3.3 QUIET)
  endif()
  if(NOT glfw3_FOUND)
    set(USE_MSVC_RUNTIME_LIBRARY_DLL OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)  # X11 also works under Wayland (XWayland)
    FetchContent_Declare(glfw
      GIT_REPOSITORY https://github.com/glfw/glfw.git
      GIT_TAG        3.4
      GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(glfw)
  endif()
  find_package(OpenGL REQUIRED)

  # Dear ImGui has no CMake, so we list the files ourselves.
  FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.8
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  _ne_gradi_)
  FetchContent_MakeAvailable(imgui)

  add_library(imgui_glfw STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
  target_include_directories(imgui_glfw PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends)
  target_link_libraries(imgui_glfw PUBLIC glfw OpenGL::GL)
endmacro()
