# Vanjske biblioteke.
#
# Pravilo: ako biblioteka postoji na sistemu (Linux, pkg-config) koristimo nju,
# a ako ne postoji (Windows, macOS) CMake je sam skine i izgradi (FetchContent).

include(FetchContent)
find_package(PkgConfig QUIET)
find_package(Threads REQUIRED)

set(FETCHCONTENT_QUIET ON)

# Neke starije biblioteke (PortAudio 19.7, mbedTLS 2.28) traze CMake 2.8,
# a CMake 4 odbija tako stare projekte bez ovoga.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

# Za provjeru na Linuxu: ignorisi sistemske biblioteke i sve izgradi iz
# izvora, isto kao na Windowsu i macOS-u.
option(DORMICK_FORCE_FETCH "Ne koristi sistemske Opus/PortAudio/GLFW" OFF)
option(DORMICK_USE_MBEDTLS "mbedTLS umjesto OpenSSL-a i na Linuxu (za provjeru)" OFF)

# ---------------------------------------------------------------------------
# Server: Crow (HTTP + WebSocket) i standalone Asio. Oba su header-only.
# SOURCE_SUBDIR na nepostojeci folder znaci "samo skini, nemoj graditi".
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

  # Zakrpa: Crow ne ukljucuje TCP_NODELAY na primljenim konekcijama.
  # Bez toga Nagle-ov algoritam zadrzava male pakete (nas zvuk je ~80 bajta)
  # i do 40 ms, sto se jasno cuje kao kasnjenje. Ubacujemo jednu liniju
  # odmah poslije accept() poziva.
  set(_crow_srv "${crow_SOURCE_DIR}/include/crow/http_server.h")
  file(READ "${_crow_srv}" _crow_txt)
  string(FIND "${_crow_txt}" "DORMICK_NODELAY" _crow_patched)
  if(_crow_patched EQUAL -1)
    string(REPLACE
      "                      if (!ec)\n                      {\n                          asio::post(ic,"
      "                      if (!ec)\n                      {\n                          error_code nd_ec; /* DORMICK_NODELAY */\n                          p->socket().set_option(asio::ip::tcp::no_delay(true), nd_ec);\n                          asio::post(ic,"
      _crow_new "${_crow_txt}")
    if(_crow_new STREQUAL _crow_txt)
      message(FATAL_ERROR "Ne mogu zakrpiti Crow (TCP_NODELAY): kod se promijenio")
    endif()
    file(WRITE "${_crow_srv}" "${_crow_new}")
    message(STATUS "Crow: ukljucen TCP_NODELAY")
  endif()

  # Zakrpa 2: kad klijent posalje poruku vecu od dozvoljene, Crow zatvori vezu
  # ali objekat konekcije nikad ne obrise (zastavica is_reading ostane true).
  # Svaki takav pokusaj bi ostavio ~4.5 KB u memoriji servera.
  set(_crow_ws "${crow_SOURCE_DIR}/include/crow/websocket.h")
  file(READ "${_crow_ws}" _crow_txt)
  string(FIND "${_crow_txt}" "DORMICK_LEAKFIX" _crow_patched)
  if(_crow_patched EQUAL -1)
    string(REPLACE
      "                                error_handler_(*this, \"Message length exceeds maximum payload.\");\n                            check_destroy(MessageTooBig);"
      "                                error_handler_(*this, \"Message length exceeds maximum payload.\");\n                            is_reading = false; /* DORMICK_LEAKFIX */\n                            check_destroy(MessageTooBig);"
      _crow_new "${_crow_txt}")
    if(_crow_new STREQUAL _crow_txt)
      message(FATAL_ERROR "Ne mogu zakrpiti Crow (curenje memorije): kod se promijenio")
    endif()
    file(WRITE "${_crow_ws}" "${_crow_new}")
    message(STATUS "Crow: popravljeno curenje memorije kod prevelikih poruka")
  endif()

  # Zakrpa 3: stop() postavlja zastavicu shutting_down_ iz jedne niti, a nit
  # koja prima nove konekcije je cita u isto vrijeme. Obican bool tu nije
  # dovoljan (ThreadSanitizer to prijavi kao data race), treba std::atomic.
  file(READ "${_crow_srv}" _crow_txt)
  string(FIND "${_crow_txt}" "DORMICK_ATOMIC" _crow_patched)
  if(_crow_patched EQUAL -1)
    string(REPLACE
      "        bool shutting_down_ = false;"
      "        std::atomic<bool> shutting_down_{false}; /* DORMICK_ATOMIC */"
      _crow_new "${_crow_txt}")
    if(_crow_new STREQUAL _crow_txt)
      message(FATAL_ERROR "Ne mogu zakrpiti Crow (shutting_down_): kod se promijenio")
    endif()
    file(WRITE "${_crow_srv}" "${_crow_new}")
    message(STATUS "Crow: shutting_down_ je sada std::atomic")
  endif()

  add_library(crow_headers INTERFACE)
  target_include_directories(crow_headers SYSTEM INTERFACE
    "${asio_SOURCE_DIR}/asio/include"
    "${crow_SOURCE_DIR}/include")
  target_compile_definitions(crow_headers INTERFACE ASIO_STANDALONE)
  target_link_libraries(crow_headers INTERFACE Threads::Threads)
