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

// The sound card (PortAudio).
//
//   microphone -> [input callback] -> frame queue -> [sender thread]
//            -> loudness check (VAD) -> Opus -> sendFn -> server
//
//   server -> VoiceMixer -> [output callback] -> speakers
//
// PortAudio callbacks run in a separate "real-time" thread that must not
// wait for the network, so a separate thread does the encoding and sending.
class AudioEngine {
 public:
  struct Device {
    int index;
    std::string name;
  };

  // Function that sends one Opus frame. Returns true if it was sent.
  using SendFn = std::function<bool(uint16_t seq, const std::string& opus)>;

  AudioEngine();
  ~AudioEngine();

  bool init();        // Pa_Initialize
  void shutdown();

  std::vector<Device> inputDevices() const;
  std::vector<Device> outputDevices() const;

  // index -1 = the system default device.
  bool start(int inputDevice, int outputDevice, VoiceMixer* mixer, SendFn send);
  void stop();
  bool running() const { return running_; }
  const std::string& lastError() const { return lastError_; }

  // Settings the GUI changes while audio is running.
  std::atomic<bool> micMuted{false};
  std::atomic<bool> deafened{false};
  std::atomic<float> vadThresholdDb{-45.0f};  // below this is "silence"
  std::atomic<float> inputGain{1.0f};

  // For display in the GUI.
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

  // The input callback collects samples until it has a full frame of 960.
  std::vector<float> accum_;

  std::mutex qMtx_;
  std::condition_variable qCv_;
  std::deque<std::vector<float>> queue_;
  std::thread sender_;
  bool quit_ = false;

  OpusEnc encoder_;
  uint16_t seq_ = 0;
  int hangFrames_ = 0;  // how many more frames we send after the last loud word
};

}  // namespace dormick
