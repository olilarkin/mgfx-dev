#include "mgfx_chuck.h"
#include "chuck.h"
#include "chuck_globals.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_log.h>
#include <cstring>
#include <cstdio>

namespace mgfx {

// ============================================================================
// Chuck Implementation
// ============================================================================

struct Chuck::Impl {
    ChuckConfig config;
    ::ChucK* chuck = nullptr;
    ChuckSyncData syncData;
    std::string error;

    // SDL3 audio
    SDL_AudioDeviceID deviceId = 0;
    SDL_AudioStream* stream = nullptr;
    bool running = false;

    // Audio buffers for offline mode
    std::vector<float> outputBuffer;

    Impl(const ChuckConfig& cfg) : config(cfg) {
        // Create ChucK instance
        chuck = new ::ChucK();

        // Set parameters
        chuck->setParam(CHUCK_PARAM_SAMPLE_RATE, config.sampleRate);
        chuck->setParam(CHUCK_PARAM_INPUT_CHANNELS, config.inputChannels);
        chuck->setParam(CHUCK_PARAM_OUTPUT_CHANNELS, config.outputChannels);
        chuck->setParam(CHUCK_PARAM_VM_HALT, config.vmHalt ? TRUE : FALSE);
        chuck->setParam(CHUCK_PARAM_IS_REALTIME_AUDIO_HINT, config.realtime ? TRUE : FALSE);

        // Initialize ChucK
        if (!chuck->init()) {
            error = "Failed to initialize ChucK";
            SDL_Log("Chuck: %s", error.c_str());
            return;
        }

        // Start the VM
        if (!chuck->start()) {
            error = "Failed to start ChucK VM";
            SDL_Log("Chuck: %s", error.c_str());
            return;
        }

        SDL_Log("Chuck: Initialized (sample_rate=%d, channels=%d, realtime=%s)",
                config.sampleRate, config.outputChannels,
                config.realtime ? "true" : "false");
    }

    ~Impl() {
        stopAudio();
        if (chuck) {
            delete chuck;
            chuck = nullptr;
        }
    }

    bool valid() const { return chuck != nullptr && error.empty(); }

    bool startAudio() {
        if (!valid() || !config.realtime) return false;
        if (running) return true;

        // Initialize SDL audio subsystem if needed
        if (!(SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO)) {
            if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
                error = std::string("Failed to initialize SDL audio: ") + SDL_GetError();
                SDL_Log("Chuck: %s", error.c_str());
                return false;
            }
        }

        // Create audio spec
        SDL_AudioSpec spec;
        spec.freq = config.sampleRate;
        spec.format = SDL_AUDIO_F32;
        spec.channels = config.outputChannels;

        // Open audio device
        deviceId = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
        if (!deviceId) {
            error = std::string("Failed to open audio device: ") + SDL_GetError();
            SDL_Log("Chuck: %s", error.c_str());
            return false;
        }

        // Create audio stream with callback
        stream = SDL_CreateAudioStream(&spec, &spec);
        if (!stream) {
            error = std::string("Failed to create audio stream: ") + SDL_GetError();
            SDL_Log("Chuck: %s", error.c_str());
            SDL_CloseAudioDevice(deviceId);
            deviceId = 0;
            return false;
        }

        // Set callback for pull-based streaming
        if (!SDL_SetAudioStreamGetCallback(stream, audioCallback, this)) {
            error = std::string("Failed to set audio callback: ") + SDL_GetError();
            SDL_Log("Chuck: %s", error.c_str());
            SDL_DestroyAudioStream(stream);
            stream = nullptr;
            SDL_CloseAudioDevice(deviceId);
            deviceId = 0;
            return false;
        }

        // Bind stream to device
        if (!SDL_BindAudioStream(deviceId, stream)) {
            error = std::string("Failed to bind audio stream: ") + SDL_GetError();
            SDL_Log("Chuck: %s", error.c_str());
            SDL_DestroyAudioStream(stream);
            stream = nullptr;
            SDL_CloseAudioDevice(deviceId);
            deviceId = 0;
            return false;
        }

        // Allocate output buffer
        outputBuffer.resize(static_cast<size_t>(config.bufferSize * config.outputChannels));

        running = true;
        SDL_Log("Chuck: Audio started");
        return true;
    }

