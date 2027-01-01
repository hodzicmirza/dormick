## What's new in 0.7

- **Same loudness for everyone.** People have different microphones, so some
  were barely heard and others were far too loud. Now the app turns each person
  up or down by itself, and everyone in a channel sounds equally loud. It is on
  by default; you can switch it on the toolbar or in *Settings*.
- **Nicer interface.** Everyone in your channel has a level meter, ping is shown
  as bars, speakers stand out, names in the chat have colors, and the app has an
  icon.
- **Uses less processor time.** The window is drawn only as often as needed, and
  not at all while it is minimized.
- **Easier to install:** one `.exe` for Windows, a `.dmg` for macOS and a `.deb`
  for Linux.
- The web app got the same changes, and a dark theme.

## Download

| System | File | |
|---|---|---|
| Windows 10/11 (64-bit) | `Dormick-Windows-x64.exe` | double-click it, there is no installer |
| macOS 11+ (Apple Silicon) | `Dormick-macOS-arm64.dmg` | open it and drag Dormick to Applications |
| Linux x86_64 (Debian 12, Ubuntu 22.04 and newer) | `Dormick-Linux-x86_64.deb` | `sudo apt install ./Dormick-Linux-x86_64.deb` |

Start the app, type a nickname, click **Connect**, then double-click a voice
channel.

The apps are not signed with a paid certificate:

- **Windows:** if "Windows protected your PC" appears, click *More info*, then *Run anyway*.
- **macOS:** after the first try open *System Settings -> Privacy & Security* and
  click *Open Anyway*. On older versions right-click the app and choose *Open*.

## For people who run a server

This Release contains only the app. The protocol did not change, so a 0.6 server
works with this version. To get the new web app, replace `web/index.html`; see
[Updating the server](https://github.com/hodzicmirza/dormick/blob/main/docs/server-and-cloudflare.md#4-updating-the-server).
