#pragma once

#include <string>

struct OpusEncoder;
struct OpusDecoder;

namespace dormick {

// Opus encoder: 48 kHz, mono, frames of 960 samples (20 ms).
class OpusEnc {
 public:
  explicit OpusEnc(int bitrate = 32000);
  ~OpusEnc();
  OpusEnc(const OpusEnc&) = delete;
  OpusEnc& operator=(const OpusEnc&) = delete;

  bool ok() const { return enc_ != nullptr; }
  // pcm must have exactly 960 samples in the range -1..1.
  bool encode(const float* pcm, std::string& out);
  void setBitrate(int bitrate);

 private:
  OpusEncoder* enc_ = nullptr;
};

class OpusDec {
 public:
  OpusDec();
  ~OpusDec();
  OpusDec(const OpusDec&) = delete;
  OpusDec& operator=(const OpusDec&) = delete;

  bool ok() const { return dec_ != nullptr; }
  // Writes 960 samples into out. Returns false if the packet is not valid.
  bool decode(const std::string& packet, float* out);
  // The packet was lost: Opus "invents" audio that sounds like the previous one (PLC).
  void decodeLost(float* out);

 private:
  OpusDecoder* dec_ = nullptr;
};

}  // namespace dormick
