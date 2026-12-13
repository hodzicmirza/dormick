Dormick - voice chat with channels
https://github.com/hodzicmirza/dormick

Start the app, enter the server address (for example dormick.example.com)
and a nickname, click Connect, then double-click a voice channel.
Shortcuts: F9 mute microphone, F10 deafen.

WINDOWS
  Unzip and run dormick.exe. The first time Windows may show
  "Windows protected your PC": click "More info", then "Run anyway"
  (the app is not signed with a paid certificate).

MACOS (Apple Silicon, M1 or newer)
  Unzip and move dormick.app to Applications. The app is not signed, so
  the first time right-click it and choose "Open", or run:
      xattr -dr com.apple.quarantine /Applications/dormick.app
  Allow microphone access when macOS asks.

LINUX (x86_64; Debian 12, Ubuntu 22.04 or newer)
  The app needs a few common libraries:
      sudo apt install libopus0 libportaudio2 libgl1
  Then run ./dormick

SERVER (Linux package only)
  dormick_server has no extra dependencies. To install it as a service
  behind a Cloudflare Tunnel, see docs/server-and-cloudflare.md in the
  repository. Short version:
      sudo useradd --system --no-create-home --shell /usr/sbin/nologin dormick
      sudo mkdir -p /opt/dormick/web
      sudo cp dormick_server channels.txt /opt/dormick/
      sudo cp web/index.html /opt/dormick/web/
      sudo chown -R root:dormick /opt/dormick
      sudo cp dormick.service /etc/systemd/system/
      sudo systemctl daemon-reload && sudo systemctl enable --now dormick
