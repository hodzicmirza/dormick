# Dormick protocol (version 2)

This document describes every message the client and the server exchange,
byte by byte. The implementation is in `common/protocol.h` and
`common/protocol.cpp`, and the tests are in `tests/test_protocol.cpp`.

## 1. Transport: why WebSocket

The protocol runs over **WebSocket** (RFC 6455), encrypted in production
(`wss://`).

Reasons:

1. **Cloudflare Tunnel.** The free tunnel passes HTTP, HTTPS and WebSocket.
   Plain TCP only works if every client runs `cloudflared access tcp`, and UDP
   does not work at all. Since the ISP blocks port forwarding, the tunnel is
   the only way to the server, and WebSocket is the only practical protocol
   through it.
2. **Message boundaries.** TCP is a continuous stream of bytes. If the sender
   sends two messages, the receiver may get them joined or split in half. The
   first version of the project (`legacy/`) read audio bytes as commands because
   of this. WebSocket splits the stream into messages, so one `send` always
   arrives as exactly one message.
3. **TLS with no extra work.** Cloudflare does the encryption on its side and
   IXWebSocket on the client side.
4. **The same port and domain for the web and the desktop app.** An HTTP
   request for `/` gets the web page, and a WebSocket request for `/ws` becomes
   the voice connection.

The cost: WebSocket runs over TCP. If one packet is lost, TCP holds back every
packet behind it until the lost one arrives again (head-of-line blocking). For
a small group on a normal connection this is barely noticeable. Details are in
`docs/audio.md`.

### Transport rules

- Address: `wss://<domain>/ws` (or `ws://<ip>:<port>/ws` on a local network).
- Every Dormick message is **one binary WebSocket message** (opcode 0x2). Text
  messages (opcode 0x1) are an error and the server closes the connection.
- The largest allowed message is **4096 bytes**. The server rejects larger
  messages and closes the connection.
- The server has `TCP_NODELAY` turned on, and the client sends a WebSocket
  "ping" frame every 20 s so that Cloudflare does not close an idle connection
  (it does that after about 100 s without traffic).

## 2. General message layout

```
+--------+--------------------------------+
| type   | fields (depend on the type)    |
| 1 byte | 0 or more bytes                |
+--------+--------------------------------+
```

There is no field for the total message length: WebSocket already carries it.

### Data types

| Name | Size | Description |
|---|---|---|
| `u8` | 1 byte | unsigned number 0-255 |
| `u16` | 2 bytes | unsigned number, **big-endian** (high byte first) |
| `u32` | 4 bytes | unsigned number, big-endian |
| `str8` | 1 + n | `u8` length, then n bytes of UTF-8 text (at most 255) |
| `str16` | 2 + n | `u16` length, then n bytes of UTF-8 text |
| `rest` | n | all bytes to the end of the message (used for Opus) |

Big-endian is the convention for network protocols ("network byte order").
The number 1000 (`0x03E8`) as a `u16` is the bytes `03 E8`.

### Reading rules (important for security)

- The decoder **never reads past the end of the message**. If a field says a
  string has 200 bytes and only 10 are left, the message is invalid.
- A message must be consumed **exactly to the end**. Extra bytes are an error
  (except for messages with a `rest` field).
- Invalid message from a client: the server sends `Error(BadPacket)` and
  closes the connection.
- Invalid message from the server: the client silently ignores it.

The test `random_bytes_do_not_crash_decoder` sends 20000 random messages to
every decoder, and `truncated_messages_rejected` checks every possible
truncation.

## 3. Type ranges

| Range | Direction |
|---|---|
| `0x01` - `0x3F` | client -> server |
| `0x80` - `0xBF` | server -> client |

The first byte already shows which direction a message may travel. If a
client sends a type from the server range, the server treats it as an invalid
message.

| Type | Name | Direction | Summary |
|---|---|---|---|
| `0x01` | Hello | C -> S | log in (version + name) |
| `0x02` | Join | C -> S | join a channel |
| `0x03` | Leave | C -> S | leave the channel |
| `0x04` | Audio | C -> S | one Opus frame |
| `0x05` | Chat | C -> S | text message |
| `0x06` | Ping | C -> S | latency measurement |
| `0x07` | Status | C -> S | microphone muted / deafened |
| `0x81` | Welcome | S -> C | login succeeded |
| `0x82` | Error | S -> C | error |
| `0x83` | State | S -> C | all channels and users |
| `0x84` | JoinResult | S -> C | answer to Join |
| `0x85` | AudioOut | S -> C | Opus frame from another user |
| `0x86` | ChatOut | S -> C | chat message |
| `0x87` | Info | S -> C | system notice |
| `0x88` | Pong | S -> C | answer to Ping |
| `0x89` | Pings | S -> C | ping of all users, every 3 s |

