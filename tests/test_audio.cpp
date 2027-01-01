// Tests for the Opus codec, the audio mixer and turning a server address into a URL.
// They need no sound card.

#include <algorithm>
#include <cmath>
#include <vector>

#include "check.h"
#include "client_state.h"
#include "opus_codec.h"
#include "voice_leveler.h"
#include "voice_mixer.h"

using namespace dormick;

namespace {

const double kPi = 3.14159265358979323846;

// A 440 Hz sine tone: a "fake voice" for the tests.
std::vector<float> sine(int frameIndex, float freq = 440.0f, float amp = 0.5f) {
  std::vector<float> pcm(960);
  for (int i = 0; i < 960; i++) {
    double t = double(frameIndex * 960 + i) / 48000.0;
    pcm[i] = amp * static_cast<float>(std::sin(2 * kPi * freq * t));
  }
  return pcm;
}

// A tone that gets louder and quieter 4 times per second, with a short pause
// every second: closer to real speech than a plain sine.
std::vector<float> speech(int frameIndex, float freq, float amp) {
  std::vector<float> pcm = sine(frameIndex, freq, amp);
  for (int i = 0; i < 960; i++) {
    double t = double(frameIndex * 960 + i) / 48000.0;
    bool pause = std::fmod(t, 1.0) > 0.8;
    pcm[i] *= pause ? 0.0f : static_cast<float>(0.6 + 0.4 * std::sin(2 * kPi * 4 * t));
  }
  return pcm;
}

float dbToAmp(float db) { return std::pow(10.0f, db / 20.0f); }

// Runs "seconds" of speech through a leveler and returns the level of the last second.
float leveledSpeech(VoiceLeveler& lev, float amp, int seconds) {
  std::vector<float> last;
  for (int f = 0; f < seconds * 50; f++) {
    std::vector<float> pcm = speech(f, 220.0f, amp);
    lev.process(pcm.data(), pcm.size());
    if (f >= (seconds - 1) * 50) last.insert(last.end(), pcm.begin(), pcm.end());
  }
  return levelDb(last.data(), last.size());
}

}  // namespace

TEST(opus_encoder_makes_small_packets) {
  OpusEnc enc(32000);
  REQUIRE(enc.ok());
  std::size_t total = 0;
  for (int f = 0; f < 50; f++) {  // 1 second
    std::string pkt;
    REQUIRE(enc.encode(sine(f).data(), pkt));
    CHECK(!pkt.empty());
    total += pkt.size();
  }
  // 32 kbit/s = 4000 bytes per second. We allow a small margin.
  std::cout << "  1 s of audio = " << total << " bytes (raw float32 would be 192000)" << std::endl;
  CHECK(total < 6000);
  CHECK(total > 1000);
}

TEST(opus_round_trip_keeps_sound) {
  OpusEnc enc;
  OpusDec dec;
  REQUIRE(enc.ok() && dec.ok());
  float out[960];
  float lastLevel = -90;
  for (int f = 0; f < 20; f++) {
    std::string pkt;
    REQUIRE(enc.encode(sine(f).data(), pkt));
    REQUIRE(dec.decode(pkt, out));
    lastLevel = levelDb(out, 960);
  }
  // A sine with amplitude 0.5 has an RMS of about -9 dB.
  std::cout << "  level after decoding: " << lastLevel << " dB" << std::endl;
  CHECK(lastLevel > -15.0f);
  CHECK(lastLevel < -5.0f);
}

TEST(opus_rejects_garbage) {
  OpusDec dec;
  float out[960];
  CHECK(!dec.decode(std::string(), out));
  dec.decodeLost(out);  // must not crash even without a previous packet
  CHECK(true);
}

TEST(silence_level) {
  std::vector<float> silent(960, 0.0f);
  CHECK(levelDb(silent.data(), 960) <= -89.0f);
  std::vector<float> full(960, 1.0f);
  CHECK(std::fabs(levelDb(full.data(), 960)) < 0.01f);
}

TEST(mixer_plays_one_speaker) {
  OpusEnc enc;
  VoiceMixer mixer(3);
  mixer.setLeveling(false);  // we check that the sound comes out as it went in
  for (int f = 0; f < 10; f++) {
    std::string pkt;
    enc.encode(sine(f).data(), pkt);
    mixer.push(7, static_cast<uint16_t>(f), pkt);
  }
  // The sound card asks for uneven chunks (256, 512...), not exactly 960.
  std::vector<float> out(9600);
  std::size_t pos = 0;
  std::size_t sizes[] = {256, 512, 100, 960, 2000};
  int k = 0;
  while (pos < out.size()) {
    std::size_t n = std::min(sizes[k++ % 5], out.size() - pos);
    mixer.mix(out.data() + pos, n);
    pos += n;
  }
  float level = levelDb(out.data() + 960, 960 * 8);
  std::cout << "  output level: " << level << " dB" << std::endl;
  CHECK(level > -15.0f);
  auto talking = mixer.talking();
  REQUIRE(talking.size() == 1);
  CHECK_EQ(talking[0], 7);
}

