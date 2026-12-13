#ifndef KLIJENT_AUDIO_H
#define KLIJENT_AUDIO_H

#include "../shared/Objekti.h"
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
  PaStream *snimanjeStream;
  PaStream *repordukcijaStream;
  std::atomic<bool> snimanje;
  std::atomic<bool> reprodukcija;
  int serverSocket;
  int kanalId;

  std::queue<std::vector<float>> audioRed;
  std::mutex audioMutex;

  static int snimanjeCallback(const void *input, void *output,
                              unsigned long frameCount,
                              const PaStreamCallbackTimeInfo *timeInfo,
                              PaStreamCallbackFlags statusFlags,
                              void *userData) {
    AudioCapture *self = (AudioCapture *)userData;

    if (input && self->snimanje) {
      // posalji serveru
      self->posaljiAudio((const char *)input, frameCount * sizeof(float));
    }

    return paContinue;
  }

  static int reprodukcijaCallback(const void *input, void *output,
                                  unsigned long frameCount,
                                  const PaStreamCallbackTimeInfo *timeInfo,
                                  PaStreamCallbackFlags statusFlags,
                                  void *userData) {
    AudioCapture *self = (AudioCapture *)userData;
    float *out = (float *)output;

    memset(out, 0, frameCount * sizeof(float));

    self->audioMutex.lock();

    if (!self->audioRed.empty()) {
      std::vector<float> &audioData = self->audioRed.front();
      for (int i = 0; i < std::min((size_t)frameCount, audioData.size()); i++) {
        out[i] = audioData[i];
      }

      self->audioRed.pop();
    }
    self->audioMutex.unlock();
    return paContinue;
  }

  void posaljiAudio(const char *audioData, int velicina) {
    std::string paket;
    paket += static_cast<char>(CMD_AUDIO_DATA);
    paket += static_cast<char>(this->kanalId);
    paket.append(audioData, velicina);

    send(this->serverSocket, paket.c_str(), paket.size(), 0);
  }

public:
  AudioCapture()
      : snimanjeStream(nullptr), repordukcijaStream(nullptr), snimanje(false),
        reprodukcija(false), serverSocket(-1), kanalId(-1) {}

  void dodajAudioZaReprodukciju(const char *audioData, int velicina) {
    std::lock_guard<std::mutex> lock(audioMutex);

    std::vector<float> audio(velicina / sizeof(float));
    memcpy(audio.data(), audioData, velicina);

    audioRed.push(audio);
    if (audioRed.size() > 10)
      audioRed.pop();
  }

  bool initAudio() {
    PaError err = Pa_Initialize();
    if (err != paNoError) {
      std::cerr << "PortAudio inicijalizacija error" << Pa_GetErrorText(err)
                << std::endl;
      return false;
    }
    return true;
  };

  bool pokreniSnimanje(int serverSocket, int kanalId) {
    if (snimanje) {
      return false;
    }

    int brojUredaja = Pa_GetDeviceCount();
    if (brojUredaja < 1) {
      std::cout << "NEMA UREDAJA" << std::endl;
      return false;
    }

    this->serverSocket = serverSocket;
    this->kanalId = kanalId;

    PaError err = Pa_OpenDefaultStream(&snimanjeStream, 1, 0, paFloat32, 44100,
                                       256, snimanjeCallback, this);
    if (err != paNoError) {
      std::cerr << "PortAudio otvaranje snimanja: " << Pa_GetErrorText(err)
                << std::endl;

      return false;
    }

    err = Pa_OpenDefaultStream(&repordukcijaStream, 0, 1, paFloat32, 44100, 256,
                               reprodukcijaCallback, this);

    if (err != paNoError) {
      std::cerr << "PortAudio otvaranje reprodukcije: " << Pa_GetErrorText(err)
                << std::endl;

      Pa_CloseStream(snimanjeStream);
      return false;
    }
    this->snimanje = true;
    this->reprodukcija = true;

    err = Pa_StartStream(snimanjeStream);
    if (err != paNoError) {
      std::cerr << "Greska pri pokretanju snimanja: " << Pa_GetErrorText(err)
                << std::endl;

      this->snimanje = false;
      return false;
    }
    err = Pa_StartStream(repordukcijaStream);
    if (err != paNoError) {
      std::cerr << "Greska pri pokretanju reprodukcije: "
                << Pa_GetErrorText(err) << std::endl;

      this->reprodukcija = false;
      Pa_StopStream(snimanjeStream);
      return false;
    }

    std::cout << "Audio pokrenut (snimanje + reprodukcija)" << std::endl;

    return true;
  }

  void zaustaviSnimanje() {
    this->snimanje = false;
    this->reprodukcija = false;

    if (snimanjeStream) {
      Pa_StopStream(snimanjeStream);
      Pa_CloseStream(snimanjeStream);
      snimanjeStream = nullptr;
    }
    if (repordukcijaStream) {
      Pa_StopStream(repordukcijaStream);
      Pa_CloseStream(repordukcijaStream);
      repordukcijaStream = nullptr;
    }

    std::lock_guard<std::mutex> lock(audioMutex);

    while (!audioRed.empty()) {
      audioRed.pop();
    }

    std::cout << "Audio zaustavljen" << std::endl;
  }

  ~AudioCapture() {
    zaustaviSnimanje();
    Pa_Terminate();
  }
};

#endif // KLIJENT_AUDIO_H
