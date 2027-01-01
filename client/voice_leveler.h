#pragma once

#include <cstddef>

namespace dormick {

// Makes one person always sound about equally loud, whatever microphone they have
// ("automatic gain control"). Every speaker in the mixer has their own leveler,
// so a quiet person is turned up and a loud one is turned down, both to kTargetDb.
//
//   1. measure how loud this 20 ms frame is (decibels)
//   2. update the estimate of how loud this person usually speaks
//   3. move the gain slowly toward (target - estimate)
//   4. apply it, and round off any peaks so nothing crackles
class VoiceLeveler {
 public:
  static constexpr float kTargetDb = -20.0f;    // everyone ends up around here
  static constexpr float kMaxBoostDb = 24.0f;   // more would only bring up noise
  static constexpr float kMaxCutDb = 30.0f;

  // Changes one decoded frame (20 ms) in place.
  void process(float* pcm, std::size_t n);

  // How much this person is being turned up (+) or down (-) right now.
  float gainDb() const { return gainDb_; }

 private:
  bool started_ = false;
  float voiceDb_ = 0.0f;  // estimate: how loud this person speaks
  float gainDb_ = 0.0f;
};

}  // namespace dormick
