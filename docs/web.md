# Web app

The web app is Dormick in the browser. Open the server's address, for example
`https://dormick.hodzicmirza.com`, type a nickname and click **Connect**. There
is nothing to install, and people in the browser and in the desktop app are in
the same channels and hear each other.

It looks like the desktop app: a toolbar (disconnect, mute, deafen, leave
channel, settings, theme), a tree of channels and users with
everyone's ping, an info panel with a level meter for everyone in the channel,
the chat log and a status bar. F9 mutes the microphone, F10 deafens.
Double-click a channel to join it (on a phone: tap it, then **Join channel**).

## Browsers

| Browser | Works |
|---|---|
| Chrome, Edge, Opera, Brave (desktop and Android) | voice and chat |
| Firefox (desktop) | voice and chat |
| Safari / iPhone | depends on the version: if the browser cannot encode Opus, the page says so and you can still listen or chat; use the desktop app for voice |

The page must be opened over HTTPS (or on `localhost`), otherwise browsers do
not allow the microphone. Behind the Cloudflare Tunnel it always is.

## How it works

Everything is in one file, [`web/index.html`](../web/index.html). CMake
builds it into the server (`cmake/EmbedFile.cmake`), so the server serves it on
`/` without any extra files; `--web FOLDER` can replace it with your own page.

| Part | What it does |
|---|---|
| `Writer` / `Reader` / `decode()` | the binary protocol from [protocol.md](protocol.md), the same as `common/protocol.cpp`: big-endian numbers, `str8`/`str16`, and a message that does not end exactly where it should is thrown away |
| WebSocket | `wss://<address>/ws`, the same endpoint as the desktop app; `Hello`, `Join`, `Leave`, `Chat`, `Status`, and a `Ping` every 2 s with the last measured ping |
| AudioWorklet | runs in the browser's audio thread: passes microphone samples to the page and plays a small buffer (60 ms) for every speaker, mixed together |
| `Resampler` | the sound card may run at 44.1 kHz; the protocol is always 48 kHz |
| Voice activity | the same idea as the desktop app: frames quieter than the level in *Settings* are not sent, with 400 ms of "hang time" |
| `VoiceLeveler` | makes everyone equally loud, the same as `client/voice_leveler.cpp`; see [audio.md](audio.md#9-same-loudness-for-everyone) |
| `DoubleClick` | recognizes a double-click on a channel; the browser's own `dblclick` gets lost when the list is drawn again after the first click |
| WebCodecs `AudioEncoder` / `AudioDecoder` | Opus, 20 ms frames, 32 kbit/s, one decoder per speaker |

The browser's own echo cancellation, noise suppression and automatic gain are
turned on, which helps when people do not use headphones.

Settings (nickname, voice level, gain, volume, microphone, theme) are saved in the
browser's `localStorage` and never leave the computer.

## Security

- Names, chat and channel names from the server are put into the page only
  as text (`textContent`), never as HTML, so nobody can inject a script
  through a chat message.
- The server sends a `Content-Security-Policy` that allows scripts only from
  the page itself, plus `blob:` for the audio worklet, and connections only to
  the same server. The page cannot be put into a frame on another site, and
  `Permissions-Policy` allows the microphone only on this site.
- The page checks every message like the server does, so a broken message
  cannot crash it.
