# Architecture

## Parts

```
+------------------------- common/ ---------------------------+
|  protocol.h/.cpp   messages, encoding/decoding (no dependencies)
|  jitter_buffer.h   queue for one speaker's audio packets
+-------------------------------------------------------------+
          ^                                   ^
          |                                   |
+------ server/ ---------+        +--------- client/ ---------------------------+
| config.*  arguments,   |        | core (library dormick_client_core):         |
|           channels.txt |        |   connection.*    IXWebSocket wrapper       |
| server.*  Crow: HTTP + |        |   client_state.*  ClientCore: state + logic |
|           WebSocket,   |        |   opus_codec.*    Opus encoder/decoder      |
|           channels,    |        |   voice_mixer.*   jitter buffer + mixing    |
|           forwarding   |        | GUI (program dormick):                      |
| main.cpp               |        |   audio_engine.*  PortAudio, VAD, sending   |
+------------------------+        |   gui.*           Dear ImGui window, themes |
                                  |   settings.*      settings.txt              |
                                  |   main.cpp        GLFW + OpenGL             |
                                  +---------------------------------------------+
                                       ^                       ^
                              tools/dormick_bot          tests/test_*
                              (uses the core)            (use the core and the server)
```

The client core deliberately has neither a GUI nor a sound card. That is why
the tests and `dormick_bot` can use it, and why the integration tests test
**the same code** the real client uses, not a copy.

## Server

### One port, three paths

`Server` (in `server/server.cpp`) uses Crow. On one port (default 3000):

| Path | What |
|---|---|
| `GET /` | the web app (`web/index.html`, built into the server; `--web` can replace it) |
| `GET /<file>` | other files from the web folder (only letters, digits, `.`, `-`, `_`) |
| `GET /health` | JSON status: `{"status":"ok","users":3,"channels":5,"protocol":2}` |
| `GET /ws` + Upgrade | WebSocket for clients |

That is why one address, for example `dormick.example.com`, works both in a
browser and in the desktop client. The web app ([web.md](web.md)) uses the
same `/ws` and the same protocol, so the server does not know or care whether a
user is in a browser or in the desktop app.

### State and locking

All server state is in `Server::Impl`:

- `users`: a map `connection -> User` (ID, name, channel, flags, rate limit
  counters),
- `channels`: a map `channel ID -> Channel` (configuration + list of
  connections in the channel).

Crow handles messages on several threads at once (one `io_context` thread per
CPU core). That is why **the whole state is protected by one mutex**. It is the
simplest correct solution: each message is handled to the end while holding
the mutex, so there is never a half-changed state. Handling one message takes
microseconds, so one mutex is not a bottleneck for dozens of users.

The first version of the server (`legacy/`) changed a `std::map` from several
threads without locking, which is a race condition and sooner or later crashes
the program. ThreadSanitizer reports no problems in the new version (see
`docs/testing.md`).

### Sending while holding the mutex

`send_binary` in Crow does not send right away. It puts the message into the
connection thread's queue (`asio::post`) and returns. So it is safe to send
from message handling while holding the mutex: nobody waits for the network.

### Closing a connection: the "janitor" thread

When the server rejects a client (for example, the name is taken), it must
first send an `Error` and then close the connection. Crow's `close()` uses
`asio::dispatch`, which runs **immediately** on that connection's thread,
while `send_binary` uses `post`, which runs **later**. The result: the "close"
went out before the error message, and the client never learned why it was
kicked out.

The fix: message handling only records that the connection should be closed
(`requestClose`). A separate thread (`janitorLoop`) then closes it. From
another thread `dispatch` works like `post`, so everything is sent in order:
first the error, then the close.

The connection pointer is safe because the janitor only uses it while holding
the mutex, and Crow deletes a connection only after calling our `onClose`,
which waits for the same mutex.

### Ping of every user

The same janitor thread wakes up every 250 ms. Besides closing connections and
checking for idle ones, every 3 seconds (`pingBroadcastMs`) it builds a `Pings`
message with the ping of all logged-in users and sends it to everyone. The
server does not measure each user's ping itself: the client measures it with
`Ping`/`Pong` messages and reports it in its next `Ping` (the `lastRttMs`
field), and the server only stores it in `User::pingMs`.

### Shutdown

