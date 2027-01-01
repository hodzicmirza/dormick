# Dormick

Dormick is a small voice chat with channels, written in C++. Think of a very
small Discord or TeamSpeak that you host yourself. It is a student project:
the code is kept simple and heavily commented, and most of the attention went
into the **protocol that carries the voice**.

**Official server: [dormick.hodzicmirza.com](https://dormick.hodzicmirza.com)**
Open it in a browser to talk right there (the **web app**), or type
`dormick.hodzicmirza.com` into the desktop app (it is already filled in).
Browser and desktop users meet in the same channels.

![Dormick, light theme](docs/images/light.png)


## Features

- Voice channels (with or without a password, with a user limit), plus a list
  of people who are connected but not in a channel.
- Real-time voice: Opus codec, 48 kHz, 20 ms frames, about 32 kbit/s per
  person speaking.
- Text chat in each channel.
- **Everyone's ping** next to their name, colored green, yellow or red.
- A green ring around whoever is speaking, and icons for a muted
  microphone or a deafened user.
- **Same loudness for everyone**: quiet people are turned up and loud ones
  down, automatically, so nobody in a channel stands out.
- Voice activity detection: silence is not sent.
- Jitter buffer and packet loss concealment (Opus PLC).
- A clean, modern interface in light red: menu bar, toolbar with icons
  (connect, mute, deafen, leave channel, settings), a tree of channels and
  users, an info panel with a level meter for everyone in the channel, a log
  with the chat, and a status bar. There is also a dark theme. Shortcuts: F9 mute, F10 deafen.
- **Web app**: the same voice chat in the browser (Chrome, Edge, Firefox),
  with nothing to install. It is built into the server and speaks the same
  protocol as the desktop app. See [docs/web.md](docs/web.md).
- One server address serves both the web app (`/`) and the WebSocket
  (`/ws`), so it runs behind a Cloudflare Tunnel without opening ports.

| Light red theme | Dark theme |
|---|---|
| ![Light](docs/images/light.png) | ![Dark](docs/images/dark.png) |

| Connect window | Channel password |
|---|---|
| ![Connect](docs/images/connect.png) | ![Password](docs/images/password.png) |

## Download

Only the app, ready to use. Nothing to build and no need to clone this repository:

| System | Download | Then |
|---|---|---|
| Windows 10/11 (64-bit) | [Dormick-Windows-x64.exe](https://github.com/hodzicmirza/dormick/releases/latest/download/Dormick-Windows-x64.exe) | double-click it; there is no installer |
| macOS 11+ (Apple Silicon) | [Dormick-macOS-arm64.dmg](https://github.com/hodzicmirza/dormick/releases/latest/download/Dormick-macOS-arm64.dmg) | open it and drag Dormick to Applications |
| Linux x86_64 (Debian 12, Ubuntu 22.04 and newer) | [Dormick-Linux-x86_64.deb](https://github.com/hodzicmirza/dormick/releases/latest/download/Dormick-Linux-x86_64.deb) | `sudo apt install ./Dormick-Linux-x86_64.deb`, then start Dormick from the menu |

The apps are not signed with a paid certificate, so the first start needs one
extra click:

- **Windows** ("Windows protected your PC"): *More info -> Run anyway*.
- **macOS** ("cannot be verified"): *System Settings -> Privacy & Security ->
  Open Anyway*; on older versions right-click the app and choose *Open*.

On any other system use the web app. To run your own server, see
[docs/server-and-cloudflare.md](docs/server-and-cloudflare.md).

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
full byte-level specification is in [docs/protocol.md](docs/protocol.md).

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
[docs/building.md](docs/building.md). Every push is built and tested on
Linux, Windows and macOS by GitHub Actions. Pushing a tag like `v0.5.0`
also creates a GitHub Release with the packages.

## Hosting behind a Cloudflare Tunnel

The server listens on `127.0.0.1:3000`. `cloudflared` on the same machine
opens an outgoing connection to Cloudflare, so no port forwarding is needed.
One hostname does everything:

```
https://dormick.example.com/        web app (browser)
wss://dormick.example.com/ws        WebSocket (desktop app)
https://dormick.example.com/health  server status as JSON
```

In the app you only type `dormick.example.com`. A step-by-step guide for
Debian, systemd and the tunnel is in
[docs/server-and-cloudflare.md](docs/server-and-cloudflare.md).

## Server options

```
dormick_server [--port 3000] [--bind 127.0.0.1] [--channels FILE] [--web DIR]
               [--name NAME] [--max 64] [--max-per-ip 5] [--timeout 30] [--quiet]
```

Channels are listed in a text file, one per line: `id | name | password | max_users`
(see [deploy/channels.txt](deploy/channels.txt)).

## Security

What the server does to keep attackers out and keep it running:

- **No open ports.** The server listens only on `127.0.0.1`; the only way in is
  the Cloudflare Tunnel, which also does TLS (`wss://`, `https://`).
- **Strict protocol.** Every message is checked byte by byte and never read
  past its end; a malformed message closes the connection. Messages are at
  most 4 KB. 20000 random messages are thrown at the decoders in the tests.
- **Rate limits** for audio, chat and commands per connection.
- **At most 5 connections per address** (the real address comes from
  Cloudflare's `CF-Connecting-IP` header, trusted only from `127.0.0.1`), and
  connections that do not log in within 10 s are closed, so nobody can fill
  the server with empty connections.
- **Channel passwords:** compared in constant time; after 5 wrong tries the
  connection is closed.
- **Web page:** only files from the web folder (no `..`, no hidden files),
  with security headers (CSP, `X-Frame-Options`, `nosniff`).
- **systemd sandbox:** its own user without a login, read-only file system,
  no capabilities, a system call filter, memory and task limits
  (`systemd-analyze security` score 1.3, "OK").
- Checked with AddressSanitizer, UndefinedBehaviorSanitizer and
  ThreadSanitizer.

Details and extra Cloudflare settings are in
[docs/server-and-cloudflare.md](docs/server-and-cloudflare.md#5-security).

## Repository layout

```
common/      protocol (protocol.h/.cpp) and jitter buffer, shared by server and app
server/      server (Crow: HTTP + WebSocket) and its configuration
client/      desktop app: network, Opus, mixer, PortAudio, Dear ImGui interface
tools/       dormick_bot, a console client for testing a server
tests/       tests (protocol, jitter buffer, Opus/mixer, web app, configuration, integration)
packaging/   the .deb, .dmg and .exe details of the desktop app
deploy/      systemd service, Cloudflare Tunnel example, channel list
web/         the page the server shows at https://your-address/
cmake/       CMake helpers (dependencies, embedding fonts)
docs/        documentation
legacy/       the first version of the project (plain TCP and Node.js), kept for comparison
```

## Libraries

CMake downloads all libraries on the first build, unless Linux already has
them installed:

- [Crow](https://github.com/CrowCpp/Crow) and [Asio](https://think-async.com/Asio/): HTTP and WebSocket server
- [IXWebSocket](https://github.com/machinezone/IXWebSocket): WebSocket client with TLS
- [Opus](https://opus-codec.org/): voice codec
- [PortAudio](https://www.portaudio.com/): sound card on every system
- [Dear ImGui](https://github.com/ocornut/imgui) and [GLFW](https://www.glfw.org/): interface
- Fonts: [Noto Sans](https://fonts.google.com/noto/specimen/Noto+Sans) and
  [Font Awesome Free](https://fontawesome.com/) icons (SIL OFL 1.1), see
  [client/assets](client/assets/README.md)

## Documentation

| Document | Contents |
|---|---|
| [docs/protocol.md](docs/protocol.md) | The complete protocol specification, byte by byte |
| [docs/audio.md](docs/audio.md) | Opus, VAD, jitter buffer, PLC, mixing, bandwidth |
| [docs/architecture.md](docs/architecture.md) | Parts of the program, threads, data flow, why WebSocket |
| [docs/server-and-cloudflare.md](docs/server-and-cloudflare.md) | Debian, systemd, Cloudflare Tunnel, one domain for web and desktop |
| [docs/building.md](docs/building.md) | Building on Linux, Windows and macOS |
| [docs/client.md](docs/client.md) | Using the client, settings, troubleshooting |
| [docs/web.md](docs/web.md) | The web app: browsers, how it works, security |
| [docs/testing.md](docs/testing.md) | Tests, sanitizers, what testing found |
