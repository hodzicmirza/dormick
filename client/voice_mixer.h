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

// Takes Opus packets from several speakers and makes one output sound from them.
//
//   network thread:  push(sender, seq, opus)  -> that speaker's jitter buffer
//   audio thread:    mix(out, sample_count)   -> decode + sum + clamp
//
// Each speaker has its own jitter buffer and its own Opus decoder (a decoder
// keeps state between packets, so it must not be shared between speakers).
class VoiceMixer {
 public:
  explicit VoiceMixer(std::size_t jitterTarget = 3);

  void push(uint16_t sender, uint16_t seq, std::string opus);
  // Writes "frames" samples (any number) into out.
  void mix(float* out, std::size_t frames);

  // Remove speakers who are no longer in my channel.
  void keepOnly(const std::vector<uint16_t>& senders);
  void clear();

  // Who spoke in the last ~300 ms (for the indicator in the GUI).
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
    std::size_t pcmPos = 960;  // 960 = no decoded audio waiting
    int lostInRow = 0;
    std::chrono::steady_clock::time_point lastVoice{};
  };

  std::size_t jitterTarget_;
  mutable std::mutex mtx_;
  std::map<uint16_t, std::unique_ptr<Speaker>> speakers_;
  std::atomic<float> volume_{1.0f};
};

// Loudness of a frame in decibels (0 dB = maximum, silence around -90 dB).
float levelDb(const float* pcm, std::size_t n);

}  // namespace dormick
