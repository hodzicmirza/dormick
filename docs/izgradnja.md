# Izgradnja

Projekat koristi CMake. Biblioteke koje nisu instalirane na sistemu CMake sam
preuzme sa GitHub-a i izgradi (`FetchContent`), pa je prva izgradnja sporija
(nekoliko minuta), a svaka sljedeća brza.

## Opcije

| Opcija | Default | Opis |
|---|---|---|
| `DORMICK_BUILD_SERVER` | ON na Linuxu, OFF drugdje | server (`dormick_server`) |
| `DORMICK_BUILD_CLIENT` | ON | desktop klijent (`dormick`) i `dormick_bot` |
| `DORMICK_BUILD_TESTS` | ON | testovi |
| `DORMICK_USE_MBEDTLS` | OFF | mbedTLS umjesto OpenSSL-a i na Linuxu (provjera Windows puta) |
| `DORMICK_FORCE_FETCH` | OFF | ne koristi sistemske Opus/PortAudio/GLFW nego ih izgradi iz izvora, kao na Windowsu |

Primjer: `cmake -S . -B build -DDORMICK_BUILD_CLIENT=OFF`

## Šta nastaje

| Program | Opis |
|---|---|
| `dormick` | desktop klijent sa GUI-jem (na macOS-u `dormick.app`) |
| `dormick_server` | server |
| `dormick_bot` | konzolni klijent za provjeru servera |
| `test_*` | testovi (pokreću se sa `ctest`) |

## Linux (Debian, Ubuntu, Kali)

```bash
sudo apt install build-essential cmake ninja-build pkg-config git \
     libssl-dev libopus-dev portaudio19-dev \
     libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Opus i PortAudio se uzimaju sa sistema (pkg-config). GLFW, Dear ImGui,
IXWebSocket, Crow i Asio se preuzimaju. GLFW se gradi samo sa X11 podrškom; na
Wayland desktopu radi preko XWaylanda.

Ako je instaliran i `libglfw3-dev`, koristi se sistemski GLFW.

## Windows

Potrebno:

- Visual Studio 2022 (ili "Build Tools for Visual Studio") sa komponentom
  "Desktop development with C++",
- CMake (dolazi uz Visual Studio) i Git.

U "Developer PowerShell for VS 2022":

```powershell
git clone https://github.com/hodzicmirza/dormick.git
cd dormick
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Program je u `build\Release\dormick.exe`. Na Windowsu se sve biblioteke
preuzimaju i grade, a za TLS (`wss://`) se koristi mbedTLS 3.6, koji CMake
takođe sam preuzme. Certifikate servera provjerava preko Windows spremišta
certifikata. Server se po defaultu ne gradi na Windowsu.

Klijent je "GUI" program: nema crnog konzolnog prozora.

## macOS

```bash
xcode-select --install          # kompajler
brew install cmake ninja        # ili CMake sa cmake.org
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
open build/dormick.app
```

TLS koristi Apple-ov ugrađeni Secure Transport. `dormick.app` u `Info.plist`
ima opis zašto treba mikrofon (`NSMicrophoneUsageDescription`). Bez toga bi
macOS tiho davao tišinu umjesto zvuka sa mikrofona. Pri prvom pokretanju macOS
pita za dozvolu za mikrofon.

Program nije potpisan Apple-ovim certifikatom, pa ga macOS pri prvom
pokretanju može blokirati. Desni klik na `dormick.app` -> *Open*, pa potvrdi.

## Gotovi programi sa GitHub-a

Svaki push na GitHub pokreće GitHub Actions (`.github/workflows/build.yml`),
koji izgradi projekat na Linuxu, Windowsu i macOS-u, pokrene testove i
napravi gotove pakete:

| Paket | Sadržaj |
|---|---|
| `dormick-linux-x86_64.tar.gz` | klijent, server, bot, `channels.txt`, systemd servis, web stranica |
| `dormick-windows-x64.zip` | klijent i bot, uz Visual C++ runtime DLL-ove (ne treba instaler) |
| `dormick-macos-arm64.zip` | `dormick.app` i bot (Apple Silicon) |

Uz svaki paket ide `README.txt` sa uputstvom. Linux paket se gradi u Ubuntu
22.04 kontejneru: program uzima glibc iz sistema, a starija glibc pri
izgradnji znači da radi i na starijim sistemima (Debian 12, Ubuntu 22.04 i
noviji).

### Nova verzija (Release)

Paketi sa običnog pusha su u tabu *Actions* i za njih treba biti prijavljen
na GitHub. Za javno preuzimanje se pravi tag:

```bash
git tag v0.5.0
git push origin v0.5.0
```

Kad svi buildovi i testovi prođu, posao `release` napravi GitHub Release sa
ta tri paketa i tekstom iz `.github/release-notes.md`. Ako neki test padne,
Release se ne pravi.

Linkovi oblika `https://github.com/hodzicmirza/dormick/releases/latest/download/IME_PAKETA` uvijek vode na zadnju verziju, pa ih koriste
README i web stranica servera (dugme "Download" samo prepozna sistem
posjetioca).

## Česte greške pri izgradnji

| Greška | Rješenje |
|---|---|
| `Could NOT find OpenSSL` (Linux) | `sudo apt install libssl-dev` |
| `X11/Xlib.h: No such file` | instaliraj X11 pakete sa liste iznad |
| `Ne mogu zakrpiti Crow` | promijenjena verzija Crow-a; vrati `GIT_TAG` u `cmake/Dependencies.cmake` na `v1.2.1.2` |
| Preuzimanje biblioteka ne radi | CMake treba internet i `git` pri prvoj izgradnji |
