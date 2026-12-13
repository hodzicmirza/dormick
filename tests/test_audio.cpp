// Testovi Opus kodeka, miksera zvuka i pretvaranja adrese servera.
// Ne trebaju zvucnu karticu.

#include <cmath>
#include <vector>

#include "check.h"
#include "client_state.h"
#include "opus_codec.h"
#include "voice_mixer.h"

using namespace dormick;

namespace {

const double kPi = 3.14159265358979323846;

// Sinusni ton od 440 Hz: "lazni glas" za testove.
std::vector<float> sine(int frameIndex, float freq = 440.0f, float amp = 0.5f) {
  std::vector<float> pcm(960);
  for (int i = 0; i < 960; i++) {
    double t = double(frameIndex * 960 + i) / 48000.0;
    pcm[i] = amp * static_cast<float>(std::sin(2 * kPi * freq * t));
  }
  return pcm;
}

}  // namespace

TEST(opus_koder_pravi_male_pakete) {
  OpusEnc enc(32000);
  REQUIRE(enc.ok());
  std::size_t total = 0;
  for (int f = 0; f < 50; f++) {  // 1 sekunda
    std::string pkt;
    REQUIRE(enc.encode(sine(f).data(), pkt));
    CHECK(!pkt.empty());
    total += pkt.size();
  }
  // 32 kbit/s = 4000 bajta u sekundi. Dozvoljavamo malo odstupanje.
  std::cout << "  1 s zvuka = " << total << " bajta (sirovi float32 bi bio 192000)" << std::endl;
  CHECK(total < 6000);
  CHECK(total > 1000);
}

TEST(opus_tam_i_nazad_cuva_zvuk) {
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
  // Sinus amplitude 0.5 ima RMS oko -9 dB.
  std::cout << "  nivo poslije dekodiranja: " << lastLevel << " dB" << std::endl;
  CHECK(lastLevel > -15.0f);
  CHECK(lastLevel < -5.0f);
}

TEST(opus_odbija_smece) {
  OpusDec dec;
  float out[960];
  CHECK(!dec.decode(std::string(), out));
  dec.decodeLost(out);  // ne smije pasti ni bez prethodnog paketa
  CHECK(true);
}

TEST(nivo_tisine) {
  std::vector<float> silent(960, 0.0f);
  CHECK(levelDb(silent.data(), 960) <= -89.0f);
  std::vector<float> full(960, 1.0f);
  CHECK(std::fabs(levelDb(full.data(), 960)) < 0.01f);
}

TEST(mikser_pusta_jednog_govornika) {
  OpusEnc enc;
  VoiceMixer mixer(3);
  for (int f = 0; f < 10; f++) {
    std::string pkt;
    enc.encode(sine(f).data(), pkt);
    mixer.push(7, static_cast<uint16_t>(f), pkt);
  }
  // Zvucna kartica trazi nepravilne komade (256, 512...), ne tacno 960.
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
  std::cout << "  nivo izlaza: " << level << " dB" << std::endl;
  CHECK(level > -15.0f);
  auto talking = mixer.talking();
  REQUIRE(talking.size() == 1);
  CHECK_EQ(talking[0], 7);
}

TEST(mikser_sabira_dva_govornika_i_ogranicava) {
  OpusEnc encA, encB;
  VoiceMixer mixer(1);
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
  CHECK(maxAbs <= 1.0f);    // nikad preko 1 (inace krcanje)
  CHECK(maxAbs > 0.95f);    // zbir dva glasna tona dodje do granice
  CHECK_EQ(mixer.talking().size(), 2u);
}

TEST(mikser_bez_paketa_daje_tisinu) {
  VoiceMixer mixer;
  std::vector<float> out(1000, 0.3f);
  mixer.mix(out.data(), out.size());
  for (float v : out) CHECK(v == 0.0f);
}

TEST(mikser_izgubljen_paket_ne_pravi_rupu) {
  OpusEnc enc;
  VoiceMixer mixer(2);
  for (int f = 0; f < 10; f++) {
    std::string pkt;
    enc.encode(sine(f).data(), pkt);
    if (f == 5) continue;  // paket 5 se "izgubio na putu"
    mixer.push(1, static_cast<uint16_t>(f), pkt);
  }
  std::vector<float> out(960 * 9);
  mixer.mix(out.data(), out.size());
  // Okvir na mjestu izgubljenog paketa nije tisina: Opus ga je popunio (PLC).
  float plcLevel = levelDb(out.data() + 960 * 5, 960);
  std::cout << "  nivo PLC okvira: " << plcLevel << " dB" << std::endl;
  CHECK(plcLevel > -40.0f);
  auto st = mixer.stats();
  REQUIRE(st.size() == 1);
  CHECK_EQ(st[0].jitter.lost, 1u);
}

TEST(mikser_keep_only_izbacuje_govornike) {
  VoiceMixer mixer;
  mixer.push(1, 0, "x");
  mixer.push(2, 0, "x");
  mixer.push(3, 0, "x");
  mixer.keepOnly({2});
  auto st = mixer.stats();
  REQUIRE(st.size() == 1);
  CHECK_EQ(st[0].id, 2);
}

TEST(mikser_glasnoca) {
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

TEST(adresa_servera) {
  CHECK_EQ(normalizeServerUrl("dormick.primjer.com"), "wss://dormick.primjer.com/ws");
  CHECK_EQ(normalizeServerUrl("  dormick.primjer.com/  "), "wss://dormick.primjer.com/ws");
  CHECK_EQ(normalizeServerUrl("https://dormick.primjer.com"), "wss://dormick.primjer.com/ws");
  CHECK_EQ(normalizeServerUrl("localhost:3000"), "ws://localhost:3000/ws");
  CHECK_EQ(normalizeServerUrl("localhost"), "ws://localhost/ws");
  CHECK_EQ(normalizeServerUrl("192.168.1.10:3000"), "ws://192.168.1.10:3000/ws");
  CHECK_EQ(normalizeServerUrl("ws://127.0.0.1:4000/ws"), "ws://127.0.0.1:4000/ws");
  CHECK_EQ(normalizeServerUrl("WSS://Primjer.com/drugo"), "wss://Primjer.com/drugo");
  CHECK_EQ(normalizeServerUrl("http://10.0.0.5:3000"), "ws://10.0.0.5:3000/ws");
  CHECK_EQ(normalizeServerUrl(""), "");
}

int main() { return testing::runAllTests(); }
