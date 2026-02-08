#include "mgfx_sfx.h"
#include "mgfx_resources.h"
#include "mgfx_audio_decode.h"
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_log.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <vector>

namespace mgfx {

// ============================================================================
// SoundEffect Implementation
// ============================================================================

struct SoundEffect::Impl {
    std::vector<uint8_t> samples;  // Audio data in device format
    SDL_AudioSpec spec = {};       // Audio format info
    float duration = 0.0f;         // Duration in seconds

    bool valid() const { return !samples.empty(); }
};

SoundEffect::SoundEffect() : impl_(std::make_unique<Impl>()) {}

SoundEffect::~SoundEffect() = default;

SoundEffect::SoundEffect(SoundEffect&&) noexcept = default;
SoundEffect& SoundEffect::operator=(SoundEffect&&) noexcept = default;

bool SoundEffect::isValid() const {
    return impl_ && impl_->valid();
}

float SoundEffect::duration() const {
    return impl_ ? impl_->duration : 0.0f;
}

// ============================================================================
// SfxEngine Implementation
// ============================================================================

static constexpr int NUM_CHANNELS = 8;  // Support up to 8 simultaneous sounds

struct SfxEngine::Impl {
    SDL_AudioDeviceID deviceId = 0;
    SDL_AudioStream* channels[NUM_CHANNELS] = {};  // Multiple channels for overlapping
    int nextChannel = 0;
    SDL_AudioSpec deviceSpec = {};
    std::string error;
    float masterVolume = 1.0f;
    std::mutex mutex;

    Impl() {
        // Open default audio device with desired format
        deviceSpec.freq = 44100;
        deviceSpec.format = SDL_AUDIO_S16;
        deviceSpec.channels = 2;

        deviceId = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &deviceSpec);
        if (!deviceId) {
            error = std::string("Failed to open audio device: ") + SDL_GetError();
            SDL_Log("SfxEngine: %s", error.c_str());
            return;
        }

        // Create multiple audio streams for overlapping sounds
        for (int i = 0; i < NUM_CHANNELS; ++i) {
            channels[i] = SDL_CreateAudioStream(&deviceSpec, &deviceSpec);
            if (!channels[i]) {
                error = std::string("Failed to create audio stream: ") + SDL_GetError();
                SDL_Log("SfxEngine: %s", error.c_str());
                cleanup();
                return;
            }

            // Bind each stream to device - SDL3 mixes them automatically
            if (!SDL_BindAudioStream(deviceId, channels[i])) {
                error = std::string("Failed to bind audio stream: ") + SDL_GetError();
                SDL_Log("SfxEngine: %s", error.c_str());
                cleanup();
                return;
            }
        }

        SDL_Log("SfxEngine: Opened audio device (freq=%d, channels=%d, %d mixing channels)",
                deviceSpec.freq, deviceSpec.channels, NUM_CHANNELS);
    }

    void cleanup() {
        for (int i = 0; i < NUM_CHANNELS; ++i) {
            if (channels[i]) {
                SDL_DestroyAudioStream(channels[i]);
                channels[i] = nullptr;
            }
        }
        if (deviceId) {
            SDL_CloseAudioDevice(deviceId);
            deviceId = 0;
        }
    }

    ~Impl() {
        cleanup();
    }

    bool valid() const { return deviceId != 0 && channels[0] != nullptr; }

    // Load audio file and convert to device format
    std::unique_ptr<SoundEffect> loadAudio(const std::string& path) {
        // Read file into memory
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) {
            error = "Failed to open file: " + path;
            SDL_Log("SfxEngine: %s", error.c_str());
            return std::unique_ptr<SoundEffect>(new SoundEffect());
        }

        auto size = file.tellg();
        file.seekg(0);
        std::vector<uint8_t> fileData(static_cast<size_t>(size));
        file.read(reinterpret_cast<char*>(fileData.data()), size);

        // Get extension and decode
        std::filesystem::path filePath(path);
        std::string ext = filePath.extension().string();
        AudioData decoded = audio::decode(fileData.data(), fileData.size(), ext);
        if (!decoded.isValid()) {
            error = "Failed to decode audio: " + path;
            SDL_Log("SfxEngine: %s", error.c_str());
            return std::unique_ptr<SoundEffect>(new SoundEffect());
        }

