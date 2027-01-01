cmake_minimum_required(VERSION 3.20)
project(dormick VERSION 0.8.1 LANGUAGES C CXX)

# Windows: put the Visual C++ runtime into the program itself, so dormick.exe is a
# single file that needs no DLLs and no installer. The policy makes the libraries
# that CMake downloads follow the same rule.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# The server runs on Linux (Debian), so by default we build it only there.
if(UNIX AND NOT APPLE)
  set(_server_default ON)
else()
  set(_server_default OFF)
endif()

option(DORMICK_BUILD_SERVER "Build the server" ${_server_default})
option(DORMICK_BUILD_CLIENT "Build the desktop client (GUI)" ON)
option(DORMICK_BUILD_TESTS  "Build the tests" ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Dependencies)

# ---------------------------------------------------------------------------
# Shared code: protocol + jitter buffer (no external libraries at all)
# ---------------------------------------------------------------------------
add_library(dormick_common STATIC
  common/protocol.cpp
)
target_include_directories(dormick_common PUBLIC common)

if(MSVC)
  target_compile_options(dormick_common PUBLIC /W3 /utf-8)
else()
  target_compile_options(dormick_common PUBLIC -Wall -Wextra)
endif()

# ---------------------------------------------------------------------------
# Server
# ---------------------------------------------------------------------------
if(DORMICK_BUILD_SERVER)
  dormick_fetch_server_deps()

  add_library(dormick_server_lib STATIC
    server/server.cpp
    server/config.cpp
  )
  target_include_directories(dormick_server_lib PUBLIC server)
  target_link_libraries(dormick_server_lib PUBLIC dormick_common crow_headers)
  # Crow would otherwise also serve every file in a "static" folder; we do not need that.
  target_compile_definitions(dormick_server_lib PRIVATE CROW_DISABLE_STATIC_DIR)

  # The web app (web/index.html) is built into the server, so it works without a web folder.
  set(_web_src "${CMAKE_CURRENT_SOURCE_DIR}/web/index.html")
  set(_web_cpp "${CMAKE_CURRENT_BINARY_DIR}/generated/dormick_web_index.cpp")
  add_custom_command(
    OUTPUT "${_web_cpp}"
    COMMAND ${CMAKE_COMMAND} -DINPUT=${_web_src} -DOUTPUT=${_web_cpp} -DNAME=dormick_web_index
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    DEPENDS "${_web_src}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    COMMENT "Embedding web/index.html into the server")
  target_sources(dormick_server_lib PRIVATE "${_web_cpp}")

  add_executable(dormick_server server/main.cpp)
  target_link_libraries(dormick_server PRIVATE dormick_server_lib)
endif()

# ---------------------------------------------------------------------------
# Client
# ---------------------------------------------------------------------------
if(DORMICK_BUILD_CLIENT OR DORMICK_BUILD_TESTS)
  dormick_fetch_client_net_deps()   # IXWebSocket, Opus

  # Client core: network + state + Opus. No GUI and no sound card,
  # so the tests can use it too.
  add_library(dormick_client_core STATIC
    client/connection.cpp
    client/client_state.cpp
    client/opus_codec.cpp
    client/voice_leveler.cpp
    client/voice_mixer.cpp
  )
  target_include_directories(dormick_client_core PUBLIC client)
  target_link_libraries(dormick_client_core PUBLIC dormick_common ixwebsocket dormick_opus)
  if(DORMICK_USE_MBEDTLS AND NOT WIN32 AND NOT APPLE)
    target_compile_definitions(dormick_client_core PRIVATE DORMICK_CA_FILE="/etc/ssl/certs/ca-certificates.crt")
  endif()

  # Console bot for checking a server (no GUI and no sound card).
  add_executable(dormick_bot tools/dormick_bot.cpp)
  target_link_libraries(dormick_bot PRIVATE dormick_client_core)
endif()

if(DORMICK_BUILD_CLIENT)
  dormick_fetch_client_gui_deps()   # PortAudio, GLFW, Dear ImGui

  # Fonts and the window icon are embedded in the program as byte arrays, so the
  # letters č ć š đ ž and the icons work on every operating system.
  set(_fonts
    "NotoSans-Regular.ttf|dormick_font_regular"
    "NotoSans-SemiBold.ttf|dormick_font_bold"
    "fa-solid-subset.ttf|dormick_font_icons"
    "icon48.rgba|dormick_icon")
  set(_font_cpps "")
  foreach(_entry IN LISTS _fonts)
    string(REPLACE "|" ";" _parts "${_entry}")
    list(GET _parts 0 _file)
    list(GET _parts 1 _name)
    set(_src "${CMAKE_CURRENT_SOURCE_DIR}/client/assets/${_file}")
    set(_cpp "${CMAKE_CURRENT_BINARY_DIR}/generated/${_name}.cpp")
    add_custom_command(
      OUTPUT "${_cpp}"
      COMMAND ${CMAKE_COMMAND} -DINPUT=${_src} -DOUTPUT=${_cpp} -DNAME=${_name}
              -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
      DEPENDS "${_src}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedFile.cmake"
      COMMENT "Embedding ${_file} into the client")
    list(APPEND _font_cpps "${_cpp}")
  endforeach()

  add_executable(dormick
    client/main.cpp
    client/gui.cpp
    client/audio_engine.cpp
    client/settings.cpp
    ${_font_cpps}
  )
  target_link_libraries(dormick PRIVATE dormick_client_core dormick_portaudio imgui_glfw)
  target_compile_definitions(dormick PRIVATE DORMICK_VERSION="${PROJECT_VERSION}")

  if(WIN32)
    # No black console window. We use a plain main(), so we tell MSVC where to start.
    set_target_properties(dormick PROPERTIES WIN32_EXECUTABLE ON)
    if(MSVC)
      target_link_options(dormick PRIVATE /ENTRY:mainCRTStartup)
    endif()
    configure_file(packaging/dormick.rc.in "${CMAKE_CURRENT_BINARY_DIR}/generated/dormick.rc" @ONLY)
    target_sources(dormick PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/dormick.rc")
  endif()
  if(APPLE)
    target_compile_definitions(dormick PRIVATE GL_SILENCE_DEPRECATION)
    set(_icns "${CMAKE_CURRENT_SOURCE_DIR}/client/assets/icon.icns")
    target_sources(dormick PRIVATE "${_icns}")
    set_source_files_properties("${_icns}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(dormick PROPERTIES MACOSX_BUNDLE ON
      MACOSX_BUNDLE_BUNDLE_NAME "Dormick"
      MACOSX_BUNDLE_ICON_FILE icon.icns
      MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
      MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
      MACOSX_BUNDLE_GUI_IDENTIFIER "ba.dormick.client"
      MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in")
  endif()
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(DORMICK_BUILD_TESTS)
  enable_testing()

  add_executable(test_protocol tests/test_protocol.cpp)
  target_link_libraries(test_protocol PRIVATE dormick_common)
  add_test(NAME protocol COMMAND test_protocol)

  add_executable(test_jitter tests/test_jitter.cpp)
  target_link_libraries(test_jitter PRIVATE dormick_common)
  add_test(NAME jitter_buffer COMMAND test_jitter)

  # The web app is tested with Node.js, if it is installed.
  find_program(NODE_PROGRAM NAMES node nodejs)
  if(NODE_PROGRAM)
    add_test(NAME web_app COMMAND ${NODE_PROGRAM} "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_web.js")
  endif()

  add_executable(test_audio tests/test_audio.cpp)
  target_link_libraries(test_audio PRIVATE dormick_client_core)
  add_test(NAME opus_and_mixer COMMAND test_audio)

  if(DORMICK_BUILD_SERVER)
    add_executable(test_integration tests/test_integration.cpp)
    target_link_libraries(test_integration PRIVATE dormick_server_lib dormick_client_core)
    add_test(NAME integration COMMAND test_integration)
    set_tests_properties(integration PROPERTIES TIMEOUT 120)

    add_executable(test_config tests/test_config.cpp)
    target_link_libraries(test_config PRIVATE dormick_server_lib)
    add_test(NAME config COMMAND test_config)
  endif()
endif()
