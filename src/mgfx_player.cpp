#include "mgfx_player.h"
#include "mgfx_audio_decode.h"
#include "mgfx_resources.h"
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_log.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <vector>

namespace mgfx {

// ============================================================================
// AudioPlayer Implementation
// ============================================================================

struct AudioPlayer::Impl {
    // Audio device and stream
    SDL_AudioDeviceID deviceId = 0;
    SDL_AudioStream* stream = nullptr;
    SDL_AudioSpec deviceSpec = {};

    // Loaded audio data (converted to float32)
    std::vector<float> samples;
    int sourceChannels = 0;
    int sourceSampleRate = 0;
    float sourceDuration = 0.0f;

    // Playback state
    std::atomic<size_t> playPosition{0};  // Position in samples (per channel)
    std::atomic<bool> playing{false};
    std::atomic<bool> paused{false};
    std::atomic<bool> looping{false};
    std::atomic<float> volume{1.0f};

    // Callback
    SampleCallback sampleCallback;
    std::mutex callbackMutex;

    // Error tracking
    std::string error;

    Impl() {
        // Open audio device with float32 format for easy processing
        deviceSpec.freq = 44100;
        deviceSpec.format = SDL_AUDIO_F32;
        deviceSpec.channels = 2;

        deviceId = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &deviceSpec);
        if (!deviceId) {
            error = std::string("Failed to open audio device: ") + SDL_GetError();
            SDL_Log("AudioPlayer: %s", error.c_str());
            return;
        }

        // Create audio stream for playback
        stream = SDL_CreateAudioStream(&deviceSpec, &deviceSpec);
        if (!stream) {
            error = std::string("Failed to create audio stream: ") + SDL_GetError();
            SDL_Log("AudioPlayer: %s", error.c_str());
            cleanup();
            return;
        }

        // Bind stream to device
        if (!SDL_BindAudioStream(deviceId, stream)) {
            error = std::string("Failed to bind audio stream: ") + SDL_GetError();
            SDL_Log("AudioPlayer: %s", error.c_str());
            cleanup();
            return;
        }

        // Set up callback for when device needs more data
        if (!SDL_SetAudioStreamGetCallback(stream, audioCallback, this)) {
            error = std::string("Failed to set audio callback: ") + SDL_GetError();
            SDL_Log("AudioPlayer: %s", error.c_str());
            cleanup();
            return;
        }

        SDL_Log("AudioPlayer: Opened audio device (freq=%d, channels=%d, format=F32)",
                deviceSpec.freq, deviceSpec.channels);
    }

    void cleanup() {
        if (stream) {
            SDL_DestroyAudioStream(stream);
            stream = nullptr;
        }
        if (deviceId) {
            SDL_CloseAudioDevice(deviceId);
            deviceId = 0;
        }
    }

    ~Impl() {
        cleanup();
    }

    bool valid() const { return deviceId != 0 && stream != nullptr; }

