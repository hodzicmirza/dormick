// Jitter buffer for one speaker.
//
// Packets over the internet do not arrive evenly: sometimes two at once,
// sometimes none for 40 ms. The sound card on the other side needs exactly one
// frame every 20 ms. The jitter buffer is a small queue between those two worlds:
//
//   - before playback starts it waits for "target" packets (e.g. 3 = 60 ms),
//   - it orders packets by sequence number (seq), not by arrival order,
//   - if a packet is missing, it reports "Lost" so Opus can invent a replacement (PLC),
//   - if the queue runs empty, it waits for "target" packets again (buffering).
//
// The class is not thread-safe; its owner (VoiceMixer) guards it with a mutex.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

namespace dormick {

class JitterBuffer {
 public:
  enum class Result {
    Packet,  // the next packet was returned
    Lost,    // the next packet did not arrive, but later packets exist -> PLC
    Empty,   // nothing to play (silence, or still filling the buffer)
  };

  struct Stats {
    uint64_t received = 0;    // packets received
    uint64_t played = 0;      // packets played
    uint64_t lost = 0;        // packets that never arrived
    uint64_t late = 0;        // arrived too late (already counted as "lost")
    uint64_t duplicate = 0;   // the same seq arrived twice
    uint64_t overflow = 0;    // dropped because the buffer was overfull
    uint64_t underruns = 0;   // how many times the buffer ran empty in the middle of speech
  };

  explicit JitterBuffer(std::size_t target = 3, std::size_t maxSize = 25)
      : target_(target < 1 ? 1 : target), max_(maxSize < target_ ? target_ : maxSize) {}

  void push(uint16_t seq, std::string payload) {
    stats_.received++;
    int64_t ext = extend(seq);

    if (started_ && ext < next_) {  // too late for this packet
      stats_.late++;
      return;
    }
    if (packets_.count(ext)) {
      stats_.duplicate++;
      return;
    }
    packets_.emplace(ext, std::move(payload));

    // Too many packets waiting: the delay would grow without end. Drop the oldest.
    if (packets_.size() > max_) {
      while (packets_.size() > target_) {
        packets_.erase(packets_.begin());
        stats_.overflow++;
      }
      next_ = packets_.begin()->first;
    }
  }

  Result pop(std::string& out) {
    if (buffering_) {
      if (packets_.size() < target_) return Result::Empty;
      buffering_ = false;
      if (!started_ || packets_.begin()->first > next_) next_ = packets_.begin()->first;
      started_ = true;
    }

    if (packets_.empty()) {
      // Buffer empty: either the speaker stopped talking, or packets are late.
      buffering_ = true;
      if (hadPacket_) stats_.underruns++;
      hadPacket_ = false;
      return Result::Empty;
    }

    // The gap is too long (e.g. the speaker was silent for a long time) -> skip it.
    if (packets_.begin()->first - next_ > static_cast<int64_t>(max_)) {
      next_ = packets_.begin()->first;
    }

    auto it = packets_.find(next_);
    next_++;
    if (it == packets_.end()) {
      stats_.lost++;
      return Result::Lost;
    }
    out = std::move(it->second);
    packets_.erase(it);
    stats_.played++;
    hadPacket_ = true;
    return Result::Packet;
  }

  std::size_t size() const { return packets_.size(); }
  bool buffering() const { return buffering_; }
  const Stats& stats() const { return stats_; }

  void reset() {
    packets_.clear();
    buffering_ = true;
    started_ = false;
    haveLast_ = false;
    hadPacket_ = false;
    next_ = 0;
  }

 private:
  // seq is 16-bit and starts again at 0 after 65535. We turn it into an
  // "unwrapped" 64-bit number that only grows, so comparisons work.
  int64_t extend(uint16_t seq) {
    if (!haveLast_) {
      haveLast_ = true;
      lastExt_ = seq;
      return lastExt_;
    }
    int16_t diff = static_cast<int16_t>(static_cast<uint16_t>(seq - static_cast<uint16_t>(lastExt_)));
    int64_t ext = lastExt_ + diff;
    if (ext > lastExt_) lastExt_ = ext;
    return ext;
  }

  std::size_t target_;
  std::size_t max_;
  std::map<int64_t, std::string> packets_;
  bool buffering_ = true;
  bool started_ = false;
  bool haveLast_ = false;
  bool hadPacket_ = false;
  int64_t lastExt_ = 0;
  int64_t next_ = 0;
  Stats stats_;
};

}  // namespace dormick
