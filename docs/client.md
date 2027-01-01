# Desktop client

(For the browser version see [web.md](web.md).)

The client has the layout of the well-known voice chat programs (menu, toolbar,
channel tree), drawn as clean cards in light red colors. This document
explains every part of the window.

![Light red theme](images/light.png)

## Connecting

![Connect window](images/connect.png)

On start the **Connect to server** window opens. Later you can open it from
*Connection -> Connect...* or with the plug button on the toolbar.

1. Download the app from the [Releases](https://github.com/hodzicmirza/dormick/releases/latest)
   page (or with the "Download" link on the server's web app).
   - Windows: run `Dormick-Windows-x64.exe`. If "Windows protected your PC"
     appears, click *More info -> Run anyway*.
   - macOS: open the `.dmg` and drag Dormick to Applications. The app is not
     signed with a paid certificate: after the first try open *System Settings ->
     Privacy & Security -> Open Anyway* (older versions: right-click -> *Open*).
   - Linux: `sudo apt install ./Dormick-Linux-x86_64.deb`, then start Dormick
     from the menu or with `dormick`.
2. **Server address** is already filled in with the official server,
   `dormick.hodzicmirza.com`. For your own server type its address instead,
   for example `dormick.example.com` or `localhost:3000`.
3. In **Nickname** type a nickname (1-24 characters; letters like č ć š đ ž
   are fine).
4. Click **Connect** or press Enter.

When you connect, the window closes by itself. If the connection drops, it
opens again by itself.

How the client turns the typed address into a URL:

| You type | The client connects to |
|---|---|
| `dormick.example.com` | `wss://dormick.example.com/ws` (encrypted) |
| `localhost:3000` | `ws://localhost:3000/ws` |
| `192.168.1.10:3000` | `ws://192.168.1.10:3000/ws` |
| `https://...` / `http://...` | the same, but with `wss://` / `ws://` |
| `ws://...` or `wss://...` | exactly that |

The rule: a domain without a port means an encrypted connection (through
Cloudflare), and a local address or an address with a port means a plain one.

## Main window

```
+------------------------------------------------------------------------+
| Connection  Self  Settings  Help                                       |  menu
| [plug][x]|[mic][headset][leave]|[settings][stats][loudness]|[theme][i] |  toolbar
+-------------------------------+----------------------------------------+
| Dormick (8 online)            | dormick                        Dormick |
|  +- General (6/20)            | voice chat           ws://.../ws       |
|  |   +- (o) Ana        1 ms   |----------------------------------------|
|  |   +- (o) Lejla      0 ms   | General  voice channel                 |
|  |   +- (o) Mirza (you) [m]   | Users:      6 / 20     Password: no    |
|  +- Gaming (1/10)             | [Leave channel]                        |
|  +- Meeting (0/5)  (lock)     | (o) Ana    [######    ] +21 dB    1 ms |
|  +- Not in a channel (1)      | (o) Lejla  [######    ]  -5 dB    0 ms |
+-------------------------------+----------------------------------------+
| [16:44] Selma joined the channel                                       |  log and chat
| [16:44] Selma: Hi everyone, can you hear me?                           |
| [Message to General (Enter to send)                      ] [Send]      |
+------------------------------------------------------------------------+
| Connected to Dormick as Mirza | Channel: General | Ping: 1 ms | Mic on |  status bar
+------------------------------------------------------------------------+
```

### Menu

| Menu | Items |
|---|---|
| Connection | Connect..., Disconnect, Quit |
| Self | Mute microphone (F9), Deafen (F10), Leave channel |
| Settings | Voice & audio..., Theme (Light red / Dark) |
| Help | Voice statistics, About Dormick |

### Toolbar

Icons only. Hovering an icon shows a description. A button that is turned on
(for example a muted microphone) has a red background.

| Icon | What it does |
|---|---|
| plug | open the connect window |
| arrow out of a door | disconnect |
| microphone | mute / unmute the microphone (F9); when muted the icon is red and crossed out |
| headphones | deafen / undeafen (F10) |
| phone with a line | leave the channel |
| gear | audio settings |
| chart | voice statistics |
| sliders | same loudness for everyone, on / off |
| moon / sun | dark / light red theme |
| "i" in a circle | about |

On the far right is a light: green while your voice is really going to the
server ("Transmitting"), red while you are muted or deafened, otherwise gray
("Voice ready", "Not in a channel", "Offline"). Next to it is the level of your
microphone.

When you deafen, your voice is not sent either, and the server stops sending
you the audio of others (saves bandwidth).

### Left: the channel and user tree

- At the top is the server, below it the channels, and below each channel the
  users in it. At the bottom is the **Not in a channel** group: connected
  users who are in no channel (they hear nobody and nobody hears them).
- **One click** selects an item (light red background), and details show on the
  right.
- **Double-click a channel** = join it. Right-click gives a menu (Join
  channel / Leave channel).
- The channel you are in is bold, with a red speaker icon. A lock icon means
  the channel has a password; joining opens a password window.
- `6 / 20` is the number of users and the most allowed.
- For each user: a circle with the first letter of the name, the name and the
  **ping** on the right, as bars and a
  number. The ping is
  green under 80 ms, yellow up to 160 ms, and red above that. `- ms` means
  the ping has not been measured yet (the first few seconds after
  connecting).
- **A green ring and a green name** mean that person is speaking right now. A red
  crossed-out microphone icon: they muted their microphone. Red crossed-out
  headphones: they are deafened.
- Hovering a user shows the name, ping and state. Right-clicking yourself
  gives a menu with mute, deafen and leave channel.

The client measures its own ping (every 2 s) and gets the ping of the others
from the server every 3 s. Details are in `docs/protocol.md` (the `Ping` and
`Pings` messages).

### Right: details

At the top is a red banner with the logo, the server name and the address.
Below it are details about whatever is selected in the tree:

| Selected | What you see |
|---|---|
| server | address, number of users and channels, protocol version, your name, your ping, your channel |
| channel | number of users, whether it has a password, a **Join channel** or **Leave channel** button and the list of people |
| user | ID, channel, ping, microphone, speakers, whether they are speaking now, how much their loudness is changed; for yourself also Mute / Deafen buttons |

In the channel you are in, everyone in the list has a level meter. The number
next to it (for example `+21 dB` or `-14 dB`) shows how much the app turned that
person up or down so that everyone sounds the same. Click a person for details.

### Bottom: log and chat

The log shows system messages (gray: connecting, who joined or left) and
errors (red), and between them chat messages from your channel, each with a
time. A message is shown only once the server confirms it, so what you see is
what the others saw.

The message field is below the log. Enter or the **Send** button sends the
message to everyone in your channel. While you are not in a channel, the
field is gray.

### Status bar

Connection state and your name, the channel you are in, the ping (in color)
and the microphone state (`Mic on`, `Mic muted`, `Deafened` or
`Audio problem`). When it says "Audio problem", hover that field for details.

## Settings

*Settings -> Voice & audio...* or the gear on the toolbar.

![Dark theme](images/dark.png)

### Voice & Audio

| Setting | Description |
|---|---|
| Input device / Output device | choice of microphone and speakers; "System default" follows the system |
| Voice activation level | microphone level meter and the threshold for sending (default -45 dB) |
| Microphone gain | 0-4x, for quiet microphones |
| Output volume | 0-200%, volume of everyone who speaks |
| Same loudness for everyone in the channel | turns quiet people up and loud people down (on by default). It changes only what you hear |
| Restart audio | restart the audio (for example after plugging in headphones) |

How to set the threshold: speak normally and watch the bar. The bar is yellow
while the sound is below the threshold (not sent) and green when it is above
(sent). The vertical tick is the threshold. Put it a little to the right of
the level when you are silent (noise, a fan) and to the left of the level
when you speak. If others do not hear the start of your sentences, move the
threshold left. If they hear your keyboard, move it right.

### Appearance

Light red or Dark theme, and the list of shortcuts.

## Channel password

![Password window](images/password.png)

Double-clicking a channel with a lock (or the **Join channel** button) opens
a password window. A wrong password gives the message "Wrong password" in the
log.

## Voice statistics

*Help -> Voice statistics* or the chart icon. It shows the number of packets
sent, your ping and, for everyone who spoke: ping, the loudness change, received, played, lost and
late packets, the number of underruns and how many packets are waiting in the
jitter buffer right now. The explanation is in `docs/audio.md`.

## Where settings are stored

A plain text file, which you can also edit by hand:

| System | Path |
|---|---|
| Linux | `~/.config/dormick/settings.txt` |
| Windows | `%APPDATA%\dormick\settings.txt` |
| macOS | `~/Library/Application Support/dormick/settings.txt` |

```
server=dormick.hodzicmirza.com
name=Mirza
input_device=
output_device=
vad_threshold=-45
mic_gain=1
volume=1
same_loudness=1
theme=0
mic_muted=0
deafened=0
```

`theme=0` is light red, `theme=1` is dark.

## Problems

| Message or problem | Fix |
|---|---|
| "Invalid name" | 1-24 characters, no spaces at the start or end |
| "That name is already taken" | someone else is connected with that name (case does not matter) |
| "This client version is not supported" | the server and the client speak different protocol versions; update both |
| "Connection lost: ..." | the server is not running, the address is wrong, or there is no internet |
| Nobody hears me | Are you in a channel? Is the microphone on? Does the "Transmitting" light turn on when you speak? If not, lower the threshold in the settings. |
| Somebody is still too quiet | The app turns a person up by at most 24 dB. If that is not enough, they should raise their Microphone gain. |
| I hear nobody | Are you deafened? Is Output volume above 0? Is the right output device selected? |
| The status bar says "Audio problem" | hover that field; the device is busy or missing, pick another one and click "Restart audio" |
| macOS: the microphone gives silence | System Settings -> Privacy -> Microphone -> allow Dormick |
| Linux: many "jack server is not running" messages in the terminal | harmless: PortAudio checks every sound system on start |
