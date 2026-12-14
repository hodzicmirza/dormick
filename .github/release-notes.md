## What's new in 0.6

- **Web app:** open the server's address in a browser (Chrome, Edge, Firefox)
  and talk right there, with nothing to install. Browser and desktop users
  meet in the same channels. The web app is built into the server.

## What's new in 0.5

- The app connects to the official server **dormick.hodzicmirza.com** by default
  (the address is already filled in; you can still type your own).
- The server shows its own error messages in the app, e.g. "Too many
  connections from your address".
- Server security:
  - at most 5 connections per address (`--max-per-ip`), with the real address
    taken from Cloudflare;
  - connections that do not log in within 10 s are closed;
  - 5 wrong channel passwords close the connection;
  - security headers on the web page;
  - a stricter systemd sandbox (system call filter, memory and task limits).
- Everything (app, docs, code) is in English.

## Download

| System | File |
|---|---|
| Windows 10/11 (64-bit) | `dormick-windows-x64.zip` |
| macOS (Apple Silicon) | `dormick-macos-arm64.zip` |
| Linux x86_64 (app + server) | `dormick-linux-x86_64.tar.gz` |

Unzip, start the app, enter the server address and a nickname, click
**Connect**, then double-click a voice channel.

- **Windows:** if "Windows protected your PC" appears, click *More info*, then *Run anyway*.
- **macOS:** the app is not signed; right-click it and choose *Open* the first time.
- **Linux:** `sudo apt install libopus0 libportaudio2 libgl1`, then `./dormick`.
- **Server:** the Linux package contains `dormick_server` (no extra dependencies),
  the systemd service and the web page. See
  [docs/server-and-cloudflare.md](https://github.com/hodzicmirza/dormick/blob/main/docs/server-and-cloudflare.md).

The protocol version is 2: the server and the apps must be from the same release.
