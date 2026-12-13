#include "opus_codec.h"

#include <opus.h>

#include <cstring>

#include "protocol.h"

namespace dormick {

OpusEnc::OpusEnc(int bitrate) {
  int err = 0;
  enc_ = opus_encoder_create(proto::kSampleRate, 1, OPUS_APPLICATION_VOIP, &err);
  if (err != OPUS_OK) {
    enc_ = nullptr;
    return;
  }
  setBitrate(bitrate);
  opus_encoder_ctl(enc_, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
  opus_encoder_ctl(enc_, OPUS_SET_COMPLEXITY(8));
}

OpusEnc::~OpusEnc() {
  if (enc_) opus_encoder_destroy(enc_);
}

void OpusEnc::setBitrate(int bitrate) {
  if (enc_) opus_encoder_ctl(enc_, OPUS_SET_BITRATE(bitrate));
}

bool OpusEnc::encode(const float* pcm, std::string& out) {
  if (!enc_) return false;
  unsigned char buf[proto::kMaxOpusFrame];
  int n = opus_encode_float(enc_, pcm, proto::kFrameSamples, buf, sizeof(buf));
  if (n <= 0) return false;
  out.assign(reinterpret_cast<const char*>(buf), static_cast<std::size_t>(n));
  return true;
}

OpusDec::OpusDec() {
  int err = 0;
  dec_ = opus_decoder_create(proto::kSampleRate, 1, &err);
  if (err != OPUS_OK) dec_ = nullptr;
}

OpusDec::~OpusDec() {
  if (dec_) opus_decoder_destroy(dec_);
}

bool OpusDec::decode(const std::string& packet, float* out) {
  if (!dec_ || packet.empty()) return false;
  int n = opus_decode_float(dec_, reinterpret_cast<const unsigned char*>(packet.data()),
                            static_cast<opus_int32>(packet.size()), out, proto::kFrameSamples, 0);
  if (n != proto::kFrameSamples) {
    std::memset(out, 0, sizeof(float) * proto::kFrameSamples);
    return false;
  }
  return true;
}

void OpusDec::decodeLost(float* out) {
  if (!dec_ || opus_decode_float(dec_, nullptr, 0, out, proto::kFrameSamples, 0) != proto::kFrameSamples) {
    std::memset(out, 0, sizeof(float) * proto::kFrameSamples);
  }
}

}  // namespace dormick