## 4. Client -> server messages

### 0x01 Hello

The first message after the connection opens. Before it, the server accepts
only `Ping`.

| Field | Type | Description |
|---|---|---|
| version | `u8` | protocol version, currently `2` |
| name | `str8` | user name |

Name rules: 1-24 bytes of UTF-8, no control characters, no spaces at the start
or end. Names must be unique; the comparison ignores case (`Mirza` and `mirza`
are the same name).

Example, `Hello(2, "Ana")`:

```
01 02 03 41 6E 61
|  |  |  +------- "Ana"
|  |  +---------- name length: 3
|  +------------- version: 2
+---------------- type: Hello
```

Answer: `Welcome`, then `State` to everyone, or `Error` (`BadVersion`,
`BadName`, `NameTaken`, `ServerFull`) and the connection is closed.

### 0x02 Join

| Field | Type | Description |
|---|---|---|
| channelId | `u8` | channel ID (1-255) |
| password | `str8` | password, empty if the channel has none |

Example, `Join(4, "secret")`: `02 04 06 73 65 63 72 65 74`

Answer: `JoinResult`. If it succeeds, everyone gets a new `State`, and the
others in the channel get `Info("X joined the channel")`. If the user was in
another channel, they are taken out of it first.

### 0x03 Leave

No fields. The user goes back to the list of users who are not in a channel.
Message: `03`

### 0x04 Audio

| Field | Type | Description |
|---|---|---|
| seq | `u16` | packet sequence number |
| opus | `rest` | one Opus frame (20 ms), 1-1275 bytes |

Example, `Audio(seq=258, opus=AA BB CC)`: `04 01 02 AA BB CC`

Rules:

- `seq` goes up by 1 with **every packet sent**, and after 65535 it starts
  again at 0. When the user is not speaking, no packets are sent, so `seq`
  does not change either. That is why, after a pause, the receiver does not
  think that hundreds of packets were lost.
- If the user is not in a channel, the server silently drops the packet (no
  error), because the client may have just left while packets were still on
  the way.
- The server allows at most 60 packets per second (with a short burst up to
  100). It silently drops the rest. Normal is 50 packets per second.

### 0x05 Chat

| Field | Type | Description |
|---|---|---|
| text | `str16` | message, UTF-8 |

Example, `Chat("hello")`: `05 00 05 68 65 6C 6C 6F`

The server shortens messages longer than 500 bytes (without cutting a UTF-8
character in half) and ignores empty ones. Rate limit: 5 messages at once,
then 1 per second. Extra messages get `Error(RateLimited)`, but the connection
stays open.

### 0x06 Ping

| Field | Type | Description |
|---|---|---|
| token | `u32` | any number; the server returns it unchanged |
| lastRttMs | `u16` | the ping the client measured last time, in ms; `0xFFFF` = not measured yet |

