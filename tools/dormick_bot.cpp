// dormick_bot: console client for checking a server, without a GUI or a sound card.
//
//   dormick_bot --server dormick.example.com --name Bot --channel 1 --tone --message "hello"
//
// It connects, joins a channel, sends a message and (with --tone) "speaks" by
// sending a 440 Hz tone encoded with Opus: 2 seconds of tone, 2 seconds of silence.
// It prints everything it gets from the server and statistics of the received audio.

#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "client_state.h"
#include "opus_codec.h"
#include "protocol.h"

using namespace dormick;

namespace {
std::atomic<bool> gStop{false};
void onSignal(int) { gStop = true; }

void usage() {
  std::cout << "Usage: dormick_bot [options]\n\n"
               "  --server ADDRESS  server address (default localhost:3000)\n"
               "  --name NAME       user name (default Bot)\n"
               "  --channel N       join channel N\n"
               "  --password P      channel password\n"
               "  --tone            send a tone (2 s tone, 2 s silence)\n"
               "  --level DB        how loud the tone is, e.g. -30 (default -10)\n"
               "  --message TEXT    send a chat message after joining\n"
               "  --duration S      run for S seconds, then quit (default: until Ctrl+C)\n";
}
}  // namespace

int main(int argc, char** argv) {
  std::string server = "localhost:3000", name = "Bot", password, message;
  int channel = 0, duration = 0;
  bool tone = false;
  float toneAmp = 0.3f;

  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--server") server = next();
    else if (a == "--name") name = next();
    else if (a == "--channel") channel = std::atoi(next().c_str());
    else if (a == "--password") password = next();
    else if (a == "--tone") tone = true;
    else if (a == "--level") toneAmp = std::pow(10.0f, std::strtof(next().c_str(), nullptr) / 20.0f);
    else if (a == "--message") message = next();
    else if (a == "--duration") duration = std::atoi(next().c_str());
    else { usage(); return a == "--help" ? 0 : 2; }
  }

  std::signal(SIGINT, onSignal);
  initNetworking();

  ClientCore core;
  std::atomic<uint64_t> audioIn{0};
  core.onAudio = [&](const proto::AudioOut&) { audioIn++; };

  std::cout << "Connecting to " << normalizeServerUrl(server) << " as " << name << std::endl;
  core.connect(server, name);

  auto start = std::chrono::steady_clock::now();
  while (!gStop && core.state() != ConnState::Connected) {
    if (core.state() == ConnState::Disconnected) {
      std::cerr << "Failed: " << core.snapshot().lastError << std::endl;
      return 1;
    }
    if (std::chrono::steady_clock::now() - start > std::chrono::seconds(15)) {
      std::cerr << "Timed out while connecting" << std::endl;
      return 1;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  if (channel > 0) core.join(static_cast<uint8_t>(channel), password);

  OpusEnc enc;
  std::vector<float> pcm(proto::kFrameSamples);
  uint16_t seq = 0;
  long frameNo = 0;
  bool messageSent = message.empty();
  uint64_t printedLines = 0;
  auto next = std::chrono::steady_clock::now();
  auto lastStats = next;

  while (!gStop) {
    next += std::chrono::milliseconds(20);
    std::this_thread::sleep_until(next);
    core.tick();

    if (core.state() == ConnState::Disconnected) {
      std::cerr << "Connection lost: " << core.snapshot().lastError << std::endl;
      break;
    }

    // Print new chat/notice lines.
    auto lines = core.chatLines();
    for (uint64_t i = printedLines; i < lines.size(); i++) {
      const auto& l = lines[i];
      if (l.kind == ChatLine::Kind::User) {
        std::cout << "[" << l.time << "] <" << l.who << "> " << l.text << std::endl;
      } else {
        std::cout << "[" << l.time << "] *** " << l.text << std::endl;
      }
    }
    printedLines = lines.size();

    if (!messageSent && core.channel() != 0) {
      core.sendChat(message);
      messageSent = true;
    }

    // Tone: 2 seconds (100 frames) of sound, 2 seconds of silence.
    if (tone && core.channel() != 0) {
      frameNo++;
      if ((frameNo / 100) % 2 == 0) {
        for (int i = 0; i < proto::kFrameSamples; i++) {
          double t = double(frameNo * proto::kFrameSamples + i) / proto::kSampleRate;
          pcm[i] = toneAmp * static_cast<float>(std::sin(2 * 3.14159265358979 * 440.0 * t));
        }
        std::string pkt;
        if (enc.encode(pcm.data(), pkt) && core.sendAudio(seq, pkt)) seq++;
      }
    }

    auto now = std::chrono::steady_clock::now();
    if (now - lastStats > std::chrono::seconds(5)) {
      lastStats = now;
      auto s = core.snapshot();
      std::cout << "    [status] channel " << s.channel << ", ping " << s.pingMs << " ms, sent " << seq
                << " packets, received " << audioIn.load() << " packets";
      for (const auto& p : s.pings) {
        if (p.first != s.myId) std::cout << ", user " << p.first << ": " << p.second << " ms";
      }
      std::cout << std::endl;
    }
    if (duration > 0 && now - start > std::chrono::seconds(duration)) break;
  }

  core.disconnect();
  shutdownNetworking();
  return 0;
}
