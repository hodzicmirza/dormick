#ifndef SERVER_AUDIO_H
#define SERVER_AUDIO_H

#include <atomic>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <map>
#include <mutex>
#include <portaudio.h>
#include <queue>
#include <thread>
#include <vector>

class AudioPlayback {
  PaStream *stream;
  std::atomic<bool> playing;
  std::map<int, std::queue<std::vector<float>>>
      audioQueue; // key is the user's socket
  std::mutex queueMutex;

  static int AudioCallback(const void *input, void *output,
                           unsigned long frameCount,
                           const PaStreamCallbackTimeInfo *timeInfo,
                           PaStreamCallbackFlags statusFlags, void *userData) {
    AudioPlayback *self = (AudioPlayback *)userData;
    float *out = (float *)output;

    // mute output if there is no data
    memset(out, 0, frameCount * sizeof(float));

    // mix all audio streams
    self->queueMutex.lock();
    for (auto &[clientSocket, queueRef] : self->audioQueue) {
      if (!queueRef.empty()) {
        std::vector<float> &audioData = queueRef.front();
        // mixing
        for (int i = 0; i <= std::min((size_t)frameCount, audioData.size());
             i++) {
          out[i] += audioData[i];
        }
        // limit the values
        for (int i = 0; i < frameCount; i++) {
          if (out[i] > 1.0f) {
            out[i] = 1.0f;
          }
          if (out[i] < -1.0f) {
            out[i] = -1.0f;
          }
        }

        queueRef.pop();
      }
    }
    self->queueMutex.unlock();

    return paContinue;
  }

public:
  AudioPlayback() : stream(nullptr), playing(false) {}

  bool initAudio() {
    PaError err = Pa_Initialize();
    if (err != paNoError) {
      std::cerr << "PortAudio init error: " << Pa_GetErrorText(err)
                << std::endl;
      return false;
    }
    return true;
  }

  bool startPlayback() {
    if (this->playing)
      return true;

    PaError err = Pa_OpenDefaultStream(&stream, 0, 1, paFloat32, 44100, 256,
                                       AudioCallback, this);

    if (err != paNoError) {
      std::cerr << "PortAudio open stream error: " << Pa_GetErrorText(err)
                << std::endl;

      return false;
    }
    this->playing = true;
    err = Pa_StartStream(stream);

    if (err != paNoError) {
      std::cerr << "PortAudio start stream error: " << Pa_GetErrorText(err)
                << std::endl;

      return false;
    }

    std::cout << "Audio playback started!" << std::endl;
    return true;
  }

  void addAudioData(int userSocket, const char *data, int size) {
    std::lock_guard<std::mutex> lock(queueMutex);

    // convert char to float
    std::vector<float> audioData(size / sizeof(float));
    memcpy(audioData.data(), data, size);

    audioQueue[userSocket].push(audioData);

    // limit the queue size
    if (audioQueue[userSocket].size() > 10) {
      audioQueue[userSocket].pop();
    }
  }

  void removeUser(int userSocket) {
    std::lock_guard<std::mutex> lock(queueMutex);
    audioQueue.erase(userSocket);
  }

  void stopPlayback() {
    this->playing = false;
    if (stream) {
      Pa_StopStream(stream);
      Pa_CloseStream(stream);
      stream = nullptr;
    }
  }

  ~AudioPlayback() {
    stopPlayback();
    Pa_Terminate();
  }
};

#endif
