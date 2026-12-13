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