endmacro()

# ---------------------------------------------------------------------------
# Klijent (mreza): IXWebSocket i Opus
# ---------------------------------------------------------------------------
macro(dormick_fetch_client_net_deps)
  # IXWebSocket: WebSocket klijent koji radi na Linuxu, Windowsu i macOS-u.
  # TLS (wss://) je potreban jer Cloudflare tunel radi preko HTTPS-a.
  set(USE_TLS ON CACHE BOOL "" FORCE)
  set(USE_ZLIB OFF CACHE BOOL "" FORCE)
  set(IXWEBSOCKET_INSTALL OFF CACHE BOOL "" FORCE)
  if(WIN32 OR DORMICK_USE_MBEDTLS)
    # Na Windowsu koristimo mbedTLS koji CMake sam skine (nema OpenSSL-a).
    # DORMICK_USE_MBEDTLS=ON sluzi da se ovo provjeri i na Linuxu.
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
    # IXWebSocket ovo postavlja samo kad sam trazi mbedTLS; mi smo ga vec dali.
    target_compile_definitions(ixwebsocket PRIVATE IXWEBSOCKET_USE_MBED_TLS_MIN_VERSION_3)
  endif()
  # IXWebSocket ima upozorenja koja nisu nasa briga.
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
      message(STATUS "Opus: sistemska biblioteka ${OPUS_VERSION}")
    endif()
  endif()
  if(NOT _have_sys_opus)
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
    message(STATUS "Opus: skinut i izgradjen iz izvora")
  endif()
endmacro()

macro(dormick_fetch_mbedtls)
  set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
  set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
  set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(mbedtls
    GIT_REPOSITORY https://github.com/Mbed-TLS/mbedtls.git
    GIT_TAG        v3.6.2       # IXWebSocket 11.4.6 trazi mbedTLS 3.6 (LTS)
    GIT_SHALLOW    TRUE)
  FetchContent_MakeAvailable(mbedtls)
  # IXWebSocket trazi mbedTLS preko find_package/find_path; ovdje mu kazemo gdje je.
  set(MBEDTLS_INCLUDE_DIRS "${mbedtls_SOURCE_DIR}/include" CACHE PATH "" FORCE)
  set(MBEDTLS_LIBRARY mbedtls CACHE STRING "" FORCE)
  set(MBEDX509_LIBRARY mbedx509 CACHE STRING "" FORCE)
  set(MBEDCRYPTO_LIBRARY mbedcrypto CACHE STRING "" FORCE)
  set(MBEDTLS_LIBRARIES mbedtls mbedx509 mbedcrypto CACHE STRING "" FORCE)
  set(MBEDTLS_FOUND TRUE CACHE BOOL "" FORCE)
endmacro()

# ---------------------------------------------------------------------------
# Klijent (GUI i zvuk): PortAudio, GLFW, Dear ImGui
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
      message(STATUS "PortAudio: sistemska biblioteka")
    endif()
  endif()
  if(NOT _have_sys_pa)
    set(PA_BUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(PA_BUILD_STATIC ON CACHE BOOL "" FORCE)
    set(PA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(PA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    # PortAudio na MSVC-u inace trazi staticki runtime (/MT), a ostatak projekta
    # koristi dinamicki (/MD); to se ne moze linkati zajedno.
    set(PA_DLL_LINK_WITH_STATIC_RUNTIME OFF CACHE BOOL "" FORCE)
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
    message(STATUS "PortAudio: skinut i izgradjen iz izvora")
  endif()

  # GLFW (prozor + OpenGL kontekst)
  if(NOT DORMICK_FORCE_FETCH)
    find_package(glfw3 3.3 QUIET)
  endif()
  if(NOT glfw3_FOUND)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)  # X11 radi i pod Waylandom (XWayland)
    FetchContent_Declare(glfw
      GIT_REPOSITORY https://github.com/glfw/glfw.git
      GIT_TAG        3.4
      GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(glfw)
  endif()
  find_package(OpenGL REQUIRED)

  # Dear ImGui nema CMake, pa sami nabrojimo fajlove.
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