        return loadFromAudioData(decoded);
    }

    // Load from pre-decoded AudioData
    std::unique_ptr<SoundEffect> loadFromAudioData(const AudioData& audio) {
        auto sfx = std::unique_ptr<SoundEffect>(new SoundEffect());

        if (!audio.isValid()) {
            error = "Invalid audio data";
            return sfx;
        }

        // Create source spec from AudioData (float32 PCM)
        SDL_AudioSpec srcSpec;
        srcSpec.freq = audio.sampleRate;
        srcSpec.format = SDL_AUDIO_F32;
        srcSpec.channels = audio.channels;

        // Create temporary audio stream to convert to device format
        SDL_AudioStream* convertStream = SDL_CreateAudioStream(&srcSpec, &deviceSpec);
        if (!convertStream) {
            error = std::string("Failed to create conversion stream: ") + SDL_GetError();
            SDL_Log("SfxEngine: %s", error.c_str());
            return sfx;
        }

        // Put source data into stream
        int dataSize = static_cast<int>(audio.samples.size() * sizeof(float));
        if (!SDL_PutAudioStreamData(convertStream, audio.samples.data(), dataSize)) {
            error = std::string("Failed to put audio data: ") + SDL_GetError();
            SDL_Log("SfxEngine: %s", error.c_str());
            SDL_DestroyAudioStream(convertStream);
            return sfx;
        }

        // Flush to signal end of input
        SDL_FlushAudioStream(convertStream);

        // Get converted data
        int available = SDL_GetAudioStreamAvailable(convertStream);
        if (available > 0) {
            sfx->impl_->samples.resize(static_cast<size_t>(available));
            SDL_GetAudioStreamData(convertStream, sfx->impl_->samples.data(), available);
            sfx->impl_->spec = deviceSpec;
            sfx->impl_->duration = audio.duration;

            SDL_Log("SfxEngine: Loaded audio data (%.2fs, %zu bytes)",
                    sfx->impl_->duration, sfx->impl_->samples.size());
        }

        SDL_DestroyAudioStream(convertStream);
        return sfx;
    }

    void play(SoundEffect* sfx, float volume) {
        if (!sfx || !sfx->isValid() || !valid()) return;

        std::lock_guard<std::mutex> lock(mutex);

        // Use round-robin channel selection for overlapping sounds
        SDL_AudioStream* stream = channels[nextChannel];
        nextChannel = (nextChannel + 1) % NUM_CHANNELS;

        // Clear any existing audio in this channel for immediate playback
        SDL_ClearAudioStream(stream);

        const auto& samples = sfx->impl_->samples;
        float vol = volume * masterVolume;

        if (std::abs(vol - 1.0f) < 0.001f) {
            // No volume adjustment needed - queue directly
            SDL_PutAudioStreamData(stream, samples.data(), static_cast<int>(samples.size()));
        } else {
            // Apply volume adjustment
            std::vector<int16_t> adjusted(samples.size() / 2);
            const int16_t* src = reinterpret_cast<const int16_t*>(samples.data());
            for (size_t i = 0; i < adjusted.size(); ++i) {
                adjusted[i] = static_cast<int16_t>(
                    std::clamp(static_cast<float>(src[i]) * vol, -32768.0f, 32767.0f)
                );
            }
            SDL_PutAudioStreamData(stream, adjusted.data(), static_cast<int>(adjusted.size() * 2));
        }
    }

    void stopAll() {
        std::lock_guard<std::mutex> lock(mutex);
        for (int i = 0; i < NUM_CHANNELS; ++i) {
            if (channels[i]) {
                SDL_ClearAudioStream(channels[i]);
            }
        }
    }
};

SfxEngine::SfxEngine() : impl_(std::make_unique<Impl>()) {}

SfxEngine::~SfxEngine() = default;

SfxEngine::SfxEngine(SfxEngine&&) noexcept = default;
SfxEngine& SfxEngine::operator=(SfxEngine&&) noexcept = default;

bool SfxEngine::isValid() const {
    return impl_ && impl_->valid();
}

std::unique_ptr<SoundEffect> SfxEngine::loadAudio(const std::string& path) {
    if (!impl_) {
        return std::unique_ptr<SoundEffect>(new SoundEffect());
    }
    return impl_->loadAudio(path);
}

std::unique_ptr<SoundEffect> SfxEngine::loadAudio(ResourceManager& resources, std::string_view path) {
    if (!impl_) {
        return std::unique_ptr<SoundEffect>(new SoundEffect());
    }

    // Load and decode audio via ResourceManager
    AudioData audio = resources.loadAudio(path);
    if (!audio.isValid()) {
        impl_->error = std::string("Failed to load audio: ") + std::string(path);
        return std::unique_ptr<SoundEffect>(new SoundEffect());
    }

    return impl_->loadFromAudioData(audio);
}

std::unique_ptr<SoundEffect> SfxEngine::loadFromAudioData(const AudioData& audio) {
    if (!impl_) {
        return std::unique_ptr<SoundEffect>(new SoundEffect());
    }
    return impl_->loadFromAudioData(audio);
}

void SfxEngine::play(SoundEffect* sfx, float volume) {
    if (impl_) impl_->play(sfx, volume);
}

void SfxEngine::setMasterVolume(float volume) {
    if (impl_) impl_->masterVolume = std::clamp(volume, 0.0f, 1.0f);
}

float SfxEngine::masterVolume() const {
    return impl_ ? impl_->masterVolume : 0.0f;
}

void SfxEngine::stopAll() {
    if (impl_) impl_->stopAll();
}

std::string SfxEngine::lastError() const {
    return impl_ ? impl_->error : "Not initialized";
}

} // namespace mgfx
