#include "voice_leveler.h"

#include <algorithm>
#include <cmath>

#include "voice_mixer.h"  // levelDb

namespace dormick {

namespace {
// Quieter than this is background noise, not a voice: the gain stays where it is,
// otherwise pauses between sentences would slowly turn into loud hiss.
constexpr float kNoiseDb = -55.0f;

// How fast the estimate follows (part of the difference per 20 ms frame).
constexpr float kRise = 0.15f;       // louder: react at once
constexpr float kFall = 0.02f;       // quieter: about a second, so syllables do not "pump"
constexpr float kFallPause = 0.003f; // much quieter: probably just a pause between words
constexpr float kPauseDb = 15.0f;

// How fast the gain may change per frame.
constexpr float kDownStepDb = 4.0f;
constexpr float kUpStepDb = 0.5f;

constexpr float kPeakDb = -2.0f;  // peaks stay under this, below the bend in softClip

constexpr std::size_t kRampSamples = 240;  // 5 ms, so a gain change is not heard as a click

float toAmp(float db) { return std::pow(10.0f, db / 20.0f); }

// Up to 0.8 nothing changes; above it the curve bends and never reaches 1.
float softClip(float v) {
  float a = std::fabs(v);
  if (a <= 0.8f) return v;
  float out = 0.8f + 0.2f * std::tanh((a - 0.8f) / 0.2f);
  return v < 0 ? -out : out;
}
}  // namespace

void VoiceLeveler::process(float* pcm, std::size_t n) {
  float oldGain = gainDb_;
  float level = levelDb(pcm, n);

  if (level > kNoiseDb) {
    if (!started_) {
      // First sound from this person: do not wait if they are too loud.
      started_ = true;
      voiceDb_ = level;
      gainDb_ = oldGain = std::min(0.0f, std::max(-kMaxCutDb, kTargetDb - voiceDb_));
    }
    float diff = level - voiceDb_;
    voiceDb_ += diff * (diff > 0 ? kRise : diff > -kPauseDb ? kFall : kFallPause);

    float wanted = std::min(kMaxBoostDb, std::max(-kMaxCutDb, kTargetDb - voiceDb_));
    gainDb_ += std::min(kUpStepDb, std::max(-kDownStepDb, wanted - gainDb_));

    // If a quiet person suddenly shouts, the old gain is far too big: lower it right away.
    float peak = 0.0f;
    for (std::size_t i = 0; i < n; i++) peak = std::max(peak, std::fabs(pcm[i]));
    gainDb_ = std::min(gainDb_, kPeakDb - 20.0f * std::log10(peak));
  }

  float from = toAmp(oldGain), to = toAmp(gainDb_);
  for (std::size_t i = 0; i < n; i++) {
    float g = i < kRampSamples ? from + (to - from) * (float(i) / kRampSamples) : to;
    pcm[i] = softClip(pcm[i] * g);
  }
}

}  // namespace dormick