The client puts the current time in milliseconds into the token. When the
`Pong` arrives, the difference between the current time and the token is the
round trip time (RTT). The client sends a ping every 2 seconds and reports the
previous RTT in each one. The server remembers that value and sends it to the
others in the `Pings` message (values above 60000 ms count as "not
measured").

Why this way, and not have the server measure the ping itself: the server
would have to send its own ping messages and track the answers for every user.
This way the client already measures its own ping for the status bar, and the
server only passes the number on, which is one 2-byte field.

Example, `Ping(1000, 34)`: `06 00 00 03 E8 00 22`

The first ping after logging in, `Ping(1000, none)`: `06 00 00 03 E8 FF FF`

### 0x07 Status

| Field | Type | Description |
|---|---|---|
| flags | `u8` | bit 0 (`0x01`): microphone muted; bit 1 (`0x02`): deafened |

Other bits are ignored. When the flags change, everyone gets a new `State`.
The server **sends no audio** to a deafened user, which saves their bandwidth.

## 5. Server -> client messages

### 0x81 Welcome

| Field | Type | Description |
|---|---|---|
| userId | `u16` | the ID the server gave this user (never 0) |
| serverName | `str8` | server name |

Example, `Welcome(5, "Dormick")`: `81 00 05 07 44 6F 72 6D 69 63 6B`

### 0x82 Error

| Field | Type | Description |
|---|---|---|
| code | `u8` | error code (table below) |
| text | `str16` | description in English, to show to the user (the client shows this text; if it is empty or invalid, it uses its own text for the code) |

| Code | Name | When | Connection closed? |
|---|---|---|---|
| 1 | BadPacket | invalid message | yes |
| 2 | BadVersion | Hello with an unknown version | yes |
| 3 | BadName | invalid name | yes |
| 4 | NameTaken | name already taken | yes |
| 5 | NotLoggedIn | command before Hello | yes |
| 6 | NotInChannel | chat outside a channel | no |
| 7 | RateLimited | too many messages | no |
| 8 | ServerFull | server is full | yes |

Example, `Error(NameTaken, "That name is already taken")`:

```
82 04 00 1A 54 68 61 74 20 6E 61 6D 65 20 69 73 20 61 6C 72 65 61 64 79 20 74 61 6B 65 6E
```

When the server closes a connection, it always sends the `Error` **first**,
and only then the WebSocket "close". This order was not automatic: Crow sent
the "close" before the message (see `docs/testing.md`), so the server closes
connections from a separate thread.

### 0x83 State

The complete server state. It is sent to all logged-in users after every
change: login, logout, joining or leaving a channel, a change of flags.

```
u8   number of channels
  repeat for each channel:
  u8   channelId
  u8   hasPassword (0 or 1)
  u8   maxUsers
  str8 channel name
  u8   number of users in the channel
    repeat for each user:
    u16  userId
    u8   flags
    str8 name
u16  number of users not in a channel
  repeat: u16 userId, u8 flags, str8 name
```

Channel passwords are never sent, only whether a password exists.

Example: channel 1 "General" (max 20) with the user Ana (ID 5), and Bob (ID 6,
microphone muted) not in a channel:

```
83                          type: State
01                          1 channel
  01 00 14                  id 1, no password, max 20
  07 47 65 6E 65 72 61 6C   "General"
  01                        1 user
    00 05 00 03 41 6E 61    id 5, flags 0, "Ana"
00 01                       1 user not in a channel
  00 06 01 03 42 6F 62      id 6, flags 1 (microphone muted), "Bob"
```

From this message the client also learns which channel it is in: it looks for
its own `userId`.

Why the whole state and not only the changes? It is simpler and it cannot
"drift": if the client misses one message, the next one brings it back to the
correct state. For dozens of users the message is a few hundred bytes and is
sent rarely.

### 0x84 JoinResult

| Field | Type | Description |
|---|---|---|
| code | `u8` | 0 Ok, 1 NoSuchChannel, 2 WrongPassword, 3 ChannelFull |
| channelId | `u8` | the channel it refers to |

Example, joining channel 4 succeeded: `84 00 04`

### 0x85 AudioOut

| Field | Type | Description |
|---|---|---|
| sender | `u16` | ID of the user who is speaking (written by the **server**) |
| seq | `u16` | sequence number, unchanged from the sender |
| opus | `rest` | Opus frame, unchanged |

Example: `85 00 05 01 02 AA BB CC`

The server adds the sender ID, so a client cannot fake it. Based on it the
client keeps a separate jitter buffer and Opus decoder for each speaker. The
sender never gets its own audio back.

### 0x86 ChatOut

| Field | Type | Description |
|---|---|---|
| channelId | `u8` | channel |
| sender | `u16` | sender ID |
| senderName | `str8` | sender name |
| text | `str16` | message |

Example: `86 01 00 05 03 41 6E 61 00 05 68 65 6C 6C 6F`

It is sent to everyone in the channel, **including the sender**. The client
shows a message only once it gets it from the server, so a message the server
rejects (for example because of the rate limit) never looks as if it was sent.

### 0x87 Info

| Field | Type | Description |
|---|---|---|
| text | `str16` | notice to show |

Example, `Info("Ana joined the channel")`:
`87 00 16 41 6E 61 20 6A 6F 69 6E 65 64 20 74 68 65 20 63 68 61 6E 6E 65 6C`

### 0x88 Pong

| Field | Type | Description |
|---|---|---|
| token | `u32` | the same number that was in the Ping |

### 0x89 Pings

The server sends it to all logged-in users every 3 seconds.

```
u16  number of users (N)
N x:
  u16  user ID
  u16  ping in ms (0xFFFF = not measured yet)
```

The list always contains all logged-in users, so the client simply replaces
the old list with the new one. A user who left is just no longer in the list.

Example: Ana (ID 5) has 34 ms, Bob (ID 7) has no measured ping yet:

```
89 00 02 00 05 00 22 00 07 FF FF
|  |     |     |     |     +---- Bob: not measured
|  |     |     |     +---------- ID 7
|  |     |     +---------------- Ana: 34 ms
|  |     +---------------------- ID 5
|  +---------------------------- 2 users
+------------------------------- type: Pings
```

The size is 3 + 4 x N bytes: for 64 users that is 259 bytes every 3 seconds,
which is about 0.7 kbit/s per user.

## 6. One session from start to end

```
Client (Ana)                        Server                         Client (Bob, already in channel 1)
     |--- WebSocket opened --------->|
     |--- Hello(2, "Ana") ---------->|
     |<-- Welcome(5, "Dormick") -----|
     |<-- State -------------------- |---- State -------------------------->|
     |--- Join(1, "") -------------->|
     |<-- JoinResult(Ok, 1) ---------|
     |                               |---- Info("Ana joined the channel") ->|
     |<-- State -------------------- |---- State -------------------------->|
     |--- Audio(seq 0, opus) ------->|---- AudioOut(5, seq 0, opus) ------->|
     |--- Audio(seq 1, opus) ------->|---- AudioOut(5, seq 1, opus) ------->|
     |         ...  50 per second while Ana is speaking ...                 |
     |--- Chat("hello") ------------>|---- ChatOut(1, 5, "Ana", "hello") -->|
     |<-- ChatOut(1, 5, "Ana", ...) -|
     |--- Ping(t, 34) -------------->|
     |<-- Pong(t) -------------------|
     |<-- Pings([5: 34, 7: 41]) -----|---- Pings([5: 34, 7: 41]) --------->|
     |--- WebSocket closed --------->|---- State (Ana is gone) ------------>|
```

## 7. Client states

```
Disconnected --connect()--> Connecting --connection open, Hello sent--> LoggingIn
     ^                           |                                        |
     |                   connection error                             Welcome
     |                           v                                        v
     +------------------------ (closed) <----Error / connection lost--- Connected
```

In the `Connected` state the client is either not in a channel (channel 0) or
in some channel.

## 8. Security and limits

| What | How the server reacts |
|---|---|
| Message larger than 4096 bytes | closes the connection (Crow rejects the frame) |
| Text WebSocket message | `Error(BadPacket)`, closes |
| Invalid or truncated message | `Error(BadPacket)`, closes |
| Command before Hello | `Error(NotLoggedIn)`, closes |
| Invalid UTF-8 in chat | `Error(BadPacket)`, closes |
| Too many chat messages | `Error(RateLimited)`, message dropped |
| Too many commands (join, status, ping...) | more than 20 at once, then 5 per second: `Error(RateLimited)` |
| Too many audio packets | the rest silently dropped |
| Too many users | `Error(ServerFull)`, closes (`--max`, default 64) |
| Connection silent for 30 s | closes (`--timeout`); that is why the client sends `Ping` every 2 s |
| No `Hello` within 10 s | closes, even if the connection keeps sending `Ping` |
| More than 5 connections from one address | `Error(ServerFull, "Too many connections from your address")`, closes (`--max-per-ip`) |
| 5 wrong channel passwords | `Error(RateLimited, "Too many wrong passwords")`, closes |

What the protocol does **not** do (on purpose, to stay simple):

- There are no user accounts or user passwords. The name is only a nickname
  while you are connected.
- Audio is not end-to-end encrypted. It is encrypted on the way (TLS to
  Cloudflare, then the tunnel to the server), but the server and Cloudflare
  could technically see the Opus packets.
- Channel passwords are stored as plain text in `channels.txt` on the server.

## 9. How to add a new message

1. Add the type to `enum class Type` in `common/protocol.h` (in the range for
   its direction) and a struct with its fields.
2. Write `encode()` and `decode()` in `common/protocol.cpp` using `Writer` and
   `Reader`. `Reader` checks the bounds by itself.
3. Add a round-trip test to `tests/test_protocol.cpp`.
4. Handle the message on the server (`Server::Impl::onMessage`) or in the
   client (`ClientCore::handleMessage`).
5. If the meaning of an existing message changes, increase `kVersion`. Old
   clients then get a clear `BadVersion` error instead of strange behavior.

A real example is the move from version 1 to 2: `Ping` got the `lastRttMs`
field (the message grew from 5 to 7 bytes), and the new `Pings` message was
added. An old client would send a 5-byte `Ping`, which the new server rejects
as truncated, so `kVersion` was increased and an old client gets `BadVersion`
right away.