    void stopAudio() {
        if (!running) return;

        running = false;

        if (stream) {
            SDL_DestroyAudioStream(stream);
            stream = nullptr;
        }

        if (deviceId) {
            SDL_CloseAudioDevice(deviceId);
            deviceId = 0;
        }

        SDL_Log("Chuck: Audio stopped");
    }

    static void SDLCALL audioCallback(void* userdata, SDL_AudioStream* sdlStream,
                                      int additionalAmount, int /*totalAmount*/) {
        auto* impl = static_cast<Impl*>(userdata);
        if (!impl->chuck || !impl->running) return;

        int channels = impl->config.outputChannels;
        int frames = additionalAmount / (static_cast<int>(sizeof(float)) * channels);

        // Ensure buffer is large enough
        size_t neededSize = static_cast<size_t>(frames * channels);
        if (impl->outputBuffer.size() < neededSize) {
            impl->outputBuffer.resize(neededSize);
        }

        // Clear output buffer
        std::memset(impl->outputBuffer.data(), 0, neededSize * sizeof(float));

        // Run ChucK (SAMPLE is double by default in ChucK)
        // We need to convert if SAMPLE != float
        if constexpr (sizeof(SAMPLE) == sizeof(float)) {
            impl->chuck->run(nullptr, reinterpret_cast<SAMPLE*>(impl->outputBuffer.data()), frames);
        } else {
            // ChucK uses double, we need float
            std::vector<SAMPLE> tempBuffer(neededSize);
            impl->chuck->run(nullptr, tempBuffer.data(), frames);
            for (size_t i = 0; i < neededSize; ++i) {
                impl->outputBuffer[i] = static_cast<float>(tempBuffer[i]);
            }
        }

        // Update sync data
        impl->updateSyncData();

        // Put audio data to stream
        SDL_PutAudioStreamData(sdlStream, impl->outputBuffer.data(), additionalAmount);
    }

    void updateSyncData() {
        if (!chuck || !chuck->globals()) return;

        // Update sample position
        uint64_t newSamplePos = syncData.samplePos.load() + static_cast<uint64_t>(config.bufferSize);
        syncData.samplePos.store(newSamplePos);

        // Update time based on sample position
        double time = static_cast<double>(newSamplePos) / static_cast<double>(config.sampleRate);
        syncData.time.store(time);

        // Try to read sync globals from Chuck (if they exist)
        // These are optional - Chuck code can define them for visual sync
        auto* globals = chuck->globals();

        // Read BPM (default 120)
        t_CKFLOAT bpm = globals->get_global_float_value("gBPM");
        if (bpm > 0) {
            syncData.bpm.store(static_cast<float>(bpm));
        }

        // Read beat
        t_CKFLOAT beat = globals->get_global_float_value("gBeat");
        syncData.beat.store(static_cast<float>(beat));

        // Read bar
        t_CKINT bar = globals->get_global_int_value("gBar");
        syncData.bar.store(static_cast<int>(bar));

        // Read phase
        t_CKFLOAT phase = globals->get_global_float_value("gPhase");
        syncData.phase.store(static_cast<float>(phase));
    }

    std::vector<float> advanceFrame(int fps) {
        if (!valid() || fps <= 0) return {};

        // Calculate samples per frame: sample_rate / fps
        size_t samplesPerFrame = static_cast<size_t>(config.sampleRate) / static_cast<size_t>(fps);
        return advanceSamples(samplesPerFrame);
    }

    std::vector<float> advanceSamples(size_t numSamples) {
        if (!valid() || numSamples == 0) return {};

        size_t totalSamples = numSamples * static_cast<size_t>(config.outputChannels);
        std::vector<float> output(totalSamples);

        // Run ChucK
        if constexpr (sizeof(SAMPLE) == sizeof(float)) {
            chuck->run(nullptr, reinterpret_cast<SAMPLE*>(output.data()), static_cast<int>(numSamples));
        } else {
            std::vector<SAMPLE> tempBuffer(totalSamples);
            chuck->run(nullptr, tempBuffer.data(), static_cast<int>(numSamples));
            for (size_t i = 0; i < totalSamples; ++i) {
                output[i] = static_cast<float>(tempBuffer[i]);
            }
        }

        // Update sample position
        uint64_t newSamplePos = syncData.samplePos.load() + numSamples;
        syncData.samplePos.store(newSamplePos);

        // Update time
        double time = static_cast<double>(newSamplePos) / static_cast<double>(config.sampleRate);
        syncData.time.store(time);

        // Update sync data from Chuck globals
        updateSyncData();

        return output;
    }
};

