// dormick_bot: konzolni klijent za provjeru servera, bez GUI-ja i zvucne kartice.
//
//   dormick_bot --server dormick.primjer.com --ime Bot --kanal 1 --ton --poruka "zdravo"
//
// Spoji se, udje u kanal, posalje poruku i (sa --ton) "prica" tako sto
// salje ton od 440 Hz kodiran Opusom: 2 sekunde ton, 2 sekunde tisina.
// Ispisuje sve sto dobije od servera i statistiku primljenog zvuka.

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
  std::cout << "Upotreba: dormick_bot [opcije]\n\n"
               "  --server ADRESA   adresa servera (default localhost:3000)\n"
               "  --ime IME         korisnicko ime (default Bot)\n"
               "  --kanal N         udji u kanal N\n"
               "  --lozinka L       lozinka kanala\n"
               "  --ton             salji ton (2 s ton, 2 s tisina)\n"
               "  --poruka TEKST    posalji chat poruku nakon ulaska u kanal\n"
               "  --trajanje S      radi S sekundi pa izadji (default: do Ctrl+C)\n";
}
}  // namespace

int main(int argc, char** argv) {
  std::string server = "localhost:3000", name = "Bot", password, message;
  int channel = 0, duration = 0;
  bool tone = false;

  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--server") server = next();
    else if (a == "--ime") name = next();
    else if (a == "--kanal") channel = std::atoi(next().c_str());
    else if (a == "--lozinka") password = next();
    else if (a == "--ton") tone = true;
    else if (a == "--poruka") message = next();
    else if (a == "--trajanje") duration = std::atoi(next().c_str());
    else { usage(); return a == "--pomoc" ? 0 : 2; }
  }

  std::signal(SIGINT, onSignal);
  initNetworking();

  ClientCore core;
  std::atomic<uint64_t> audioIn{0};
  core.onAudio = [&](const proto::AudioOut&) { audioIn++; };

  std::cout << "Spajam se na " << normalizeServerUrl(server) << " kao " << name << std::endl;
  core.connect(server, name);

  auto start = std::chrono::steady_clock::now();
  while (!gStop && core.state() != ConnState::Connected) {
    if (core.state() == ConnState::Disconnected) {
      std::cerr << "Neuspjesno: " << core.snapshot().lastError << std::endl;
      return 1;
    }
    if (std::chrono::steady_clock::now() - start > std::chrono::seconds(15)) {
      std::cerr << "Isteklo vrijeme za spajanje" << std::endl;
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
      std::cerr << "Veza prekinuta: " << core.snapshot().lastError << std::endl;
      break;
    }

    // Ispisi nove linije chata/obavijesti.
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

    // Ton: 2 sekunde (100 okvira) zvuk, 2 sekunde tisina.
    if (tone && core.channel() != 0) {
      frameNo++;
      if ((frameNo / 100) % 2 == 0) {
        for (int i = 0; i < proto::kFrameSamples; i++) {
          double t = double(frameNo * proto::kFrameSamples + i) / proto::kSampleRate;
          pcm[i] = 0.3f * static_cast<float>(std::sin(2 * 3.14159265358979 * 440.0 * t));
        }
        std::string pkt;
        if (enc.encode(pcm.data(), pkt) && core.sendAudio(seq, pkt)) seq++;
      }
    }

    auto now = std::chrono::steady_clock::now();
    if (now - lastStats > std::chrono::seconds(5)) {
      lastStats = now;
      auto s = core.snapshot();
      std::cout << "    [stanje] kanal " << s.channel << ", ping " << s.pingMs << " ms, poslano " << seq
                << " paketa, primljeno " << audioIn.load() << " paketa" << std::endl;
    }
    if (duration > 0 && now - start > std::chrono::seconds(duration)) break;
  }

  core.disconnect();
  shutdownNetworking();
  return 0;
}