    bool loadWAV(const std::string& path) {
        if (!valid()) return false;

        // Stop any current playback
        playing.store(false);
        paused.store(false);
        playPosition.store(0);

        // Clear existing samples
        samples.clear();
        sourceChannels = 0;
        sourceSampleRate = 0;
        sourceDuration = 0.0f;

        // Load WAV file
        SDL_AudioSpec wavSpec;
        uint8_t* wavData = nullptr;
        uint32_t wavLen = 0;

        if (!SDL_LoadWAV(path.c_str(), &wavSpec, &wavData, &wavLen)) {
            error = std::string("Failed to load WAV: ") + SDL_GetError();
            SDL_Log("AudioPlayer: %s", error.c_str());
            return false;
        }

        // Store source info
        sourceChannels = wavSpec.channels;
        sourceSampleRate = wavSpec.freq;

        // Create conversion stream to convert to device format (float32, device rate)
        SDL_AudioSpec targetSpec = deviceSpec;
        targetSpec.channels = wavSpec.channels;  // Keep original channel count

        SDL_AudioStream* convertStream = SDL_CreateAudioStream(&wavSpec, &targetSpec);
        if (!convertStream) {
            error = std::string("Failed to create conversion stream: ") + SDL_GetError();
            SDL_Log("AudioPlayer: %s", error.c_str());
            SDL_free(wavData);
            return false;
        }

        // Put source data and flush
        if (!SDL_PutAudioStreamData(convertStream, wavData, static_cast<int>(wavLen))) {
            error = std::string("Failed to convert audio: ") + SDL_GetError();
            SDL_Log("AudioPlayer: %s", error.c_str());
            SDL_DestroyAudioStream(convertStream);
            SDL_free(wavData);
            return false;
        }
        SDL_FlushAudioStream(convertStream);

        // Get converted data
        int available = SDL_GetAudioStreamAvailable(convertStream);
        if (available > 0) {
            size_t numFloats = static_cast<size_t>(available) / sizeof(float);
            samples.resize(numFloats);
            SDL_GetAudioStreamData(convertStream, samples.data(), available);

            // Calculate duration
            size_t totalFrames = numFloats / sourceChannels;
            sourceDuration = static_cast<float>(totalFrames) / static_cast<float>(deviceSpec.freq);

            SDL_Log("AudioPlayer: Loaded %s (%.2fs, %d channels, %zu samples)",
                    path.c_str(), sourceDuration, sourceChannels, numFloats);
        }

        SDL_DestroyAudioStream(convertStream);
        SDL_free(wavData);
        return !samples.empty();
    }

    bool loadAudio(const std::string& path) {
        if (!valid()) return false;

        // Stop any current playback
        playing.store(false);
        paused.store(false);
        playPosition.store(0);

        // Clear existing samples
        samples.clear();
        sourceChannels = 0;
        sourceSampleRate = 0;
        sourceDuration = 0.0f;

        // Get file extension
        std::filesystem::path filePath(path);
        std::string ext = filePath.extension().string();

        // Read file into memory
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) {
            error = "Failed to open file: " + path;
            SDL_Log("AudioPlayer: %s", error.c_str());
            return false;
        }

        auto size = file.tellg();
        file.seekg(0);
        std::vector<uint8_t> fileData(static_cast<size_t>(size));
        file.read(reinterpret_cast<char*>(fileData.data()), size);

        // Decode audio
        AudioData decoded = audio::decode(fileData.data(), fileData.size(), ext);
        if (!decoded.isValid()) {
            error = "Failed to decode audio: " + path;
            SDL_Log("AudioPlayer: %s", error.c_str());
            return false;
        }

