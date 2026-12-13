# Building

The project uses CMake. Libraries that are not installed on the system are
downloaded from GitHub and built by CMake itself (`FetchContent`), so the
first build is slower (a few minutes) and every build after that is fast.

## Options

| Option | Default | Description |
|---|---|---|
| `DORMICK_BUILD_SERVER` | ON on Linux, OFF elsewhere | the server (`dormick_server`) |
| `DORMICK_BUILD_CLIENT` | ON | the desktop client (`dormick`) and `dormick_bot` |
| `DORMICK_BUILD_TESTS` | ON | tests |
| `DORMICK_USE_MBEDTLS` | OFF | mbedTLS instead of OpenSSL on Linux too (to check the Windows path) |
| `DORMICK_FORCE_FETCH` | OFF | do not use the system Opus/PortAudio/GLFW, build them from source as on Windows |

Example: `cmake -S . -B build -DDORMICK_BUILD_CLIENT=OFF`

## What gets built

| Program | Description |
|---|---|
| `dormick` | desktop client with a GUI (`dormick.app` on macOS) |
| `dormick_server` | the server |
| `dormick_bot` | console client for checking a server |
| `test_*` | tests (run with `ctest`) |

## Linux (Debian, Ubuntu, Kali)

```bash
sudo apt install build-essential cmake ninja-build pkg-config git \
     libssl-dev libopus-dev portaudio19-dev \
     libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Opus and PortAudio are taken from the system (pkg-config). GLFW, Dear ImGui,
IXWebSocket, Crow and Asio are downloaded. GLFW is built with X11 support
only; on a Wayland desktop it runs through XWayland.

If `libglfw3-dev` is installed, the system GLFW is used.

## Windows

You need:

- Visual Studio 2022 (or "Build Tools for Visual Studio") with the
  "Desktop development with C++" component,
- CMake (comes with Visual Studio) and Git.

In "Developer PowerShell for VS 2022":

```powershell
git clone https://github.com/hodzicmirza/dormick.git
cd dormick
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The program is in `build\Release\dormick.exe`. On Windows all libraries are
downloaded and built, and TLS (`wss://`) uses mbedTLS 3.6, which CMake also
downloads by itself. Server certificates are checked against the Windows
certificate store. The server is not built on Windows by default.

The client is a "GUI" program: there is no black console window.

## macOS

```bash
xcode-select --install          # compiler
brew install cmake ninja        # or CMake from cmake.org
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
open build/dormick.app
```

TLS uses Apple's built-in Secure Transport. The `Info.plist` of `dormick.app`
explains why the microphone is needed (`NSMicrophoneUsageDescription`).
Without it macOS would silently give silence instead of microphone audio. On
the first start macOS asks for permission to use the microphone.

The program is not signed with an Apple certificate, so macOS may block it on
the first start. Right-click `dormick.app` -> *Open*, then confirm.

## Prebuilt programs from GitHub

Every push to GitHub starts GitHub Actions (`.github/workflows/build.yml`),
which builds the project on Linux, Windows and macOS, runs the tests and makes
ready packages:

| Package | Contents |
|---|---|
| `dormick-linux-x86_64.tar.gz` | client, server, bot, `channels.txt`, systemd service, web page |
| `dormick-windows-x64.zip` | client and bot, with the Visual C++ runtime DLLs (no installer needed) |
| `dormick-macos-arm64.zip` | `dormick.app` and the bot (Apple Silicon) |

Each package comes with a `README.txt` with instructions. The Linux package is
built in an Ubuntu 22.04 container: the program uses the system glibc, and an
older glibc at build time means it also runs on older systems (Debian 12,
Ubuntu 22.04 and newer).

### A new version (Release)

Packages from a normal push are in the *Actions* tab, and you must be logged
in to GitHub to download them. For public downloads, make a tag:

```bash
git tag v0.5.0
git push origin v0.5.0
```

When all builds and tests pass, the `release` job creates a GitHub Release
with those three packages and the text from `.github/release-notes.md`. If any
test fails, no Release is made.

Links of the form
`https://github.com/hodzicmirza/dormick/releases/latest/download/PACKAGE_NAME`
always point to the newest version, so the README and the server's web page
use them (the "Download" button just detects the visitor's system).

## Common build errors

| Error | Fix |
|---|---|
| `Could NOT find OpenSSL` (Linux) | `sudo apt install libssl-dev` |
| `X11/Xlib.h: No such file` | install the X11 packages from the list above |
| `Cannot patch Crow` | the Crow version changed; set `GIT_TAG` in `cmake/Dependencies.cmake` back to `v1.2.1.2` |
| Downloading libraries fails | CMake needs internet and `git` on the first build |
