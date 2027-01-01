## What's new in 0.8.1

- **Double-click on a channel joins it again.** In the app, double-clicks slower
  than 0.3 seconds were ignored; in the web app they did not work in Firefox.
- "Same loudness for everyone" is now only in *Settings*, and on by default.
- The web app has a real gear for the settings and a microphone icon in the
  browser tab.

## What's new in 0.8

- **A modern look.** Clean cards with rounded corners, a new font and more
  space, in the same light red colors (and a dark theme). Everyone has a circle
  with their first letter, and a green ring while they speak.
- **Same loudness for everyone.** People have different microphones, so some
  were barely heard and others were far too loud. Now the app turns each person
  up or down by itself, and everyone in a channel sounds equally loud. It is on
  by default; you can turn it off in *Settings*.
- **See who is how loud.** Everyone in your channel has a level meter, and ping
  is shown as bars.
- **Uses less processor time.** The window is drawn only as often as needed, and
  not at all while it is minimized.
- **Easier to install:** one `.exe` for Windows, a `.dmg` for macOS and a `.deb`
  for Linux.
- The web app got the same changes and works better on phones.

(0.7 was never released; its changes are part of this version.)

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