TEST(mixer_sums_two_speakers_and_clips) {
  OpusEnc encA, encB;
  VoiceMixer mixer(1);
  mixer.setLeveling(false);  // here we want the sum to be too loud
  for (int f = 0; f < 5; f++) {
    std::string a, b;
    encA.encode(sine(f, 300, 0.9f).data(), a);
    encB.encode(sine(f, 300, 0.9f).data(), b);
    mixer.push(1, static_cast<uint16_t>(f), a);
    mixer.push(2, static_cast<uint16_t>(f), b);
  }
  std::vector<float> out(960 * 5);
  mixer.mix(out.data(), out.size());
  float maxAbs = 0;
  for (float v : out) maxAbs = std::max(maxAbs, std::fabs(v));
  CHECK(maxAbs <= 1.0f);    // never above 1 (otherwise crackling)
  CHECK(maxAbs > 0.95f);    // the sum of two loud tones reaches the limit
  CHECK_EQ(mixer.talking().size(), 2u);
}

TEST(mixer_without_packets_is_silent) {
  VoiceMixer mixer;
  std::vector<float> out(1000, 0.3f);
  mixer.mix(out.data(), out.size());
  for (float v : out) CHECK(v == 0.0f);
}

TEST(mixer_lost_packet_leaves_no_gap) {
  OpusEnc enc;
  VoiceMixer mixer(2);
  for (int f = 0; f < 10; f++) {
    std::string pkt;
    enc.encode(sine(f).data(), pkt);
    if (f == 5) continue;  // packet 5 "got lost on the way"
    mixer.push(1, static_cast<uint16_t>(f), pkt);
  }
  std::vector<float> out(960 * 9);
  mixer.mix(out.data(), out.size());
  // The frame in place of the lost packet is not silence: Opus filled it in (PLC).
  float plcLevel = levelDb(out.data() + 960 * 5, 960);
  std::cout << "  PLC frame level: " << plcLevel << " dB" << std::endl;
  CHECK(plcLevel > -40.0f);
  auto st = mixer.stats();
  REQUIRE(st.size() == 1);
  CHECK_EQ(st[0].jitter.lost, 1u);
}

TEST(mixer_keep_only_removes_speakers) {
  VoiceMixer mixer;
  mixer.push(1, 0, "x");
  mixer.push(2, 0, "x");
  mixer.push(3, 0, "x");
  mixer.keepOnly({2});
  auto st = mixer.stats();
  REQUIRE(st.size() == 1);
  CHECK_EQ(st[0].id, 2);
}

TEST(mixer_volume) {
  OpusEnc enc;
  VoiceMixer mixer(1);
  mixer.setVolume(0.0f);
  std::string pkt;
  enc.encode(sine(0).data(), pkt);
  mixer.push(1, 0, pkt);
  std::vector<float> out(960);
  mixer.mix(out.data(), out.size());
  for (float v : out) CHECK(v == 0.0f);
}

TEST(leveler_brings_quiet_and_loud_voices_to_one_level) {
  VoiceLeveler quiet, loud;
  float q = leveledSpeech(quiet, 0.02f, 4);
  float l = leveledSpeech(loud, 0.9f, 4);
  std::cout << "  quiet (-34 dB) -> " << q << " dB, loud (-1 dB) -> " << l << " dB" << std::endl;
  CHECK(std::fabs(q - l) < 1.5f);
  CHECK(quiet.gainDb() > 6.0f);
  CHECK(loud.gainDb() < -6.0f);
}

TEST(leveler_turns_a_loud_voice_down_quickly) {
  // Somebody who shouts must not hurt: under 200 ms, not after seconds.
  VoiceLeveler lev;
  std::vector<float> pcm;
  for (int f = 0; f < 10; f++) {
    pcm = sine(f, 220.0f, 1.0f);
    lev.process(pcm.data(), pcm.size());
  }
  CHECK(levelDb(pcm.data(), pcm.size()) < VoiceLeveler::kTargetDb + 3.0f);
}

TEST(leveler_follows_a_person_who_gets_quieter) {
  VoiceLeveler lev;
  float before = leveledSpeech(lev, 0.5f, 3);
  float after = leveledSpeech(lev, 0.03f, 8);  // moved away from the microphone
  CHECK(std::fabs(before - after) < 2.0f);
}