        return loadFromAudioData(decoded, path);
    }

    bool loadFromAudioData(const AudioData& audio, const std::string& pathForLog = "<AudioData>") {
        if (!valid()) return false;

        // Stop any current playback
        playing.store(false);
        paused.store(false);
        playPosition.store(0);

        // Clear existing samples
        samples.clear();
        sourceChannels = 0;
        sourceSampleRate = 0;
        sourceDuration = 0.0f;

        if (!audio.isValid()) {
            error = "Invalid audio data";
            return false;
        }

        // Store source info
        sourceChannels = audio.channels;
        sourceSampleRate = audio.sampleRate;

        // Resample to device rate if needed
        if (audio.sampleRate != deviceSpec.freq) {
            SDL_AudioSpec srcSpec = {};
            srcSpec.format = SDL_AUDIO_F32;
            srcSpec.channels = audio.channels;
            srcSpec.freq = audio.sampleRate;

            SDL_AudioSpec dstSpec = srcSpec;
            dstSpec.freq = deviceSpec.freq;

            SDL_AudioStream* resampleStream = SDL_CreateAudioStream(&srcSpec, &dstSpec);
            if (!resampleStream) {
                error = "Failed to create resample stream: " + std::string(SDL_GetError());
                SDL_Log("AudioPlayer: %s", error.c_str());
                return false;
            }

            SDL_PutAudioStreamData(resampleStream, audio.samples.data(),
                                   static_cast<int>(audio.samples.size() * sizeof(float)));
            SDL_FlushAudioStream(resampleStream);

            int available = SDL_GetAudioStreamAvailable(resampleStream);
            if (available > 0) {
                samples.resize(static_cast<size_t>(available) / sizeof(float));
                SDL_GetAudioStreamData(resampleStream, samples.data(), available);
            }
            SDL_DestroyAudioStream(resampleStream);
        } else {
            samples = audio.samples;
        }

        // Calculate duration
        size_t totalFrames = samples.size() / sourceChannels;
        sourceDuration = static_cast<float>(totalFrames) / static_cast<float>(deviceSpec.freq);

        SDL_Log("AudioPlayer: Loaded %s (%.2fs, %d channels, %zu samples)",
                pathForLog.c_str(), sourceDuration, sourceChannels, samples.size());

        return !samples.empty();
    }

    // SDL audio callback - called when device needs more data
    static void SDLCALL audioCallback(void* userdata, SDL_AudioStream* stream,
                                       int additionalAmount, int /*totalAmount*/) {
        auto* impl = static_cast<Impl*>(userdata);
        impl->fillAudioBuffer(stream, additionalAmount);
    }

    void fillAudioBuffer(SDL_AudioStream* /*stream*/, int additionalAmount) {
        if (!playing.load() || samples.empty()) {
            return;  // Not playing or no data
        }

        int bytesNeeded = additionalAmount;
        int framesNeeded = bytesNeeded / (sizeof(float) * deviceSpec.channels);

        // Temporary buffer for output (device channels, e.g., stereo)
        std::vector<float> outputBuffer(static_cast<size_t>(framesNeeded * deviceSpec.channels));

        size_t pos = playPosition.load();
        size_t totalFrames = samples.size() / sourceChannels;
        float vol = volume.load();
        int framesWritten = 0;

        while (framesWritten < framesNeeded) {
            if (pos >= totalFrames) {
                if (looping.load()) {
                    pos = 0;
                } else {
                    // End of file - stop playback
                    playing.store(false);
                    break;
                }
            }

            // Get source sample(s)
            size_t srcIdx = pos * sourceChannels;
            float left = samples[srcIdx] * vol;
            float right = (sourceChannels > 1) ? samples[srcIdx + 1] * vol : left;

            // Write to output buffer (always stereo for device)
            size_t outIdx = static_cast<size_t>(framesWritten) * deviceSpec.channels;
            outputBuffer[outIdx] = left;
            if (deviceSpec.channels > 1) {
                outputBuffer[outIdx + 1] = right;
            }

            pos++;
            framesWritten++;
        }

        playPosition.store(pos);

        // Send to callback if set (for visualization)
        {
            std::lock_guard<std::mutex> lock(callbackMutex);
            if (sampleCallback && framesWritten > 0) {
                // Convert to source-like format for callback (interleaved, source channels)
                std::vector<float> callbackBuffer(static_cast<size_t>(framesWritten * sourceChannels));
                for (int i = 0; i < framesWritten; ++i) {
                    size_t outIdx = static_cast<size_t>(i) * deviceSpec.channels;
                    size_t cbIdx = static_cast<size_t>(i) * sourceChannels;
                    callbackBuffer[cbIdx] = outputBuffer[outIdx];
                    if (sourceChannels > 1) {
                        callbackBuffer[cbIdx + 1] = (deviceSpec.channels > 1)
                            ? outputBuffer[outIdx + 1] : outputBuffer[outIdx];
                    }
                }
                sampleCallback(callbackBuffer.data(), static_cast<size_t>(framesWritten), sourceChannels);
            }
        }

        // Put data into stream for playback
        if (framesWritten > 0) {
            SDL_PutAudioStreamData(stream, outputBuffer.data(),
                                   framesWritten * static_cast<int>(sizeof(float)) * deviceSpec.channels);
        }
    }
};

