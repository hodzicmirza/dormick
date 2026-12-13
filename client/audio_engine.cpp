#include "audio_engine.h"

#include <portaudio.h>

#include <cstring>

#include "protocol.h"

namespace dormick {

namespace {
// After the last loud frame we send 400 ms more, so we do not cut off
// the ends of words and short pauses between words.
constexpr int kHangFrames = 20;
// If the frame queue fills up (e.g. the network stalls), we drop old frames.
constexpr std::size_t kMaxQueue = 25;
}  // namespace

AudioEngine::AudioEngine() { accum_.reserve(proto::kFrameSamples * 2); }

AudioEngine::~AudioEngine() { shutdown(); }

bool AudioEngine::init() {
  if (initialized_) return true;
  PaError err = Pa_Initialize();
  if (err != paNoError) {
    lastError_ = std::string("PortAudio: ") + Pa_GetErrorText(err);
    return false;
  }
  initialized_ = true;
  return true;
}

void AudioEngine::shutdown() {
  stop();
  if (initialized_) {
    Pa_Terminate();
    initialized_ = false;
  }
}

static std::vector<AudioEngine::Device> listDevices(bool input) {
  std::vector<AudioEngine::Device> out;
  int n = Pa_GetDeviceCount();
  for (int i = 0; i < n; i++) {
    const PaDeviceInfo* info = Pa_GetDeviceInfo(i);
    if (!info) continue;
    int ch = input ? info->maxInputChannels : info->maxOutputChannels;
    if (ch < 1) continue;
    const PaHostApiInfo* api = Pa_GetHostApiInfo(info->hostApi);
    std::string name = info->name;
    if (api) name += std::string(" (") + api->name + ")";
    out.push_back({i, name});
  }
  return out;
}

std::vector<AudioEngine::Device> AudioEngine::inputDevices() const {
  return initialized_ ? listDevices(true) : std::vector<Device>{};
}

std::vector<AudioEngine::Device> AudioEngine::outputDevices() const {
  return initialized_ ? listDevices(false) : std::vector<Device>{};
}

bool AudioEngine::start(int inputDevice, int outputDevice, VoiceMixer* mixer, SendFn send) {
  stop();
  if (!init()) return false;
  mixer_ = mixer;
  send_ = std::move(send);
  lastError_.clear();

  // ---- output (speakers) ----
  PaDeviceIndex outDev = outputDevice >= 0 ? outputDevice : Pa_GetDefaultOutputDevice();
  if (outDev != paNoDevice) {
    PaStreamParameters p{};
    p.device = outDev;
    p.channelCount = 1;
    p.sampleFormat = paFloat32;
    p.suggestedLatency = Pa_GetDeviceInfo(outDev)->defaultLowOutputLatency;
    PaError err = Pa_OpenStream(&outStream_, nullptr, &p, proto::kSampleRate, paFramesPerBufferUnspecified,
                                paClipOff, &AudioEngine::outputCallback, this);
    if (err == paNoError) err = Pa_StartStream(outStream_);
    if (err != paNoError) {
      lastError_ = std::string("Speakers: ") + Pa_GetErrorText(err);
      if (outStream_) Pa_CloseStream(outStream_);
      outStream_ = nullptr;
    }
  } else {
    lastError_ = "No output device";
  }

  // ---- input (microphone) ----
  PaDeviceIndex inDev = inputDevice >= 0 ? inputDevice : Pa_GetDefaultInputDevice();
  if (inDev != paNoDevice) {
    PaStreamParameters p{};
    p.device = inDev;
    p.channelCount = 1;
    p.sampleFormat = paFloat32;
    p.suggestedLatency = Pa_GetDeviceInfo(inDev)->defaultLowInputLatency;
    PaError err = Pa_OpenStream(&inStream_, &p, nullptr, proto::kSampleRate, paFramesPerBufferUnspecified,
                                paClipOff, &AudioEngine::inputCallback, this);
    if (err == paNoError) err = Pa_StartStream(inStream_);
    if (err != paNoError) {
      lastError_ = std::string("Microphone: ") + Pa_GetErrorText(err);
      if (inStream_) Pa_CloseStream(inStream_);
      inStream_ = nullptr;
    }
  } else if (lastError_.empty()) {
    lastError_ = "No microphone";
  }

  {
    std::lock_guard<std::mutex> lock(qMtx_);
    quit_ = false;
    queue_.clear();
  }
  sender_ = std::thread([this] { senderLoop(); });
  running_ = true;
  return inStream_ != nullptr || outStream_ != nullptr;
}

void AudioEngine::stop() {
  if (inStream_) {
    Pa_StopStream(inStream_);
    Pa_CloseStream(inStream_);
    inStream_ = nullptr;
  }
  if (outStream_) {
    Pa_StopStream(outStream_);
    Pa_CloseStream(outStream_);
    outStream_ = nullptr;
  }
  {
    std::lock_guard<std::mutex> lock(qMtx_);
    quit_ = true;
  }
  qCv_.notify_all();
  if (sender_.joinable()) sender_.join();
  accum_.clear();
  running_ = false;
  transmitting = false;
  inputLevelDb = -90.0f;
}

int AudioEngine::inputCallback(const void* in, void*, unsigned long frames, const PaStreamCallbackTimeInfo*, unsigned long,
                               void* user) {
  AudioEngine* self = static_cast<AudioEngine*>(user);
  if (!in) return paContinue;
  const float* samples = static_cast<const float*>(in);
  float gain = self->inputGain.load();

  for (unsigned long i = 0; i < frames; i++) {
    self->accum_.push_back(samples[i] * gain);
    if (self->accum_.size() == static_cast<std::size_t>(proto::kFrameSamples)) {
      // A full 20 ms frame: hand it to the sender thread. This mutex is short
      // (it only moves a vector), so it does not slow down the sound card.
      {
        std::lock_guard<std::mutex> lock(self->qMtx_);
        self->queue_.push_back(std::move(self->accum_));
        while (self->queue_.size() > kMaxQueue) self->queue_.pop_front();
      }
      self->qCv_.notify_one();
      self->accum_ = std::vector<float>();
      self->accum_.reserve(proto::kFrameSamples);
    }
  }
  return paContinue;
}

int AudioEngine::outputCallback(const void*, void* out, unsigned long frames, const PaStreamCallbackTimeInfo*, unsigned long,
                                void* user) {
  AudioEngine* self = static_cast<AudioEngine*>(user);
  float* o = static_cast<float*>(out);
  if (self->mixer_ && !self->deafened.load()) {
    self->mixer_->mix(o, frames);
  } else {
    std::memset(o, 0, sizeof(float) * frames);
  }
  return paContinue;
}

void AudioEngine::senderLoop() {
  std::string packet;
  for (;;) {
    std::vector<float> frame;
    {
      std::unique_lock<std::mutex> lock(qMtx_);
      qCv_.wait(lock, [this] { return quit_ || !queue_.empty(); });
      if (quit_) return;
      frame = std::move(queue_.front());
      queue_.pop_front();
    }

    // Clamp to -1..1 (microphone gain can go over the limit).
    for (float& s : frame) s = s > 1.0f ? 1.0f : (s < -1.0f ? -1.0f : s);

    float level = levelDb(frame.data(), frame.size());
    inputLevelDb = level;

    // VAD (voice activity detection): we send only when someone is speaking.
    // Silence is not sent at all - that saves the network and the server.
    if (level > vadThresholdDb.load()) {
      hangFrames_ = kHangFrames;
    } else if (hangFrames_ > 0) {
      hangFrames_--;
    }

    bool talk = hangFrames_ > 0 && !micMuted.load() && !deafened.load();
    transmitting = talk;
    if (!talk || !send_) continue;

    if (!encoder_.encode(frame.data(), packet)) continue;
    // We increase seq only for packets we send. That way the receiver does not
    // think hundreds of packets were lost after a pause.
    if (send_(seq_, packet)) {
      seq_++;
      packetsSent++;
    }
  }
}

}  // namespace dormick
