#ifndef CLIENT_AUDIO_H
#define CLIENT_AUDIO_H

#include "../shared/Objects.h"
#include "../server/serverAudio.h"
#include <atomic>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <mutex>
#include <portaudio.h>
#include <queue>
#include <string>
#include <thread>
#include <vector>

class AudioCapture {
private:
  PaStream *recordStream;
  PaStream *playbackStream;
  std::atomic<bool> recording;
  std::atomic<bool> playback;
  int serverSocket;
  int channelId;

  std::queue<std::vector<float>> audioQueue;
  std::mutex audioMutex;

  static int recordCallback(const void *input, void *output,
                              unsigned long frameCount,
                              const PaStreamCallbackTimeInfo *timeInfo,
                              PaStreamCallbackFlags statusFlags,
                              void *userData) {
    AudioCapture *self = (AudioCapture *)userData;

    if (input && self->recording) {
      // send to the server
      self->sendAudio((const char *)input, frameCount * sizeof(float));
    }

    return paContinue;
  }

  static int playbackCallback(const void *input, void *output,
                                  unsigned long frameCount,
                                  const PaStreamCallbackTimeInfo *timeInfo,
                                  PaStreamCallbackFlags statusFlags,
                                  void *userData) {
    AudioCapture *self = (AudioCapture *)userData;
    float *out = (float *)output;

    memset(out, 0, frameCount * sizeof(float));

    self->audioMutex.lock();

    if (!self->audioQueue.empty()) {
      std::vector<float> &audioData = self->audioQueue.front();
      for (int i = 0; i < std::min((size_t)frameCount, audioData.size()); i++) {
        out[i] = audioData[i];
      }

      self->audioQueue.pop();
    }
    self->audioMutex.unlock();
    return paContinue;
  }

  void sendAudio(const char *audioData, int size) {
    std::string packet;
    packet += static_cast<char>(CMD_AUDIO_DATA);
    packet += static_cast<char>(this->channelId);
    packet.append(audioData, size);

    send(this->serverSocket, packet.c_str(), packet.size(), 0);
  }

public:
  AudioCapture()
      : recordStream(nullptr), playbackStream(nullptr), recording(false),
        playback(false), serverSocket(-1), channelId(-1) {}

  void addAudioForPlayback(const char *audioData, int size) {
    std::lock_guard<std::mutex> lock(audioMutex);

    std::vector<float> audio(size / sizeof(float));
    memcpy(audio.data(), audioData, size);

    audioQueue.push(audio);
    if (audioQueue.size() > 10)
      audioQueue.pop();
  }

  bool initAudio() {
    PaError err = Pa_Initialize();
    if (err != paNoError) {
      std::cerr << "PortAudio initialization error" << Pa_GetErrorText(err)
                << std::endl;
      return false;
    }
    return true;
  };

  bool startRecording(int serverSocket, int channelId) {
    if (recording) {
      return false;
    }

    int deviceCount = Pa_GetDeviceCount();
    if (deviceCount < 1) {
      std::cout << "NO DEVICE" << std::endl;
      return false;
    }

    this->serverSocket = serverSocket;
    this->channelId = channelId;

    PaError err = Pa_OpenDefaultStream(&recordStream, 1, 0, paFloat32, 44100,
                                       256, recordCallback, this);
    if (err != paNoError) {
      std::cerr << "PortAudio opening recording: " << Pa_GetErrorText(err)
                << std::endl;

      return false;
    }

    err = Pa_OpenDefaultStream(&playbackStream, 0, 1, paFloat32, 44100, 256,
                               playbackCallback, this);

    if (err != paNoError) {
      std::cerr << "PortAudio opening playback: " << Pa_GetErrorText(err)
                << std::endl;

      Pa_CloseStream(recordStream);
      return false;
    }
    this->recording = true;
    this->playback = true;

    err = Pa_StartStream(recordStream);
    if (err != paNoError) {
      std::cerr << "Error starting recording: " << Pa_GetErrorText(err)
                << std::endl;

      this->recording = false;
      return false;
    }
    err = Pa_StartStream(playbackStream);
    if (err != paNoError) {
      std::cerr << "Error starting playback: "
                << Pa_GetErrorText(err) << std::endl;

      this->playback = false;
      Pa_StopStream(recordStream);
      return false;
    }

    std::cout << "Audio started (recording + playback)" << std::endl;

    return true;
  }

  void stopRecording() {
    this->recording = false;
    this->playback = false;

    if (recordStream) {
      Pa_StopStream(recordStream);
      Pa_CloseStream(recordStream);
      recordStream = nullptr;
    }
    if (playbackStream) {
      Pa_StopStream(playbackStream);
      Pa_CloseStream(playbackStream);
      playbackStream = nullptr;
    }

    std::lock_guard<std::mutex> lock(audioMutex);

    while (!audioQueue.empty()) {
      audioQueue.pop();
    }

    std::cout << "Audio stopped" << std::endl;
  }

  ~AudioCapture() {
    stopRecording();
    Pa_Terminate();
  }
};

#endif // CLIENT_AUDIO_H
