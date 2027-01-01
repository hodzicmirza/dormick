#include "voice_mixer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "protocol.h"

namespace dormick {

namespace {
constexpr int kMaxLostInRow = 5;  // more than 100 ms of gap -> silence instead of PLC
}

VoiceMixer::VoiceMixer(std::size_t jitterTarget) : jitterTarget_(jitterTarget) {}

void VoiceMixer::push(uint16_t sender, uint16_t seq, std::string opus) {
  std::lock_guard<std::mutex> lock(mtx_);
  auto& sp = speakers_[sender];
  if (!sp) sp.reset(new Speaker(jitterTarget_));
  sp->jitter.push(seq, std::move(opus));
}

void VoiceMixer::mix(float* out, std::size_t frames) {
  std::memset(out, 0, sizeof(float) * frames);
  auto now = std::chrono::steady_clock::now();
  bool leveling = leveling_.load();

  std::lock_guard<std::mutex> lock(mtx_);
  for (auto& kv : speakers_) {
    Speaker& sp = *kv.second;
    std::size_t written = 0;
    while (written < frames) {
      if (sp.pcmPos >= proto::kFrameSamples) {
        // We need a new 20 ms frame.
        std::string packet;
        JitterBuffer::Result r = sp.jitter.pop(packet);
        if (r == JitterBuffer::Result::Packet) {
          sp.decoder.decode(packet, sp.pcm);
          sp.lostInRow = 0;
          sp.lastVoice = now;
        } else if (r == JitterBuffer::Result::Lost && sp.lostInRow < kMaxLostInRow) {
          sp.decoder.decodeLost(sp.pcm);
          sp.lostInRow++;
        } else if (r == JitterBuffer::Result::Lost) {
          std::memset(sp.pcm, 0, sizeof(sp.pcm));
        } else {
          sp.outDb = -90.0f;
          break;  // Empty: this speaker is silent right now
        }
        if (leveling) sp.leveler.process(sp.pcm, proto::kFrameSamples);
        sp.outDb = levelDb(sp.pcm, proto::kFrameSamples);
        sp.pcmPos = 0;
      }
      std::size_t n = std::min(frames - written, proto::kFrameSamples - sp.pcmPos);
      for (std::size_t i = 0; i < n; i++) out[written + i] += sp.pcm[sp.pcmPos + i];
      sp.pcmPos += n;
      written += n;
    }
  }

  // Volume + clamp to -1..1 (when two people speak loudly, the sum can go over 1).
  float vol = volume_.load();
  for (std::size_t i = 0; i < frames; i++) {
    float v = out[i] * vol;
    out[i] = v > 1.0f ? 1.0f : (v < -1.0f ? -1.0f : v);
  }
}

void VoiceMixer::keepOnly(const std::vector<uint16_t>& senders) {
  std::lock_guard<std::mutex> lock(mtx_);
  for (auto it = speakers_.begin(); it != speakers_.end();) {
    if (std::find(senders.begin(), senders.end(), it->first) == senders.end()) {
      it = speakers_.erase(it);
    } else {
      ++it;
    }
  }
}

void VoiceMixer::clear() {
  std::lock_guard<std::mutex> lock(mtx_);
  speakers_.clear();
}

std::vector<uint16_t> VoiceMixer::talking() const {
  std::vector<uint16_t> out;
  auto now = std::chrono::steady_clock::now();
  std::lock_guard<std::mutex> lock(mtx_);
  for (const auto& kv : speakers_) {
    if (now - kv.second->lastVoice < std::chrono::milliseconds(300)) out.push_back(kv.first);
  }
  return out;
}

std::vector<VoiceMixer::SpeakerStats> VoiceMixer::stats() const {
  std::vector<SpeakerStats> out;
  std::lock_guard<std::mutex> lock(mtx_);
  bool leveling = leveling_.load();
  for (const auto& kv : speakers_) {
    const Speaker& sp = *kv.second;
    out.push_back({kv.first, sp.jitter.stats(), sp.jitter.size(), leveling ? sp.leveler.gainDb() : 0.0f, sp.outDb});
  }
  return out;
}

float levelDb(const float* pcm, std::size_t n) {
  if (n == 0) return -90.0f;
  double sum = 0;
  for (std::size_t i = 0; i < n; i++) sum += double(pcm[i]) * pcm[i];
  double rms = std::sqrt(sum / n);
  if (rms < 1e-5) return -90.0f;
  return static_cast<float>(20.0 * std::log10(rms));
}

}  // namespace dormick
