# Testing

## Running

```bash
cmake --build build
cd build && ctest --output-on-failure
```

A single test program with the output of every test:

```bash
./build/test_integration
TEST_FILTER=audio ./build/test_integration     # only tests whose name contains "audio"
```

The tests need no sound card and no screen, so they also run on a server and
in GitHub Actions. The test framework is small and written in the project
(`tests/check.h`): `TEST(name)`, `CHECK(cond)`, `CHECK_EQ(a, b)`,
`REQUIRE(cond)`.

## What is tested (85 tests)

### `test_protocol`: the protocol (13)

- Every message "round trip": encoding and then decoding gives the same
  content.
- Numbers really are big-endian (`Ping(0x01020304, 0x0A0B)` gives the bytes
  `01 02 03 04 0A 0B`).
- `Pings` round trip, an empty list, a truncated list, `Ping` without a
  measured ping (`0xFFFF`).
- `State` with several channels, users and the letters č, ć, đ.
- Every possible truncation of a message is rejected.
- Extra bytes at the end are rejected.
- A wrong type and an empty message are rejected.
- **Fuzz**: 20000 random messages through all decoders, with no crash.
- Name and UTF-8 checks (broken characters, "overlong" encodings,
  surrogates).

### `test_jitter`: the jitter buffer (10)

Waiting before playback starts, reordering packets that arrive out of order,
a lost packet (`Lost`), a late packet, a duplicate, `seq` wrapping past 65535,
an overfull buffer, refilling after running empty, resuming after a long
silence without fake losses, skipping a large gap.

### `test_audio`: Opus, the mixer and the leveler (20)

- Opus: 1 second of audio is under 6000 bytes (raw float32 would be 192000).
- An Opus round trip keeps the sound level (a 0.5 sine -> about -9 dB).
- The decoder does not crash on an empty packet or on PLC with no previous
  packet.
- The mixer with one speaker, with uneven sound card buffer sizes (256, 512,
  100, 960, 2000).
- Two loud speakers: the sum is clamped to 1.0 (no crackling).
- A lost packet: its place is not silence (PLC works).
- `keepOnly`, volume 0, silence with no packets.
- **Same loudness**: five people with microphones from -38 to -3 dB speak in one
  channel, through real Opus and the real mixer, and the difference at the
  output must be under 2 dB (it is about 0.03 dB).
- The leveler: a loud voice is turned down within 200 ms, a person who moves
  away is turned up again, noise in pauses is not boosted, the boost has a limit,
  a sudden shout is neither over 1.0 nor distorted, and it can be turned off.
- Turning a server address into a URL (`dormick.example.com` ->
  `wss://.../ws` and so on).

### `test_web.js`: the web app (8)

Runs with Node.js, if it is installed. It cuts the protocol, the leveler and the double-click out of
`web/index.html` and checks a message from `protocol.md`, that five people end
up equally loud **and at the same level as in the desktop app**, noise in
pauses, and a sudden shout. Double-clicks: 80 to 450 ms between the clicks must
work, two slow clicks, two different channels and a third click must not.

### `test_config`: server configuration (3)

A valid channel file, 8 kinds of invalid files (with the line number in the
error message), command line arguments.

### `test_integration`: a real server + real clients (31)

Each test starts a real server on a random free port and connects real
clients (`ClientCore`, the same code as in the GUI) over a real WebSocket.

| Test | Checks |
|---|---|
| `login_and_state` | Welcome, ID, State, lobby |
| `name_taken_ignores_case` | `Mirza` and `mirza`; the client gets the exact reason |
| `client_rejects_invalid_name` | the client does not even send a request |
| `server_rejects_invalid_name` | a raw WebSocket with a too long name |
| `wrong_protocol_version` | `BadVersion` |
| `join_channel_and_chat` | chat reaches everyone in the channel, with the name, and nobody in another channel |
| `chat_without_channel_not_sent` | |
| `audio_goes_only_to_others_in_channel` | the sender ID is written by the server, seq and data unchanged, the sender does not get its own voice |
| `audio_without_channel_not_sent` | |
| `deafened_users_get_no_audio` | the others also see the "deafened" flag |
| `password_channel` | wrong and correct password |
| `full_and_missing_channel` | |
| `switch_channels_and_leave` | the "left the channel" notice, correct counts in State |
| `roster_reports_my_channel` | the mixer gets the correct list of speakers |
| `disconnect_updates_others` | a client disappears, the name is free again |
| `ping_measures_latency` | |
| `command_before_login` | `NotLoggedIn` |
| `garbage_does_not_crash_server` | a text message, a fake State from a client, 10000 bytes, a truncated Hello; the server keeps running |
| `chat_rate_limit` | of 20 fast messages 5 get through, the connection stays |
| `server_full` | `ServerFull` with the exact reason |
| `idle_connection_closed` | a "ghost" without pings is removed; a client that pings stays |
| `port_in_use` | a second server on the same port does not start |
| `ping_of_every_user` | each client gets the other's ping through `Pings`; when someone leaves, their ping disappears too |
| `http_page_and_health` | `/`, `/health`, 404 |
| `security_headers` | CSP, `X-Frame-Options`, `nosniff` and `Permissions-Policy` on the web app |
| `too_many_connections_from_one_address` | the third connection from one address is rejected with a clear reason |
| `cloudflare_header_identifies_clients` | behind the tunnel, clients are told apart by `CF-Connecting-IP` |
| `connection_without_login_closed` | a connection that only pings and never logs in is closed |
| `password_guessing_closes_connection` | after too many wrong channel passwords the connection is closed |
| `many_clients_at_once` | 15 clients send at the same time; each gets exactly 14 × 40 packets |
| `full_audio_path_through_server` | tone -> Opus -> server -> jitter buffer -> decoder -> mixer; the level at the end is about -9 dB |

