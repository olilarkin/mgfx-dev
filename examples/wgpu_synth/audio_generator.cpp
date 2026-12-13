#include "audio_generator.h"
#include <mgfx/mgfx_rtsan.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_init.h>
#include <algorithm>
#include <cstring>

namespace mgfx {

AudioGenerator::AudioGenerator() {
    // Embedded contexts initialize video only. Own an audio-subsystem reference
    // so the generator also works inside native hosts, and balance it at teardown.
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("AudioGenerator: Failed to initialize audio: %s", SDL_GetError());
        return;
    }
    audioInitialized_ = true;
    // Configure audio device spec
    deviceSpec_.freq = kSampleRate;
    deviceSpec_.format = SDL_AUDIO_F32;
    deviceSpec_.channels = kChannels;

    // Open audio device
    deviceId_ = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &deviceSpec_);
    if (!deviceId_) {
        SDL_Log("AudioGenerator: Failed to open audio device: %s", SDL_GetError());
        return;
    }

    // Create audio stream
    stream_ = SDL_CreateAudioStream(&deviceSpec_, &deviceSpec_);
    if (!stream_) {
        SDL_Log("AudioGenerator: Failed to create audio stream: %s", SDL_GetError());
        SDL_CloseAudioDevice(deviceId_);
        deviceId_ = 0;
        return;
    }

    // Bind stream to device
    if (!SDL_BindAudioStream(deviceId_, stream_)) {
        SDL_Log("AudioGenerator: Failed to bind audio stream: %s", SDL_GetError());
        SDL_DestroyAudioStream(stream_);
        SDL_CloseAudioDevice(deviceId_);
        stream_ = nullptr;
        deviceId_ = 0;
        return;
    }

    // Set callback for when device needs more data
    if (!SDL_SetAudioStreamGetCallback(stream_, audioCallback, this)) {
        SDL_Log("AudioGenerator: Failed to set audio callback: %s", SDL_GetError());
        SDL_DestroyAudioStream(stream_);
        SDL_CloseAudioDevice(deviceId_);
        stream_ = nullptr;
        deviceId_ = 0;
        return;
    }

    SDL_Log("AudioGenerator: Opened audio device (freq=%d, channels=%d)",
            deviceSpec_.freq, deviceSpec_.channels);
}

AudioGenerator::~AudioGenerator() {
    if (stream_) {
        SDL_DestroyAudioStream(stream_);
    }
    if (deviceId_) {
        SDL_CloseAudioDevice(deviceId_);
    }
    if (audioInitialized_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

size_t AudioGenerator::pushSamples(const float* stereoSamples, size_t frameCount) {
    return buffer_.pushBlock(stereoSamples, frameCount);
}

void SDLCALL AudioGenerator::audioCallback(void* userdata, SDL_AudioStream* /*stream*/,
                                            int additionalAmount, int /*totalAmount*/) {
    auto* self = static_cast<AudioGenerator*>(userdata);
    self->fillAudioBuffer(additionalAmount);
}

void AudioGenerator::fillAudioBuffer(int additionalAmount) {
    mgfx::ScopedRealtimeCheck rtsanCheck;
    int framesNeeded = additionalAmount / (sizeof(float) * kChannels);
    if (framesNeeded <= 0) return;
    framesNeeded = std::min(framesNeeded, static_cast<int>(kBufferCapacity));

    float vol = volume_.load();

    // Pop samples from ring buffer into pre-allocated output buffer
    size_t framesPopped = 0;
    for (int i = 0; i < framesNeeded; ++i) {
        float left, right;
        if (buffer_.pop(left, right)) {
            outputBuffer_[static_cast<size_t>(i) * 2] = left * vol;
            outputBuffer_[static_cast<size_t>(i) * 2 + 1] = right * vol;
            ++framesPopped;
        } else {
            // Buffer underrun - output silence
            outputBuffer_[static_cast<size_t>(i) * 2] = 0.0f;
            outputBuffer_[static_cast<size_t>(i) * 2 + 1] = 0.0f;
            underruns_.fetch_add(1, std::memory_order_relaxed);
        }
    }

    samplesPlayed_.fetch_add(framesPopped, std::memory_order_relaxed);

    // Put data into stream (SDL3 takes an internal lock here - suppress RTSan)
    {
        mgfx::ScopedRealtimeDisable suppress;
        SDL_PutAudioStreamData(stream_, outputBuffer_.data(),
                               framesNeeded * static_cast<int>(sizeof(float)) * kChannels);
    }
}

} // namespace mgfx
