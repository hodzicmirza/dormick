#pragma once

#include <string>

struct OpusEncoder;
struct OpusDecoder;

namespace dormick {

// Opus koder: 48 kHz, mono, okviri od 960 uzoraka (20 ms).
class OpusEnc {
 public:
  explicit OpusEnc(int bitrate = 32000);
  ~OpusEnc();
  OpusEnc(const OpusEnc&) = delete;
  OpusEnc& operator=(const OpusEnc&) = delete;

  bool ok() const { return enc_ != nullptr; }
  // pcm mora imati tacno 960 uzoraka u opsegu -1..1.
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
  // Upisuje 960 uzoraka u out. Vraca false ako paket nije ispravan.
  bool decode(const std::string& packet, float* out);
  // Paket je izgubljen: Opus "izmisli" zvuk koji lici na prethodni (PLC).
  void decodeLost(float* out);

 private:
  OpusDecoder* dec_ = nullptr;
};

}  // namespace dormick
