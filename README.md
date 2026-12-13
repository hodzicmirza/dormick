# Dormick

[English](#english) | [Bosanski](#bosanski)

Dormick is a small voice chat with channels, written in C++. Think of a very
small Discord or TeamSpeak that you host yourself. It is a student project:
the code is kept simple and heavily commented, and most of the attention went
into the **protocol that carries the voice**.

![Dormick, light theme](docs/slike/light.png)

<a id="english"></a>

## Features

- Voice channels (with or without a password, with a user limit), plus a list
  of people who are connected but not in a channel.
- Real-time voice: Opus codec, 48 kHz, 20 ms frames, about 32 kbit/s per
  person speaking.
- Text chat in each channel.
- **Everyone's ping** next to their name, colored green, yellow or red.
- A green light next to whoever is speaking, and icons for a muted
  microphone or a deafened user.
- Voice activity detection: silence is not sent.
- Jitter buffer and packet loss concealment (Opus PLC).
- A classic desktop interface in light red: menu bar, toolbar with icons
  (connect, mute, deafen, leave channel, settings), a tree of channels and
  users, an info panel for whatever is selected, a log with the chat, and a
  status bar. There is also a dark theme. Shortcuts: F9 mute, F10 deafen.
- One server address serves both the web page (`/`) and the WebSocket for the
  app (`/ws`), so it runs behind a Cloudflare Tunnel without opening ports.

| Light red theme | Dark theme |
|---|---|
| ![Light](docs/slike/light.png) | ![Dark](docs/slike/dark.png) |

| Connect window | Channel password |
|---|---|
| ![Connect](docs/slike/connect.png) | ![Password](docs/slike/password.png) |

## Download

Ready-made apps, no build needed (always the latest version):

| System | Download |
|---|---|
| Windows 10/11 (64-bit) | [dormick-windows-x64.zip](https://github.com/hodzicmirza/dormick/releases/latest/download/dormick-windows-x64.zip) |
| macOS (Apple Silicon) | [dormick-macos-arm64.zip](https://github.com/hodzicmirza/dormick/releases/latest/download/dormick-macos-arm64.zip) |
| Linux x86_64 (app + server) | [dormick-linux-x86_64.tar.gz](https://github.com/hodzicmirza/dormick/releases/latest/download/dormick-linux-x86_64.tar.gz) |

All files and notes are on the [Releases page](https://github.com/hodzicmirza/dormick/releases/latest). The apps are not
signed: on Windows click *More info -> Run anyway*, on macOS right-click the
app and choose *Open* the first time. On Linux install
`libopus0 libportaudio2 libgl1` first.

## How it works

```
 [app]  --wss://dormick.example.com/ws-->  [Cloudflare]  --tunnel-->  [Debian server :3000]
  mic -> VAD -> Opus -> Audio message                                  adds the sender ID and
  speakers <- mixer <- jitter buffer <- AudioOut message  <----------  forwards to the channel
```

The server **never decodes audio**. It only knows who is in which channel,
stamps the sender's ID on every voice packet and forwards it to the others.
All audio work (encoding, decoding, mixing) happens in the app.

All messages are small binary messages inside binary WebSocket frames. For
example, one voice packet from the app is `[0x04][u16 seq][Opus data]`. The
full byte-level specification is in [docs/protokol.md](docs/protokol.md).

### Ping of every user

Each app measures its own round trip time with `Ping`/`Pong` every 2 seconds
and reports the last value in its next `Ping`. Every 3 seconds the server
sends everyone a `Pings` message with `(user id, ms)` for all users. The app
shows its own ping from its own measurement, and everyone else's from `Pings`.

## Quick start (Linux)

```bash
sudo apt install build-essential cmake ninja-build pkg-config git \
     libssl-dev libopus-dev portaudio19-dev \
     libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev
git clone https://github.com/hodzicmirza/dormick.git
cd dormick
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Run everything on one computer:

```bash
./build/dormick_server            # in one terminal
./build/dormick                   # in another; server address: localhost:3000
```

A console bot that joins channel 1 and "speaks" with a 440 Hz tone, useful for
testing without a second person:

```bash
./build/dormick_bot --server localhost:3000 --name Bot --channel 1 --tone
```

Tests:

```bash
cd build && ctest --output-on-failure
```

Windows (Visual Studio 2022) and macOS builds are described in
[docs/izgradnja.md](docs/izgradnja.md). Every push is built and tested on
Linux, Windows and macOS by GitHub Actions. Pushing a tag like `v0.5.0`
also creates a GitHub Release with the packages.

## Hosting behind a Cloudflare Tunnel

The server listens on `127.0.0.1:3000`. `cloudflared` on the same machine
opens an outgoing connection to Cloudflare, so no port forwarding is needed.
One hostname does everything:

```
https://dormick.example.com/        web page (browser)
wss://dormick.example.com/ws        WebSocket (desktop app)
https://dormick.example.com/health  server status as JSON
```

In the app you only type `dormick.example.com`. A step-by-step guide for
Debian, systemd and the tunnel is in
[docs/server-i-cloudflare.md](docs/server-i-cloudflare.md).

## Server options

```
dormick_server [--port 3000] [--bind 127.0.0.1] [--channels FILE] [--web DIR]
               [--name NAME] [--max 64] [--timeout 30] [--quiet]
```

Channels are listed in a text file, one per line: `id | name | password | max_users`
(see [deploy/channels.txt](deploy/channels.txt)).

## Repository layout

```
common/      protocol (protocol.h/.cpp) and jitter buffer, shared by server and app
server/      server (Crow: HTTP + WebSocket) and its configuration
client/      desktop app: network, Opus, mixer, PortAudio, Dear ImGui interface
tools/       dormick_bot, a console client for testing a server
tests/       tests (protocol, jitter buffer, Opus/mixer, configuration, integration)
deploy/      systemd service, Cloudflare Tunnel example, channel list
web/         the page the server shows at https://your-address/
cmake/       CMake helpers (dependencies, embedding fonts)
docs/        documentation (in Bosnian)
stari/       the first version of the project (plain TCP and Node.js), kept for comparison
```

## Libraries

CMake downloads all libraries on the first build, unless Linux already has
them installed:

- [Crow](https://github.com/CrowCpp/Crow) and [Asio](https://think-async.com/Asio/): HTTP and WebSocket server
- [IXWebSocket](https://github.com/machinezone/IXWebSocket): WebSocket client with TLS
- [Opus](https://opus-codec.org/): voice codec
- [PortAudio](https://www.portaudio.com/): sound card on every system
- [Dear ImGui](https://github.com/ocornut/imgui) and [GLFW](https://www.glfw.org/): interface
- Fonts: [DejaVu Sans](https://dejavu-fonts.github.io/) and
  [Font Awesome Free](https://fontawesome.com/) icons (SIL OFL 1.1), see
  [client/assets](client/assets/README.md)

---

<a id="bosanski"></a>

## Bosanski

Dormick je jednostavan glasovni chat sa kanalima, napisan u C++-u, nešto kao
vrlo mala verzija Discorda ili TeamSpeaka koju sam hostuješ. Ovo je studentski
projekat: kod je namjerno jednostavan i detaljno komentarisan, a najviše
pažnje je posvećeno **protokolu za prenos glasa**. Sam program je na
engleskom, a dokumentacija u folderu `docs/` je na bosanskom.

### Šta zna

- Govorni kanali (sa lozinkom ili bez nje, sa ograničenjem broja korisnika) i
  lista spojenih korisnika koji nisu ni u jednom kanalu.
- Glas u stvarnom vremenu: Opus, 48 kHz, okviri od 20 ms, oko 32 kbit/s po
  osobi koja priča.
- Tekstualni chat u kanalu.
- **Ping svakog korisnika** pored imena (zeleno, žuto ili crveno).
- Zelena lampica pored osobe koja priča, ikonice za ugašen mikrofon i
  ugašene zvučnike.
- Automatsko otkrivanje govora (VAD), jitter buffer i Opus PLC.
- Klasičan interfejs u svijetlo crvenoj boji, kao stari desktop programi:
  meni, traka sa ikonicama, stablo kanala i korisnika, panel sa detaljima o
  označenom, log sa chatom i statusna traka. Ima i tamna tema. Prečice F9 i
  F10.
- Jedna adresa servera služi i web stranicu (`/`) i WebSocket (`/ws`), pa radi
  iza Cloudflare tunela bez otvaranja portova.

### Kako radi ping svih korisnika

Svaki klijent svake 2 sekunde mjeri svoj ping porukama `Ping`/`Pong` i u
sljedećem `Ping` javi serveru zadnju izmjerenu vrijednost. Server svake 3
sekunde svima pošalje poruku `Pings` sa parovima `(ID korisnika, ms)`. Svoj
ping klijent prikazuje iz svog mjerenja, a ping ostalih iz poruke `Pings`.

### Preuzimanje

Gotove aplikacije, bez izgradnje (uvijek zadnja verzija):
[Windows](https://github.com/hodzicmirza/dormick/releases/latest/download/dormick-windows-x64.zip),
[macOS](https://github.com/hodzicmirza/dormick/releases/latest/download/dormick-macos-arm64.zip),
[Linux](https://github.com/hodzicmirza/dormick/releases/latest/download/dormick-linux-x86_64.tar.gz) (u Linux paketu je i server),
ili sve na stranici [Releases](https://github.com/hodzicmirza/dormick/releases/latest).

### Brzi početak

Komande za izgradnju i pokretanje su iste kao u engleskom dijelu iznad
("Quick start"). Ukratko:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/dormick_server
./build/dormick
```

### Dokumentacija

| Dokument | Sadržaj |
|---|---|
| [docs/protokol.md](docs/protokol.md) | Kompletna specifikacija protokola, bajt po bajt |
| [docs/zvuk.md](docs/zvuk.md) | Opus, VAD, jitter buffer, PLC, miješanje, potrošnja interneta |
| [docs/arhitektura.md](docs/arhitektura.md) | Dijelovi programa, niti, tok podataka, zašto WebSocket |
| [docs/server-i-cloudflare.md](docs/server-i-cloudflare.md) | Debian, systemd, Cloudflare tunel, jedna domena za web i desktop |
| [docs/izgradnja.md](docs/izgradnja.md) | Izgradnja na Linuxu, Windowsu i macOS-u |
| [docs/klijent.md](docs/klijent.md) | Upotreba klijenta, postavke, rješavanje problema |
| [docs/testiranje.md](docs/testiranje.md) | Testovi, sanitizeri, šta je testiranjem pronađeno |
