// Jitter buffer za jednog govornika.
//
// Paketi preko interneta ne stizu ravnomjerno: nekad dva odjednom, nekad
// nijedan 40 ms. Zvucna kartica s druge strane trazi tacno jedan okvir svakih
// 20 ms. Jitter buffer je mali red izmedju ta dva svijeta:
//
//   - prije pocetka reprodukcije saceka "target" paketa (npr. 3 = 60 ms),
//   - pakete slaze po rednom broju (seq), ne po redu dolaska,
//   - ako paket fali, javlja "Lost" da bi Opus mogao izmisliti zamjenu (PLC),
//   - ako se red isprazni, ponovo ceka "target" paketa (buffering).
//
// Klasa nije thread-safe; vlasnik (VoiceMixer) je cuva mutexom.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

namespace dormick {

class JitterBuffer {
 public:
  enum class Result {
    Packet,  // vracen je sljedeci paket
    Lost,    // sljedeci paket nije stigao, ali iza njega ima paketa -> PLC
    Empty,   // nema sta pustiti (tisina ili jos punimo bafer)
  };

  struct Stats {
    uint64_t received = 0;    // primljeni paketi
    uint64_t played = 0;      // pusteni paketi
    uint64_t lost = 0;        // paketi koji nikad nisu stigli
    uint64_t late = 0;        // stigli prekasno (vec smo ih "izgubili")
    uint64_t duplicate = 0;   // isti seq stigao dva puta
    uint64_t overflow = 0;    // odbaceni jer je bafer bio prepun
    uint64_t underruns = 0;   // koliko puta se bafer ispraznio usred govora
  };

  explicit JitterBuffer(std::size_t target = 3, std::size_t maxSize = 25)
      : target_(target < 1 ? 1 : target), max_(maxSize < target_ ? target_ : maxSize) {}

  void push(uint16_t seq, std::string payload) {
    stats_.received++;
    int64_t ext = extend(seq);

    if (started_ && ext < next_) {  // za ovaj paket je prekasno
      stats_.late++;
      return;
    }
    if (packets_.count(ext)) {
      stats_.duplicate++;
      return;
    }
    packets_.emplace(ext, std::move(payload));

    // Previse paketa ceka: kasnjenje bi raslo bez kraja. Bacimo najstarije.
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
      // Bafer prazan: ili je govornik prestao pricati, ili kasne paketi.
      buffering_ = true;
      if (hadPacket_) stats_.underruns++;
      hadPacket_ = false;
      return Result::Empty;
    }

    // Rupa je predugacka (npr. govornik je dugo sutio) -> preskoci je.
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
  // seq je 16-bitni i nakon 65535 ponovo krece od 0. Pretvaramo ga u
  // "prosireni" 64-bitni broj koji samo raste, da bi poredjenje radilo.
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
