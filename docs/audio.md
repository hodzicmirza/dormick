# Audio: from the microphone to the speakers

This document follows one piece of voice through the whole system and
explains why each step is done the way it is. The code is in
`client/audio_engine.*`, `client/opus_codec.*`, `client/voice_mixer.*`,
`client/voice_leveler.*` and
`common/jitter_buffer.h`.

```
MICROPHONE                                                         SPEAKERS
   |                                                                   ^
   v                                                                   |
[PortAudio input callback]                           [PortAudio output callback]
   | collects samples up to 960 (20 ms)                                |
   v                                                                   |
[frame queue] --> [sender thread]                            [VoiceMixer.mix]
                   | gain, clamp to -1..1                       | for each speaker:
                   | VAD: is anyone speaking?                   |   jitter buffer -> Opus decoder -> leveler
                   | Opus encoder (~80 bytes)                   | sum, volume, clamp to -1..1
                   v                                            ^
             Audio(seq, opus) --> SERVER --> AudioOut(id, seq, opus) --> VoiceMixer.push
```

## 1. Format: 48 kHz, mono, 20 ms

| Parameter | Value | Why |
|---|---|---|
| Sample rate | 48000 Hz | Opus's native rate, every sound card supports it |
| Channels | 1 (mono) | voice does not need stereo, and stereo costs twice as much |
| Frame size | 960 samples = 20 ms | the VoIP standard: small enough for low latency, large enough that packet headers do not eat the bandwidth |
| Sample format | `float`, -1.0 to 1.0 | PortAudio and Opus support it directly |

## 2. Recording (PortAudio input callback)

PortAudio calls `AudioEngine::inputCallback` from a separate "real-time"
thread of the sound card, each time with as many samples as the card wants
(for example 256 or 441, not necessarily 960). That thread **must not wait**:
if it is late, you hear crackling.

So the callback does only one simple thing: it appends the samples to a
buffer and, once it has 960, moves that frame into a queue and wakes the
sender thread. Encoding and sending over the network never happen in the
callback.

If the queue grows past 25 frames (half a second), for example because the
network stalls, the oldest frames are dropped. It is better to lose half a
second of old audio than to let the delay grow without end.

## 3. VAD: only speech is sent

The sender thread (`AudioEngine::senderLoop`) computes the loudness of every
frame in decibels:

```
RMS = sqrt( (x1^2 + x2^2 + ... + x960^2) / 960 )
dB  = 20 * log10(RMS)
```

Silence is around -90 dB, normal speech into a microphone around -30 to
-15 dB, and the maximum is 0 dB.

- If the frame is louder than the threshold (default **-45 dB**, can be
  changed in the settings), the frame is sent and a "hang" counter is set to
  20 frames.
- If it is quieter but the hang has not run out yet, the frame is still sent.
  This way the ends of words and short pauses between words (400 ms) are not
  cut off.
- Otherwise the frame is not sent at all.

Because of this the server and the network only work while someone is
speaking. In a channel of 10 people, usually one or two are speaking.

A frame is also not sent when the microphone is muted (F9) or the user is
deafened (F10). Someone who is not listening should not talk into the void.

## 4. Opus encoder

`OpusEnc` uses `OPUS_APPLICATION_VOIP` and `OPUS_SIGNAL_VOICE` (the codec is
tuned for speech) at **32 kbit/s** and complexity 8 out of 10. One 20 ms
frame becomes a packet of about 70-90 bytes.

Compared with the first version of the project:

| | First version (`legacy/`) | Dormick |
|---|---|---|
| Format | raw float32, 44.1 kHz | Opus, 48 kHz |
| Data per second | 176400 bytes (1.4 Mbit/s) | ~4000 bytes (32 kbit/s) |
| When it is sent | all the time, even silence | only when someone is speaking |

The test `opus_encoder_makes_small_packets` measures this with real encoding:
one second of a tone is under 6000 bytes.

### Total bandwidth

Each Opus packet comes with headers:

| Part | Bytes |
|---|---|
| Opus data | ~80 |
| Dormick header (type + seq, or + ID) | 3 or 5 |
| WebSocket frame (+ mask from the client) | 2-8 |
| TLS record | ~22 |
| TCP + IP | 40 |
| **Total** | **~150** |

50 packets per second × 150 bytes = **about 7.5 KB/s (60 kbit/s)** per
speaker, in each direction. For every speaker the server sends one copy to
each listener in the channel. In a channel of 10 people, while one is
speaking, the server sends 9 × 60 kbit/s = 540 kbit/s. That is quite
manageable for a home upload.

## 5. Server

The server does not touch the Opus data. It receives `Audio(seq, opus)`,
builds `AudioOut(sender_id, seq, opus)` and sends it to everyone else in the
channel, except those who are deafened. That is why the server uses very
little CPU and runs even on a weak computer.

## 6. Jitter buffer

Packets leave evenly, every 20 ms, but over the internet they arrive
unevenly: sometimes two at once, sometimes none for 50 ms. The sound card on
the other side needs exactly one frame every 20 ms. The jitter buffer
(`common/jitter_buffer.h`) is a small queue between those two worlds.

### Algorithm

State: a map `seq -> packet`, the next expected `seq` (`next`) and a
`buffering` flag.

**When a packet arrives** (`push`):