Chuck::Chuck(const ChuckConfig& config) : impl_(std::make_unique<Impl>(config)) {}

Chuck::~Chuck() = default;

Chuck::Chuck(Chuck&&) noexcept = default;
Chuck& Chuck::operator=(Chuck&&) noexcept = default;

bool Chuck::isValid() const {
    return impl_ && impl_->valid();
}

int Chuck::sampleRate() const {
    return impl_ ? impl_->config.sampleRate : 0;
}

int Chuck::outputChannels() const {
    return impl_ ? impl_->config.outputChannels : 0;
}

bool Chuck::compileCode(const std::string& code, const std::string& args) {
    if (!impl_ || !impl_->chuck) return false;

    if (!impl_->chuck->compileCode(code, args, 1, TRUE)) {
        impl_->error = "Failed to compile Chuck code";
        return false;
    }
    return true;
}

bool Chuck::compileFile(const std::string& path, const std::string& args) {
    if (!impl_ || !impl_->chuck) return false;

    if (!impl_->chuck->compileFile(path, args, 1, TRUE)) {
        impl_->error = "Failed to compile Chuck file: " + path;
        return false;
    }
    return true;
}

void Chuck::removeAllShreds() {
    if (impl_ && impl_->chuck) {
        impl_->chuck->removeAllShreds();
    }
}

bool Chuck::start() {
    return impl_ ? impl_->startAudio() : false;
}

void Chuck::stop() {
    if (impl_) impl_->stopAudio();
}

bool Chuck::isRunning() const {
    return impl_ ? impl_->running : false;
}

std::vector<float> Chuck::advanceFrame(int fps) {
    return impl_ ? impl_->advanceFrame(fps) : std::vector<float>{};
}

std::vector<float> Chuck::advanceSamples(size_t numSamples) {
    return impl_ ? impl_->advanceSamples(numSamples) : std::vector<float>{};
}

const ChuckSyncData& Chuck::syncData() const {
    static ChuckSyncData empty;
    return impl_ ? impl_->syncData : empty;
}

bool Chuck::setGlobalFloat(const std::string& name, float value) {
    if (!impl_ || !impl_->chuck || !impl_->chuck->globals()) return false;
    return impl_->chuck->globals()->setGlobalFloat(name.c_str(), static_cast<t_CKFLOAT>(value));
}

float Chuck::getGlobalFloat(const std::string& name) {
    if (!impl_ || !impl_->chuck || !impl_->chuck->globals()) return 0.0f;
    return static_cast<float>(impl_->chuck->globals()->get_global_float_value(name));
}

bool Chuck::setGlobalInt(const std::string& name, int value) {
    if (!impl_ || !impl_->chuck || !impl_->chuck->globals()) return false;
    return impl_->chuck->globals()->setGlobalInt(name.c_str(), static_cast<t_CKINT>(value));
}

int Chuck::getGlobalInt(const std::string& name) {
    if (!impl_ || !impl_->chuck || !impl_->chuck->globals()) return 0;
    return static_cast<int>(impl_->chuck->globals()->get_global_int_value(name));
}

bool Chuck::setGlobalString(const std::string& name, const std::string& value) {
    if (!impl_ || !impl_->chuck || !impl_->chuck->globals()) return false;
    return impl_->chuck->globals()->setGlobalString(name.c_str(), value.c_str());
}

std::string Chuck::getGlobalString(const std::string& name) {
    if (!impl_ || !impl_->chuck || !impl_->chuck->globals()) return "";
    // Note: getGlobalString requires a callback, so we return empty for now
    // Full implementation would require async callback handling
    return "";
}

void Chuck::broadcastGlobalEvent(const std::string& name) {
    if (impl_ && impl_->chuck && impl_->chuck->globals()) {
        impl_->chuck->globals()->broadcastGlobalEvent(name.c_str());
    }
}

void Chuck::signalGlobalEvent(const std::string& name) {
    if (impl_ && impl_->chuck && impl_->chuck->globals()) {
        impl_->chuck->globals()->signalGlobalEvent(name.c_str());
    }
}