Crow catches `SIGINT` (Ctrl+C) and `SIGTERM` (`systemctl stop`) itself.
`Server::stop()` first closes all connections cleanly (clients get "server
shutting down"), waits for them to close, then stops Crow.

### Patches for Crow

After downloading Crow, `cmake/Dependencies.cmake` applies three small
changes:

1. **TCP_NODELAY** on every accepted connection. Without it TCP holds small
   packets (voice) for up to 40 ms.
2. **Memory leak**: when a client sends a frame larger than allowed, Crow
   closes the connection but never deletes the connection object. Each such
   attempt would leave about 4.5 KB in server memory.
3. **Race on shutdown**: the `shutting_down_` flag is written by the thread
   that stops the server and read by the thread that accepts connections. It
   was a plain `bool`, now it is `std::atomic<bool>`.

If Crow is updated and the code changes, CMake stops with a clear message
instead of silently skipping the patch.

## Client

### Threads

| Thread | What it does |
|---|---|
| Main (GUI) | GLFW events, drawing ImGui 30 times per second, `ClientCore::tick()` (ping) |
| IXWebSocket | receives messages from the network, calls `ClientCore::handleMessage` |
| PortAudio input | collects microphone samples into frames of 960 |
| PortAudio output | `VoiceMixer::mix` |
| Audio sender | VAD, Opus encoding, `ClientCore::sendAudio` |

### How threads share data

- `ClientCore` keeps the state (`Snapshot`) under a mutex. Every frame the GUI
  takes a **copy** (`snapshot()`) and draws from it, so it does not hold the
  mutex while drawing. The chat is copied only when the version number changes
  (`chatVersion()`).
- Audio packets bypass the state: the network thread hands them directly to
  the mixer (`onAudio` -> `VoiceMixer::push`), so the GUI cannot slow down the
  audio.
- `VoiceMixer` has its own mutex, held by the network thread (briefly, to add
  a packet) and by the output callback (to decode and mix).
- Settings the GUI changes while audio runs (microphone muted, threshold,
  gain) are `std::atomic`.

### Look

The whole interface is in `client/gui.cpp`. It looks like the classic voice
chat programs of the 2000s, but in light red colors. From top to bottom: menu
(`drawMenuBar`), toolbar with icons (`drawToolbar`), on the left the tree of
channels and users (`drawTree`), on the right a panel with details about
whatever is selected in the tree (`drawInfo`), below that the log with the
chat (`drawLog`), and at the very bottom the status bar (`drawStatusBar`).

- The colors are in the `Palette` struct (light red and dark theme,
  `lightPalette()` and `darkPalette()`), and `applyTheme()` copies them into
  the ImGui style: no rounded corners, thin borders.
- The 3D effect (raised buttons, sunken panels) is drawn by `bevel()` with two
  lines: a light one at the top-left and a dark one at the bottom-right, or the
  other way around.
- The icons come from the Font Awesome font. The font is embedded in the
  program, and each icon is plain UTF-8 text from `client/icons.h` (for
  example `ICON_MIC`), so it can go into any text or button.
- Tree rows are drawn by hand with `ImDrawList` (`drawTreeRow`: tree lines,
  icon, name, mute/deafen icons, ping on the right), with an invisible button
  (`InvisibleButton`) under them that receives clicks, double-clicks and hover.
- What is selected is kept in `sel_` (server, channel or user) and `selId_`.
  If the selected channel or user disappears, the selection goes back to the
  server.

### Why ImGui

Dear ImGui is an "immediate mode" library: there are no objects for buttons
and windows, instead every frame calls functions that draw
(`if (ImGui::Button("Connect")) ...`). For a small program with a few screens
this is the shortest code, it works the same on all three systems (through
GLFW and OpenGL), and with a little drawing through `ImDrawList` it can look
however we want: here, like an old desktop program with a tree and 3D borders.

## Why this design, in short

| Decision | Reason | Cost |
|---|---|---|
| WebSocket instead of UDP | the only thing that passes the free Cloudflare Tunnel; messages have boundaries | TCP head-of-line blocking on packet loss |
| The server does not decode audio | simple and fast server | each listener receives N-1 streams (no mixing on the server) |
| The whole state in every `State` message | cannot drift, simple | a few hundred bytes per change |
| One mutex on the server | easy to show it is correct | would not scale to thousands of users |
| VAD in the client | silence is never sent | the threshold has to be tuned per microphone |
| Binary format instead of JSON | small audio packets, educational | harder to read while debugging (that is why `dormick_bot` exists) |