## Sanitizers

Sanitizers are compiler tools that catch, at run time, errors that would
otherwise go unnoticed.

```bash
# AddressSanitizer + UndefinedBehaviorSanitizer: memory and undefined behavior
cmake -S . -B build-asan -G Ninja -DDORMICK_BUILD_CLIENT=OFF -DCMAKE_BUILD_TYPE=Debug \
      -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" \
      -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-asan && (cd build-asan && ctest --output-on-failure)

# ThreadSanitizer: race conditions between threads
cmake -S . -B build-tsan -G Ninja -DDORMICK_BUILD_CLIENT=OFF -DCMAKE_BUILD_TYPE=Debug \
      -DCMAKE_CXX_FLAGS="-fsanitize=thread -g" -DCMAKE_C_FLAGS="-fsanitize=thread" \
      -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread"
cmake --build build-tsan && ./build-tsan/test_integration
```

Current state: all tests pass under ASan + UBSan with no errors or memory
leaks, and ThreadSanitizer reports no problems.

## `dormick_bot`: manual check

A console client with no GUI and no sound card. It connects, joins a channel,
sends a message and, with `--tone`, "speaks" with a 440 Hz tone (2 s tone, 2 s
silence). It prints the chat and, every 5 s, its own ping, the ping of the
others and the number of packets sent and received.

```bash
./build/dormick_bot --server dormick.example.com --name Bot --channel 1 --tone --message "test"
```

Useful for:

- checking that the server and the tunnel work, from any computer,
- testing the GUI with several "users" on one computer (start a few bots,
  then the client),
- listening: join the same channel with the client and you should hear the
  tone.

## What testing found

During development the tests and sanitizers found these real bugs. All of
them are fixed.

1. **The error message did not reach the client.** When the server rejected
   a name, the client said "connection lost" instead of "name taken". Cause:
   Crow's `close()` runs immediately (`asio::dispatch`), and `send_binary()`
   later (`asio::post`), so the "close" went out before the message. Fix:
   closing from a separate thread (see `docs/architecture.md`).
2. **A 45 ms ping on the same computer.** Crow does not turn on
   `TCP_NODELAY`, so Nagle's algorithm held small packets until an
   acknowledgment arrived (TCP delayed ACK, up to 40 ms). For voice that is
   pure delay. After the patch: 0 ms.
3. **A memory leak in Crow.** AddressSanitizer: when a client sends a frame
   larger than allowed, Crow never deletes the connection object (~4.5 KB per
   attempt). An attacker could slowly eat the server's memory. Fixed with a
   patch in `cmake/Dependencies.cmake`.
4. **"Ghosts" in channels.** A client that lost the internet without closing
   cleanly would stay in the channel until TCP gave up (hours). A 30 s
   timeout without any message was added.
5. **A race in Crow on shutdown.** ThreadSanitizer (not every time, it depends
   on timing): `stop()` writes the `shutting_down_` flag while the thread that
   accepts new connections reads it. The flag was a plain `bool`; the patch in
   `cmake/Dependencies.cmake` turns it into `std::atomic<bool>`. That is why it
   is useful to run the ThreadSanitizer test several times in a row.
6. **A bug in a test** (not in the program): a pointer into a temporary copy
   of the state; found by AddressSanitizer.
7. **Upper and lower case in the address.** `WSS://...` was not recognized as
   a scheme.

## Checking the interface

The interface has no automated tests; it was checked by hand with a local
server and several bots in the same channel (one "speaks" with a tone, the
others send messages): joining a channel by double-clicking in the tree, the
info panel for the server, a channel and a user, the green light while
someone speaks, the ping next to each name, mute and deafen (the button stays
pressed, the icons turn red, and the others see the same icons), the password
window, settings, menus, both themes and the letters č ć š đ ž.

To avoid moving the mouse on the real desktop, the client can run in a
separate X server (Xephyr) and be driven with `xdotool`:

```bash
Xephyr :7 -screen 1100x700 &
DISPLAY=:7 ./build/dormick &
DISPLAY=:7 xdotool mousemove 589 420 click 1     # the "Connect" button
DISPLAY=:7 import -window root shot.png          # screenshot (ImageMagick)
```

## Bugs from the first version (`legacy/`) that the new version does not have

| First version | Consequence | Now |
|---|---|---|
| One `recv()` = one message on TCP | joined or split packets, audio read as a command | WebSocket keeps message boundaries |
| Raw float32 audio | 1.4 Mbit/s per speaker | Opus, ~32 kbit/s, only while speaking |
| The server does not say who is speaking | two voices mixed into one queue and cut each other | `AudioOut` carries the ID, each speaker has its own buffer and decoder |
| `std::map` from several threads without a mutex | server crash | one mutex, checked with ThreadSanitizer |
| `send()` on a closed socket | SIGPIPE kills the whole server | Crow/Asio handle it |
| The "joined" notice is the byte `0x03` = `CMD_LEAVE_CHANNEL` | the client misreads messages | separate types for each direction |
| A loop `i <= min(...)` | reading past the end of an array | mixer tested with uneven sizes |
| IP address only | cannot connect to a domain | any address, `wss://` |