TEST(leveler_does_not_boost_background_noise) {
  VoiceLeveler lev;
  leveledSpeech(lev, 0.1f, 3);
  float gain = lev.gainDb();
  // 10 seconds of a quiet hiss between two sentences.
  for (int f = 0; f < 500; f++) {
    std::vector<float> pcm = sine(f, 1000.0f, 0.0005f);
    lev.process(pcm.data(), pcm.size());
  }
  CHECK(std::fabs(lev.gainDb() - gain) < 0.5f);
}

TEST(leveler_gain_has_a_limit) {
  VoiceLeveler lev;
  leveledSpeech(lev, 0.004f, 6);  // very quiet: full correction would need over 30 dB
  CHECK(lev.gainDb() <= VoiceLeveler::kMaxBoostDb + 0.01f);
}

// Quiet speech raises the gain, and then the person suddenly shouts.
// Returns the first frame of the shout.
static std::vector<float> suddenShout() {
  VoiceLeveler lev;
  leveledSpeech(lev, 0.02f, 3);
  std::vector<float> pcm = sine(0, 220.0f, 1.0f);
  lev.process(pcm.data(), pcm.size());
  return pcm;
}

TEST(leveler_output_never_goes_over_full_scale) {
  float maxAbs = 0;
  for (float v : suddenShout()) maxAbs = std::max(maxAbs, std::fabs(v));
  std::cout << "  highest peak: " << maxAbs << std::endl;
  CHECK(maxAbs <= 1.0f);
}

TEST(leveler_sudden_shout_is_not_distorted) {
  // Only the first 5 ms may be rounded off; after that the gain is already lower
  // and the shout is a clean sine again (peaks below the bend at 0.8).
  std::vector<float> pcm = suddenShout();
  float maxAbs = 0;
  for (std::size_t i = 240; i < pcm.size(); i++) maxAbs = std::max(maxAbs, std::fabs(pcm[i]));
  CHECK(maxAbs < 0.8f);
}

namespace {

// Five people with very different microphones speak one after another in the
// same channel, through real Opus and the real mixer. Returns how loud each
// one is in the output (the second half of their turn).
std::vector<float> fivePeople(VoiceMixer& mixer) {
  const float micDb[5] = {-38.0f, -30.0f, -22.0f, -12.0f, -3.0f};
  std::vector<float> levels;
  for (int person = 0; person < 5; person++) {
    OpusEnc enc;
    std::vector<float> tail;
    std::vector<float> out(960);
    for (int f = 0; f < 200; f++) {  // 4 seconds each
      std::string pkt;
      enc.encode(speech(f, 180.0f + 30.0f * person, dbToAmp(micDb[person])).data(), pkt);
      mixer.push(static_cast<uint16_t>(person + 1), static_cast<uint16_t>(f), pkt);
      mixer.mix(out.data(), out.size());
      if (f >= 100) tail.insert(tail.end(), out.begin(), out.end());
    }
    levels.push_back(levelDb(tail.data(), tail.size()));
    // Play what is left in the jitter buffer, so the turns do not overlap.
    for (int f = 0; f < 5; f++) mixer.mix(out.data(), out.size());
  }
  return levels;
}

float spread(const std::vector<float>& v) {
  return *std::max_element(v.begin(), v.end()) - *std::min_element(v.begin(), v.end());
}

}  // namespace

TEST(five_people_sound_equally_loud) {
  VoiceMixer mixer(3);
  std::vector<float> levels = fivePeople(mixer);
  for (float l : levels) std::cout << "  " << l << " dB" << std::endl;
  CHECK(spread(levels) < 2.0f);
}

TEST(leveling_can_be_turned_off) {
  VoiceMixer mixer(3);
  mixer.setLeveling(false);
  CHECK(spread(fivePeople(mixer)) > 30.0f);  // as different as their microphones are
}

TEST(server_address) {
  CHECK_EQ(normalizeServerUrl("dormick.example.com"), "wss://dormick.example.com/ws");
  CHECK_EQ(normalizeServerUrl("  dormick.example.com/  "), "wss://dormick.example.com/ws");
  CHECK_EQ(normalizeServerUrl("https://dormick.example.com"), "wss://dormick.example.com/ws");
  CHECK_EQ(normalizeServerUrl("localhost:3000"), "ws://localhost:3000/ws");
  CHECK_EQ(normalizeServerUrl("localhost"), "ws://localhost/ws");
  CHECK_EQ(normalizeServerUrl("192.168.1.10:3000"), "ws://192.168.1.10:3000/ws");
  CHECK_EQ(normalizeServerUrl("ws://127.0.0.1:4000/ws"), "ws://127.0.0.1:4000/ws");
  CHECK_EQ(normalizeServerUrl("WSS://Example.com/other"), "wss://Example.com/other");
  CHECK_EQ(normalizeServerUrl("http://10.0.0.5:3000"), "ws://10.0.0.5:3000/ws");
  CHECK_EQ(normalizeServerUrl(""), "");
}

int main() { return testing::runAllTests(); }
