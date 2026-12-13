cmake_minimum_required(VERSION 3.20)
project(dormick VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Tip builda" FORCE)
endif()

# Server se pokrece na Linuxu (Debian), pa ga po defaultu gradimo samo tamo.
if(UNIX AND NOT APPLE)
  set(_server_default ON)
else()
  set(_server_default OFF)
endif()

option(DORMICK_BUILD_SERVER "Izgradi server" ${_server_default})
option(DORMICK_BUILD_CLIENT "Izgradi desktop klijent (GUI)" ON)
option(DORMICK_BUILD_TESTS  "Izgradi testove" ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Dependencies)

# ---------------------------------------------------------------------------
# Zajednicki kod: protokol + jitter buffer (bez ikakvih vanjskih biblioteka)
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

  add_executable(dormick_server server/main.cpp)
  target_link_libraries(dormick_server PRIVATE dormick_server_lib)
endif()

# ---------------------------------------------------------------------------
# Klijent
# ---------------------------------------------------------------------------
if(DORMICK_BUILD_CLIENT OR DORMICK_BUILD_TESTS)
  dormick_fetch_client_net_deps()   # IXWebSocket, Opus

  # Jezgro klijenta: mreza + stanje + Opus. Nema GUI ni zvucne kartice,
  # pa ga mogu koristiti i testovi.
  add_library(dormick_client_core STATIC
    client/connection.cpp
    client/client_state.cpp
    client/opus_codec.cpp
    client/voice_mixer.cpp
  )
  target_include_directories(dormick_client_core PUBLIC client)
  target_link_libraries(dormick_client_core PUBLIC dormick_common ixwebsocket dormick_opus)
  if(DORMICK_USE_MBEDTLS AND NOT WIN32 AND NOT APPLE)
    target_compile_definitions(dormick_client_core PRIVATE DORMICK_CA_FILE="/etc/ssl/certs/ca-certificates.crt")
  endif()

  # Konzolni bot za provjeru servera (bez GUI-ja i zvucne kartice).
  add_executable(dormick_bot tools/dormick_bot.cpp)
  target_link_libraries(dormick_bot PRIVATE dormick_client_core)
endif()

if(DORMICK_BUILD_CLIENT)
  dormick_fetch_client_gui_deps()   # PortAudio, GLFW, Dear ImGui

  # Fontovi se ugradjuju u program kao nizovi bajtova, da bi radila slova
  # č ć š đ ž i ikonice bez obzira na operativni sistem.
  set(_fonts
    "DejaVuSans.ttf|dormick_font_regular"
    "DejaVuSans-Bold.ttf|dormick_font_bold"
    "fa-solid-subset.ttf|dormick_font_icons")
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
      COMMENT "Ugradjujem ${_file} u klijent")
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

  if(WIN32)
    # Bez crnog konzolnog prozora. Koristimo obicni main(), pa MSVC-u kazemo odakle krece.
    set_target_properties(dormick PROPERTIES WIN32_EXECUTABLE ON)
    if(MSVC)
      target_link_options(dormick PRIVATE /ENTRY:mainCRTStartup)
    endif()
  endif()
  if(APPLE)
    target_compile_definitions(dormick PRIVATE GL_SILENCE_DEPRECATION)
    set_target_properties(dormick PROPERTIES MACOSX_BUNDLE ON
      MACOSX_BUNDLE_BUNDLE_NAME "Dormick"
      MACOSX_BUNDLE_GUI_IDENTIFIER "ba.dormick.client"
      MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in")
  endif()
endif()

# ---------------------------------------------------------------------------
# Testovi
# ---------------------------------------------------------------------------
if(DORMICK_BUILD_TESTS)
  enable_testing()

  add_executable(test_protocol tests/test_protocol.cpp)
  target_link_libraries(test_protocol PRIVATE dormick_common)
  add_test(NAME protokol COMMAND test_protocol)

  add_executable(test_jitter tests/test_jitter.cpp)
  target_link_libraries(test_jitter PRIVATE dormick_common)
  add_test(NAME jitter_buffer COMMAND test_jitter)

  add_executable(test_audio tests/test_audio.cpp)
  target_link_libraries(test_audio PRIVATE dormick_client_core)
  add_test(NAME opus_i_mikser COMMAND test_audio)

  if(DORMICK_BUILD_SERVER)
    add_executable(test_integration tests/test_integration.cpp)
    target_link_libraries(test_integration PRIVATE dormick_server_lib dormick_client_core)
    add_test(NAME integracija COMMAND test_integration)
    set_tests_properties(integracija PROPERTIES TIMEOUT 120)

    add_executable(test_config tests/test_config.cpp)
    target_link_libraries(test_config PRIVATE dormick_server_lib)
    add_test(NAME konfiguracija COMMAND test_config)
  endif()
endif()
