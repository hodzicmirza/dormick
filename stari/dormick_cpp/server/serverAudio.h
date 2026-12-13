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
  std::atomic<bool> repordukcija;
  std::map<int, std::queue<std::vector<float>>>
      audioRed; // key je socket korisnika
  std::mutex mutexRed;

  static int AudioCallback(const void *input, void *output,
                           unsigned long frameCount,
                           const PaStreamCallbackTimeInfo *timeInfo,
                           PaStreamCallbackFlags statusFlags, void *userData) {
    AudioPlayback *self = (AudioPlayback *)userData;
    float *out = (float *)output;

    // mute output ako nema podataka
    memset(out, 0, frameCount * sizeof(float));

    // miksaj sve audio streamove
    self->mutexRed.lock();
    for (auto &[klijentSocket, red] : self->audioRed) {
      if (!red.empty()) {
        std::vector<float> &audioData = red.front();
        // miksanje
        for (int i = 0; i <= std::min((size_t)frameCount, audioData.size());
             i++) {
          out[i] += audioData[i];
        }
        // limit vrijednosti
        for (int i = 0; i < frameCount; i++) {
          if (out[i] > 1.0f) {
            out[i] = 1.0f;
          }
          if (out[i] < -1.0f) {
            out[i] = -1.0f;
          }
        }

        red.pop();
      }
    }
    self->mutexRed.unlock();

    return paContinue;
  }

public:
  AudioPlayback() : stream(nullptr), repordukcija(false) {}

  bool initAudio() {
    PaError err = Pa_Initialize();
    if (err != paNoError) {
      std::cerr << "PortAudio init error: " << Pa_GetErrorText(err)
                << std::endl;
      return false;
    }
    return true;
  }

  bool pokreniReprodukciju() {
    if (this->repordukcija)
      return true;

    PaError err = Pa_OpenDefaultStream(&stream, 0, 1, paFloat32, 44100, 256,
                                       AudioCallback, this);

    if (err != paNoError) {
      std::cerr << "PortAudio open stream error: " << Pa_GetErrorText(err)
                << std::endl;

      return false;
    }
    this->repordukcija = true;
    err = Pa_StartStream(stream);

    if (err != paNoError) {
      std::cerr << "PortAudio start stream error: " << Pa_GetErrorText(err)
                << std::endl;

      return false;
    }

    std::cout << "Audio repordukcija pokrenuta!" << std::endl;
    return true;
  }

  void dodajAudioPodatke(int korisnikSocket, const char *data, int velicina) {
    std::lock_guard<std::mutex> lock(mutexRed);

    // konvertuj char u float
    std::vector<float> audioData(velicina / sizeof(float));
    memcpy(audioData.data(), data, velicina);

    audioRed[korisnikSocket].push(audioData);

    // ograncini red velicinu
    if (audioRed[korisnikSocket].size() > 10) {
      audioRed[korisnikSocket].pop();
    }
  }

  void ukloniKorisnika(int korisnikSocket) {
    std::lock_guard<std::mutex> lock(mutexRed);
    audioRed.erase(korisnikSocket);
  }

  void zaustaviReprodukciju() {
    this->repordukcija = false;
    if (stream) {
      Pa_StopStream(stream);
      Pa_CloseStream(stream);
      stream = nullptr;
    }
  }

  ~AudioPlayback() {
    zaustaviReprodukciju();
    Pa_Terminate();
  }
};

#endif