AudioPlayer::AudioPlayer() : impl_(std::make_unique<Impl>()) {}
AudioPlayer::~AudioPlayer() = default;

bool AudioPlayer::isValid() const {
    return impl_ && impl_->valid();
}

bool AudioPlayer::loadWAV(const std::string& path) {
    if (!impl_) return false;
    return impl_->loadWAV(path);
}

bool AudioPlayer::loadAudio(const std::string& path) {
    if (!impl_) return false;
    return impl_->loadAudio(path);
}

bool AudioPlayer::loadAudio(ResourceManager& resources, std::string_view path) {
    if (!impl_) return false;

    // Load and decode audio via ResourceManager
    AudioData audio = resources.loadAudio(path);
    if (!audio.isValid()) {
        impl_->error = std::string("Failed to load audio: ") + std::string(path);
        return false;
    }

    return impl_->loadFromAudioData(audio, std::string(path));
}

bool AudioPlayer::loadFromAudioData(const AudioData& audio) {
    if (!impl_) return false;
    return impl_->loadFromAudioData(audio);
}

bool AudioPlayer::isLoaded() const {
    return impl_ && !impl_->samples.empty();
}

void AudioPlayer::play() {
    if (!impl_ || impl_->samples.empty()) return;
    impl_->paused.store(false);
    impl_->playing.store(true);
}

void AudioPlayer::pause() {
    if (!impl_) return;
    impl_->paused.store(true);
    impl_->playing.store(false);
}

void AudioPlayer::stop() {
    if (!impl_) return;
    impl_->playing.store(false);
    impl_->paused.store(false);
    impl_->playPosition.store(0);
}

bool AudioPlayer::isPlaying() const {
    return impl_ && impl_->playing.load();
}

bool AudioPlayer::isPaused() const {
    return impl_ && impl_->paused.load() && impl_->playPosition.load() > 0;
}

void AudioPlayer::setVolume(float vol) {
    if (impl_) impl_->volume.store(std::clamp(vol, 0.0f, 1.0f));
}

float AudioPlayer::volume() const {
    return impl_ ? impl_->volume.load() : 0.0f;
}

void AudioPlayer::setLooping(bool loop) {
    if (impl_) impl_->looping.store(loop);
}

bool AudioPlayer::isLooping() const {
    return impl_ && impl_->looping.load();
}

float AudioPlayer::duration() const {
    return impl_ ? impl_->sourceDuration : 0.0f;
}

float AudioPlayer::position() const {
    if (!impl_ || impl_->samples.empty()) return 0.0f;
    size_t pos = impl_->playPosition.load();
    return static_cast<float>(pos) / static_cast<float>(impl_->deviceSpec.freq);
}

void AudioPlayer::seek(float seconds) {
    if (!impl_ || impl_->samples.empty()) return;
    size_t totalFrames = impl_->samples.size() / impl_->sourceChannels;
    size_t targetFrame = static_cast<size_t>(seconds * impl_->deviceSpec.freq);
    impl_->playPosition.store(std::min(targetFrame, totalFrames));
}

int AudioPlayer::channels() const {
    return impl_ ? impl_->sourceChannels : 0;
}

int AudioPlayer::sampleRate() const {
    return impl_ ? impl_->sourceSampleRate : 0;
}

void AudioPlayer::setSampleCallback(SampleCallback cb) {
    if (!impl_) return;
    std::lock_guard<std::mutex> lock(impl_->callbackMutex);
    impl_->sampleCallback = std::move(cb);
}

std::string AudioPlayer::lastError() const {
    return impl_ ? impl_->error : "Not initialized";
}

} // namespace mgfx