1. The 16-bit `seq` is turned into a 64-bit number that only grows
   ("unwrapping"), so after 65535 comes 65536, not 0. The difference is
   computed as `int16_t(seq - last)`, which works correctly across the
   boundary.
2. If `seq < next`, the packet is late (its time has passed) and is dropped.
3. A duplicate is ignored.
4. If there are more than 25 packets in the buffer (500 ms), the oldest are
   dropped until 3 are left. This brings the delay back to normal after a
   network stall.

**When the sound card asks for a frame** (`pop`):

1. If `buffering` is on, it waits until **3 packets (60 ms)** have arrived.
   Until then it returns `Empty` (silence).
2. If there is a packet with `seq == next`: return it (`Packet`).
3. If there is not, but later packets exist: that packet was lost. Return
   `Lost`, and the mixer will ask Opus to invent a replacement.
4. If the buffer is empty: the speaker stopped talking (or the network is
   late). Return `Empty` and turn `buffering` back on.

Three packets (60 ms) is a compromise: fewer means less delay but more
dropouts; more means the opposite. Since TCP runs underneath everything,
packets are not lost but delayed, so the jitter buffer mostly absorbs exactly
that delay.

The tests in `tests/test_jitter.cpp` cover: waiting at the start, packets out
of order, lost, late and duplicate packets, wrapping past 65535, an overfull
buffer, refilling and resuming after a long silence.

## 7. PLC: hiding lost packets

When the jitter buffer returns `Lost`, the mixer calls
`opus_decode_float(dec, NULL, ...)`. Opus then uses the previous audio to make
a frame that "sounds like" a continuation, so instead of a gap you hear the
voice stretched slightly. The test `mixer_lost_packet_leaves_no_gap` checks
that the frame in place of a lost packet is not silence.

At most 5 invented frames in a row (100 ms). After that the mixer plays
silence, because inventing for longer sounds robotic.

## 8. Mixer

`VoiceMixer` keeps for each speaker (by the ID from `AudioOut`):

- its own jitter buffer,
- its own Opus decoder (a decoder keeps state between packets, so two
  speakers must not share one),
- its own leveler (see below),
- the rest of the decoded frame that has not been played yet.

The sound card's output callback asks for any number of samples (for example
256). `mix()` takes samples from each speaker's decoded frame; when they run
out, it takes the next packet from the jitter buffer and decodes it. The
samples of all speakers are **added up**, multiplied by the volume and clamped
to -1..1 (when two people speak loudly, the sum can go over 1, and without the
clamp it would crackle).

When someone leaves the channel, the server sends a new `State`, the client
works out who is still in the channel, and `keepOnly()` removes the other
speakers from the mixer.

The mixer also remembers when a real packet was last played from each
speaker. Whoever spoke in the last 300 ms gets a green light in the
interface.

## 9. Same loudness for everyone

People have different microphones: one person is barely heard, another one
shouts. `VoiceLeveler` fixes that on the **listener's** side, separately for
every speaker, right after the Opus decoder. For each 20 ms frame:

1. Measure the loudness in dB. Under **-55 dB** it is noise, not a voice: the
   gain stays where it is, so pauses do not turn into loud hiss.
2. Update the estimate of how loud this person speaks. It rises quickly (a loud
   person must not hurt) and falls slowly (about a second), so syllables and
   pauses between words do not make the sound "pump".
3. Wanted gain = **-20 dB** (the target) minus the estimate, between -30 and
   +24 dB. The real gain moves toward it by at most 0.5 dB up or 4 dB down per
   frame.
4. If the peak of the frame would still go over -2 dB, for example when a quiet
   person suddenly shouts, the gain drops right away.
5. Apply the gain. A change is spread over 5 ms so it is not heard as a click,
   and whatever is still too high is rounded off instead of cut.

Measured with five synthetic voices through real Opus (EBU R128):

| Voice | Microphone | Before | After |
|---|---|---|---|
| 1 | -24 dB | -45.1 LUFS | -23.7 LUFS |
| 2 | -8 dB | -36.5 LUFS | -23.2 LUFS |
| 3 | -16 dB | -36.2 LUFS | -23.5 LUFS |
| 4 | 0 dB | -22.0 LUFS | -22.7 LUFS |
| 5 | +8 dB | -8.9 LUFS | -21.6 LUFS |

The difference between the loudest and the quietest person went from 36 to
about 2 LU, which is hardly noticeable. Nothing changes in the protocol or on
the server, and everyone can turn it off for themselves. The web app has the
same code in JavaScript.

## 10. Total latency

| Part | Roughly |
|---|---|
| Sound card buffer (input) | 5-20 ms |
| Collecting a frame | 20 ms |
| Encoding | < 1 ms |
| Network: client -> Cloudflare -> server -> Cloudflare -> client | 20-80 ms |
| Jitter buffer | 60 ms |
| Sound card buffer (output) | 5-20 ms |
| **Total** | **about 110-200 ms** |

For a conversation, anything under 200 ms is acceptable. Discord is in a
similar range.

`TCP_NODELAY` matters here: without it TCP (Nagle's algorithm) would hold
small packets for up to 40 ms. Before the patch the ping on localhost was
45 ms, after it 0 ms (see `docs/testing.md`).

## 11. Statistics

In the client, *Help -> Voice statistics* shows for each speaker: how much the
leveler turns them up or down, received,
played, lost and late packets, underruns (how many times the buffer ran empty
in the middle of speech) and the current buffer size. Many underruns mean an
unstable network.
