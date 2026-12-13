#include "mgfx_player.h"
#include "mgfx_audio_decode.h"
#include "mgfx_resources.h"
#include "mgfx_rtsan.h"
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_log.h>
#include <algorithm>
#include <atomic>
#include <climits>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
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

    // SDL already holds the stream lock during fillAudioBuffer.
    SampleCallback activeCallback;
    bool invokingCallback = false;

    // Pre-allocated audio buffers (sized once at init, reused every callback)
    static constexpr size_t kMaxFramesPerCallback = 4096;
    std::vector<float> outputBuffer;
    std::vector<float> callbackBuffer;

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

        // Pre-allocate audio buffers to avoid allocation on audio thread
        outputBuffer.resize(kMaxFramesPerCallback * static_cast<size_t>(deviceSpec.channels));
        callbackBuffer.resize(kMaxFramesPerCallback * 2);  // Max 2 source channels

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

    bool resetForLoad() {
        if (!valid()) return false;
        // SDL holds the stream lock while filling audio. Wait for any reader
        // that already saw playing=true before replacing its sample storage.
        if (!SDL_LockAudioStream(stream)) {
            error = SDL_GetError();
            return false;
        }
        playing.store(false);
        SDL_UnlockAudioStream(stream);

        // Future callbacks exit before touching samples until play() publishes
        // the new buffer. Keep file I/O and resampling outside the stream lock.
        paused.store(false);
        playPosition.store(0);
        samples.clear();
        sourceChannels = 0;
        sourceSampleRate = 0;
        sourceDuration = 0.0f;
        return true;
    }

    bool loadAudio(const std::string& path) {
        if (!resetForLoad()) return false;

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

        return installAudio(decoded, path);
    }

    bool loadFromAudioData(const AudioData& audio, const std::string& pathForLog = "<AudioData>") {
        return resetForLoad() && installAudio(audio, pathForLog);
    }

    bool installAudio(const AudioData& audio, const std::string& pathForLog) {
        if (!audio.isValid()) {
            error = "Invalid audio data";
            return false;
        }

        if (audio.channels > 2 || audio.samples.size() % audio.channels != 0) {
            error = "Expected complete mono or stereo frames";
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

            const bool ok = audio.samples.size() <= INT_MAX / sizeof(float) &&
                SDL_PutAudioStreamData(resampleStream, audio.samples.data(),
                                       static_cast<int>(audio.samples.size() * sizeof(float))) &&
                SDL_FlushAudioStream(resampleStream);
            const int available = ok ? SDL_GetAudioStreamAvailable(resampleStream) : 0;
            if (available > 0) samples.resize(static_cast<size_t>(available) / sizeof(float));
            const bool complete = available > 0 && available % (audio.channels * sizeof(float)) == 0 &&
                SDL_GetAudioStreamData(resampleStream, samples.data(), available) == available;
            SDL_DestroyAudioStream(resampleStream);
            if (!complete) {
                samples.clear();
                error = "Failed to resample complete audio frames";
                return false;
            }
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

    void fillAudioBuffer(SDL_AudioStream* audioStream, int additionalAmount) {
        ScopedRealtimeCheck rtsanCheck;
        if (!playing.load() || samples.empty()) {
            return;  // Not playing or no data
        }

        int bytesNeeded = additionalAmount;
        int framesNeeded = bytesNeeded / static_cast<int>(sizeof(float) * deviceSpec.channels);
        framesNeeded = std::min(framesNeeded, static_cast<int>(kMaxFramesPerCallback));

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

            // Write to pre-allocated output buffer (always stereo for device)
            size_t outIdx = static_cast<size_t>(framesWritten) * deviceSpec.channels;
            outputBuffer[outIdx] = left;
            if (deviceSpec.channels > 1) {
                outputBuffer[outIdx + 1] = right;
            }

            pos++;
            framesWritten++;
        }

        playPosition.store(pos);

        if (activeCallback && framesWritten > 0) {
            // Reformat into pre-allocated callback buffer (interleaved, source channels)
            for (int i = 0; i < framesWritten; ++i) {
                size_t outIdx = static_cast<size_t>(i) * deviceSpec.channels;
                size_t cbIdx = static_cast<size_t>(i) * sourceChannels;
                callbackBuffer[cbIdx] = outputBuffer[outIdx];
                if (sourceChannels > 1) {
                    callbackBuffer[cbIdx + 1] = (deviceSpec.channels > 1)
                        ? outputBuffer[outIdx + 1] : outputBuffer[outIdx];
                }
            }
            invokingCallback = true;
            activeCallback(callbackBuffer.data(), static_cast<size_t>(framesWritten), sourceChannels);
            invokingCallback = false;
        }

        // Put data into stream for playback (SDL3 takes an internal lock here - suppress RTSan)
        if (framesWritten > 0) {
            ScopedRealtimeDisable suppress;
            SDL_PutAudioStreamData(audioStream, outputBuffer.data(),
                                   framesWritten * static_cast<int>(sizeof(float)) * deviceSpec.channels);
        }
    }
};

AudioPlayer::AudioPlayer() : impl_(std::make_unique<Impl>()) {}
AudioPlayer::~AudioPlayer() = default;

bool AudioPlayer::isValid() const {
    return impl_ && impl_->valid();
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
    if (!impl_ || !impl_->valid() || !SDL_LockAudioStream(impl_->stream)) return;
    // SDL's recursive lock also admits reentry from the callback itself.
    if (!impl_->invokingCallback) impl_->activeCallback.swap(cb);
    SDL_UnlockAudioStream(impl_->stream);
    // The old callable is destroyed here on the caller's thread, outside the lock.
}

std::string AudioPlayer::lastError() const {
    return impl_ ? impl_->error : "Not initialized";
}

} // namespace mgfx