std::string Chuck::lastError() const {
    return impl_ ? impl_->error : "Not initialized";
}

// ============================================================================
// ChuckAudioWriter Implementation
// ============================================================================

struct ChuckAudioWriter::Impl {
    FILE* file = nullptr;
    int sampleRate = 44100;
    int channels = 2;
    size_t dataSize = 0;
    size_t samplesWritten = 0;
    bool valid = false;

    Impl(const std::string& path, int sr, int ch)
        : sampleRate(sr), channels(ch) {

        file = fopen(path.c_str(), "wb");
        if (!file) {
            SDL_Log("ChuckAudioWriter: Failed to open file: %s", path.c_str());
            return;
        }

        // Write placeholder WAV header (will be updated on close)
        writeWavHeader();
        valid = true;

        SDL_Log("ChuckAudioWriter: Opened %s (sr=%d, ch=%d)", path.c_str(), sampleRate, channels);
    }

    ~Impl() {
        close();
    }

    void writeWavHeader() {
        if (!file) return;

        // RIFF header
        fwrite("RIFF", 1, 4, file);
        uint32_t fileSize = 36 + static_cast<uint32_t>(dataSize);  // Will be updated on close
        fwrite(&fileSize, 4, 1, file);
        fwrite("WAVE", 1, 4, file);

        // fmt subchunk
        fwrite("fmt ", 1, 4, file);
        uint32_t fmtSize = 16;
        fwrite(&fmtSize, 4, 1, file);
        uint16_t audioFormat = 3;  // IEEE float
        fwrite(&audioFormat, 2, 1, file);
        uint16_t numChannels = static_cast<uint16_t>(channels);
        fwrite(&numChannels, 2, 1, file);
        uint32_t sr = static_cast<uint32_t>(sampleRate);
        fwrite(&sr, 4, 1, file);
        uint32_t byteRate = sr * numChannels * 4;  // 4 bytes per float sample
        fwrite(&byteRate, 4, 1, file);
        uint16_t blockAlign = static_cast<uint16_t>(numChannels * 4);
        fwrite(&blockAlign, 2, 1, file);
        uint16_t bitsPerSample = 32;  // float32
        fwrite(&bitsPerSample, 2, 1, file);

        // data subchunk
        fwrite("data", 1, 4, file);
        uint32_t dataChunkSize = static_cast<uint32_t>(dataSize);  // Will be updated on close
        fwrite(&dataChunkSize, 4, 1, file);
    }

    bool write(const float* samples, size_t count) {
        if (!file || !valid) return false;

        size_t written = fwrite(samples, sizeof(float), count, file);
        dataSize += written * sizeof(float);
        samplesWritten += written;

        return written == count;
    }

    void close() {
        if (!file) return;

        // Update WAV header with final sizes
        fseek(file, 4, SEEK_SET);
        uint32_t fileSize = 36 + static_cast<uint32_t>(dataSize);
        fwrite(&fileSize, 4, 1, file);

        fseek(file, 40, SEEK_SET);
        uint32_t dataChunkSize = static_cast<uint32_t>(dataSize);
        fwrite(&dataChunkSize, 4, 1, file);

        fclose(file);
        file = nullptr;
        valid = false;

        SDL_Log("ChuckAudioWriter: Closed (samples=%zu, bytes=%zu)", samplesWritten, dataSize);
    }
};

ChuckAudioWriter::ChuckAudioWriter(const std::string& path, int sampleRate, int channels)
    : impl_(std::make_unique<Impl>(path, sampleRate, channels)) {}

ChuckAudioWriter::~ChuckAudioWriter() = default;

bool ChuckAudioWriter::isValid() const {
    return impl_ && impl_->valid;
}

bool ChuckAudioWriter::write(const std::vector<float>& samples) {
    return impl_ ? impl_->write(samples.data(), samples.size()) : false;
}

bool ChuckAudioWriter::write(const float* samples, size_t count) {
    return impl_ ? impl_->write(samples, count) : false;
}

void ChuckAudioWriter::close() {
    if (impl_) impl_->close();
}

size_t ChuckAudioWriter::samplesWritten() const {
    return impl_ ? impl_->samplesWritten : 0;
}

} // namespace mgfx
