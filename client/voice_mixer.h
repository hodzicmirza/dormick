#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "jitter_buffer.h"
#include "opus_codec.h"

namespace dormick {

// Prima Opus pakete od vise govornika i od njih pravi jedan izlazni zvuk.
//
//   mrezna nit:  push(posiljalac, seq, opus)  -> jitter buffer tog govornika
//   zvucna nit:  mix(izlaz, broj_uzoraka)     -> dekodiraj + saberi + ogranici
//
// Svaki govornik ima svoj jitter buffer i svoj Opus dekoder (dekoder pamti
// stanje izmedju paketa, pa se ne smije dijeliti izmedju govornika).
class VoiceMixer {
 public:
  explicit VoiceMixer(std::size_t jitterTarget = 3);

  void push(uint16_t sender, uint16_t seq, std::string opus);
  // Upisuje "frames" uzoraka (bilo koji broj) u out.
  void mix(float* out, std::size_t frames);

  // Izbaci govornike koji vise nisu u mom kanalu.
  void keepOnly(const std::vector<uint16_t>& senders);
  void clear();

  // Ko je pricao u zadnjih ~300 ms (za oznaku u GUI-ju).
  std::vector<uint16_t> talking() const;

  void setVolume(float v) { volume_.store(v); }
  float volume() const { return volume_.load(); }

  struct SpeakerStats {
    uint16_t id;
    JitterBuffer::Stats jitter;
    std::size_t buffered;
  };
  std::vector<SpeakerStats> stats() const;

 private:
  struct Speaker {
    explicit Speaker(std::size_t target) : jitter(target) {}
    JitterBuffer jitter;
    OpusDec decoder;
    float pcm[960] = {};
    std::size_t pcmPos = 960;  // 960 = nema dekodiranog zvuka na cekanju
    int lostInRow = 0;
    std::chrono::steady_clock::time_point lastVoice{};
  };

  std::size_t jitterTarget_;
  mutable std::mutex mtx_;
  std::map<uint16_t, std::unique_ptr<Speaker>> speakers_;
  std::atomic<float> volume_{1.0f};
};

// Glasnoca okvira u decibelima (0 dB = maksimum, tisina oko -90 dB).
float levelDb(const float* pcm, std::size_t n);

}  // namespace dormick
