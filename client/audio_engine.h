#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "opus_codec.h"
#include "voice_mixer.h"

typedef void PaStream;
struct PaStreamCallbackTimeInfo;

namespace dormick {

// Zvucna kartica (PortAudio).
//
//   mikrofon -> [ulazni callback] -> red okvira -> [nit za slanje]
//            -> provjera glasnoce (VAD) -> Opus -> sendFn -> server
//
//   server -> VoiceMixer -> [izlazni callback] -> zvucnici
//
// Callback-ovi PortAudio-a rade u posebnoj "real-time" niti koja ne smije
// cekati na mrezu, pa kodiranje i slanje radi zasebna nit.
class AudioEngine {
 public:
  struct Device {
    int index;
    std::string name;
  };

  // Funkcija koja salje jedan Opus okvir. Vraca true ako je poslan.
  using SendFn = std::function<bool(uint16_t seq, const std::string& opus)>;

  AudioEngine();
  ~AudioEngine();

  bool init();        // Pa_Initialize
  void shutdown();

  std::vector<Device> inputDevices() const;
  std::vector<Device> outputDevices() const;

  // index -1 = podrazumijevani uredjaj sistema.
  bool start(int inputDevice, int outputDevice, VoiceMixer* mixer, SendFn send);
  void stop();
  bool running() const { return running_; }
  const std::string& lastError() const { return lastError_; }

  // Podesavanja koja GUI mijenja dok zvuk radi.
  std::atomic<bool> micMuted{false};
  std::atomic<bool> deafened{false};
  std::atomic<float> vadThresholdDb{-45.0f};  // ispod ovoga je "tisina"
  std::atomic<float> inputGain{1.0f};

  // Za prikaz u GUI-ju.
  std::atomic<float> inputLevelDb{-90.0f};
  std::atomic<bool> transmitting{false};
  std::atomic<uint64_t> packetsSent{0};

 private:
  static int inputCallback(const void* in, void* out, unsigned long frames,
                           const PaStreamCallbackTimeInfo* timeInfo, unsigned long flags, void* user);
  static int outputCallback(const void* in, void* out, unsigned long frames,
                            const PaStreamCallbackTimeInfo* timeInfo, unsigned long flags, void* user);
  void senderLoop();

  bool initialized_ = false;
  bool running_ = false;
  std::string lastError_;
  PaStream* inStream_ = nullptr;
  PaStream* outStream_ = nullptr;
  VoiceMixer* mixer_ = nullptr;
  SendFn send_;

  // Ulazni callback skuplja uzorke dok ne dobije pun okvir od 960.
  std::vector<float> accum_;

  std::mutex qMtx_;
  std::condition_variable qCv_;
  std::deque<std::vector<float>> queue_;
  std::thread sender_;
  bool quit_ = false;

  OpusEnc encoder_;
  uint16_t seq_ = 0;
  int hangFrames_ = 0;  // koliko jos okvira saljemo poslije zadnje glasne rijeci
};

}  // namespace dormick
