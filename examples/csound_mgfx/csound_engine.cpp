// MGFX - CsoundEngine implementation

#include "csound_engine.h"

#include <csound/csound.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <iostream>
#include <mutex>
#include <thread>

namespace mgfx {

struct CsoundEngine::Impl {
    CsoundConfig config;
    CSOUND* csound = nullptr;
    std::string lastError;
    std::string loadedPath;
    std::string loadedCsd;
    bool fromString = false;
    bool scoreFinished = false;

    // Real-time mode
    std::atomic<bool> running{false};
    std::thread audioThread;
    AudioCallback audioCallback;
    std::mutex callbackMutex;

    Impl(const CsoundConfig& cfg) : config(cfg) {}

    ~Impl() {
        stop();
        if (csound) {
            csoundDestroy(csound);
            csound = nullptr;
        }
    }

    bool init() {
        if (csound) {
            csoundDestroy(csound);
        }
        csound = csoundCreate(nullptr);
        if (!csound) {
            lastError = "Failed to create Csound instance";
            return false;
        }

        // Set options before compile
        csoundSetOption(csound, "-d");  // Suppress displays
        csoundSetOption(csound, "-m0"); // Suppress messages (less verbose)

        if (config.realTime) {
            // Real-time output to audio device
            std::string rtOption = "-odac";
            if (!config.audioDevice.empty()) {
                rtOption += config.audioDevice;
            }
            csoundSetOption(csound, rtOption.c_str());
        } else {
            // No audio output (offline mode)
            csoundSetOption(csound, "-n");
        }

        return true;
    }

    bool compile() {
        int result;
        if (fromString) {
            result = csoundCompileCsdText(csound, loadedCsd.c_str());
        } else {
            result = csoundCompileCsd(csound, loadedPath.c_str());
        }

        if (result != 0) {
            lastError = "Failed to compile CSD";
            return false;
        }

        // Start the performance
        result = csoundStart(csound);
        if (result != 0) {
            lastError = "Failed to start Csound performance";
            return false;
        }

        scoreFinished = false;
        lastError.clear();
        return true;
    }

    void stop() {
        running = false;
        // Stop Csound performance to unblock csoundPerformKsmps()
        if (csound) {
            csoundStop(csound);
        }
        if (audioThread.joinable()) {
            audioThread.join();
        }
    }
};

CsoundEngine::CsoundEngine(const CsoundConfig& config)
    : impl_(std::make_unique<Impl>(config)) {}

CsoundEngine::~CsoundEngine() = default;

CsoundEngine::CsoundEngine(CsoundEngine&&) noexcept = default;
CsoundEngine& CsoundEngine::operator=(CsoundEngine&&) noexcept = default;

bool CsoundEngine::load(const std::string& csdPath) {
    impl_->loadedPath = csdPath;
    impl_->loadedCsd.clear();
    impl_->fromString = false;

    if (!impl_->init()) return false;
    return impl_->compile();
}

bool CsoundEngine::loadFromString(const std::string& csdText) {
    impl_->loadedCsd = csdText;
    impl_->loadedPath.clear();
    impl_->fromString = true;

    if (!impl_->init()) return false;
    return impl_->compile();
}

bool CsoundEngine::start() {
    if (!impl_->config.realTime) {
        impl_->lastError = "Cannot start() in offline mode";
        return false;
    }
    if (impl_->running) {
        impl_->lastError = "Already running";
        return false;
    }
    if (!impl_->csound) {
        impl_->lastError = "No CSD loaded";
        return false;
    }

    impl_->running = true;

    impl_->audioThread = std::thread([this]() {
        while (impl_->running && !impl_->scoreFinished) {
            int result = csoundPerformKsmps(impl_->csound);
            if (result != 0) {
                impl_->scoreFinished = true;
                break;
            }

            // Call audio callback if set
            std::lock_guard<std::mutex> lock(impl_->callbackMutex);
            if (impl_->audioCallback) {
                const MYFLT* buffer = csoundGetSpout(impl_->csound);
                uint32_t ks = csoundGetKsmps(impl_->csound);
                uint32_t nc = csoundGetNchnls(impl_->csound);

                // Convert to float if MYFLT is double
                std::vector<float> floatBuffer(ks * nc);
                for (size_t i = 0; i < floatBuffer.size(); i++) {
                    floatBuffer[i] = static_cast<float>(buffer[i]);
                }

                impl_->audioCallback(floatBuffer.data(), ks, nc);
            }
        }
        impl_->running = false;
    });

    return true;
}

void CsoundEngine::stop() {
    impl_->stop();
}

bool CsoundEngine::isRunning() const {
    return impl_->running;
}

bool CsoundEngine::performKsmps() {
    if (!impl_->csound) {
        impl_->lastError = "No CSD loaded";
        return false;
    }
    if (impl_->scoreFinished) {
        return false;
    }

    int result = csoundPerformKsmps(impl_->csound);
    if (result != 0) {
        impl_->scoreFinished = true;
        return false;
    }

    return true;
}

const MYFLT* CsoundEngine::getOutputBuffer() const {
    if (!impl_->csound) return nullptr;
    return csoundGetSpout(impl_->csound);
}

MYFLT CsoundEngine::getControlChannel(const char* name) const {
    if (!impl_->csound) return 0.0;
    int err = 0;
    MYFLT value = csoundGetControlChannel(impl_->csound, name, &err);
    return value;
}

void CsoundEngine::setControlChannel(const char* name, MYFLT value) {
    if (impl_->csound) {
        csoundSetControlChannel(impl_->csound, name, value);
    }
}

std::string CsoundEngine::getStringChannel(const char* name) const {
    if (!impl_->csound) return "";
    char buffer[256] = {0};
    csoundGetStringChannel(impl_->csound, name, buffer);
    return std::string(buffer);
}

void CsoundEngine::setStringChannel(const char* name, const std::string& value) {
    if (impl_->csound) {
        // Csound API requires non-const char* (it doesn't modify, just bad API design)
        std::string mutableValue = value;
        csoundSetStringChannel(impl_->csound, name, mutableValue.data());
    }
}

uint32_t CsoundEngine::sampleRate() const {
    if (!impl_->csound) return 0;
    return static_cast<uint32_t>(csoundGetSr(impl_->csound));
}

uint32_t CsoundEngine::ksmps() const {
    if (!impl_->csound) return 0;
    return csoundGetKsmps(impl_->csound);
}

uint32_t CsoundEngine::numChannels() const {
    if (!impl_->csound) return 0;
    return csoundGetNchnls(impl_->csound);
}

double CsoundEngine::scoreDuration() const {
    if (!impl_->csound) return 0.0;
    return csoundGetScoreTime(impl_->csound);
}

bool CsoundEngine::finished() const {
    return impl_->scoreFinished;
}

double CsoundEngine::currentTime() const {
    if (!impl_->csound) return 0.0;
    return csoundGetScoreTime(impl_->csound);
}

bool CsoundEngine::reset() {
    impl_->stop();

    if (!impl_->init()) return false;
    return impl_->compile();
}

void CsoundEngine::setAudioCallback(AudioCallback callback) {
    std::lock_guard<std::mutex> lock(impl_->callbackMutex);
    impl_->audioCallback = std::move(callback);
}

const std::string& CsoundEngine::lastError() const {
    return impl_->lastError;
}

bool CsoundEngine::hasError() const {
    return !impl_->lastError.empty();
}

CSOUND* CsoundEngine::rawCsound() const {
    return impl_->csound;
}

// WAV file utilities

bool writeWavFile(const std::string& path,
                  const std::vector<float>& samples,
                  uint32_t sampleRate,
                  uint32_t numChannels) {
    if (samples.empty()) return false;

    std::ofstream file(path, std::ios::binary);
    if (!file) return false;

    uint32_t numSamples = static_cast<uint32_t>(samples.size());
    uint32_t byteRate = sampleRate * numChannels * sizeof(int16_t);
    uint16_t blockAlign = numChannels * sizeof(int16_t);
    uint32_t dataSize = numSamples * sizeof(int16_t);
    uint32_t fileSize = 36 + dataSize;

    // RIFF header
    file.write("RIFF", 4);
    file.write(reinterpret_cast<const char*>(&fileSize), 4);
    file.write("WAVE", 4);

    // Format chunk
    file.write("fmt ", 4);
    uint32_t fmtSize = 16;
    file.write(reinterpret_cast<const char*>(&fmtSize), 4);
    uint16_t audioFormat = 1;  // PCM
    file.write(reinterpret_cast<const char*>(&audioFormat), 2);
    uint16_t nc = static_cast<uint16_t>(numChannels);
    file.write(reinterpret_cast<const char*>(&nc), 2);
    file.write(reinterpret_cast<const char*>(&sampleRate), 4);
    file.write(reinterpret_cast<const char*>(&byteRate), 4);
    file.write(reinterpret_cast<const char*>(&blockAlign), 2);
    uint16_t bitsPerSample = 16;
    file.write(reinterpret_cast<const char*>(&bitsPerSample), 2);

    // Data chunk
    file.write("data", 4);
    file.write(reinterpret_cast<const char*>(&dataSize), 4);

    // Convert and write samples
    for (float sample : samples) {
        // Clamp and convert to 16-bit
        float clamped = std::max(-1.0f, std::min(1.0f, sample));
        int16_t i16 = static_cast<int16_t>(clamped * 32767.0f);
        file.write(reinterpret_cast<const char*>(&i16), 2);
    }

    return file.good();
}

std::vector<float> readWavFile(const std::string& path,
                               uint32_t* outSampleRate,
                               uint32_t* outNumChannels) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return {};

    char header[44];
    file.read(header, 44);
    if (!file) return {};

    // Validate RIFF/WAVE header
    if (std::memcmp(header, "RIFF", 4) != 0 ||
        std::memcmp(header + 8, "WAVE", 4) != 0) {
        return {};
    }

    uint16_t numChannels = *reinterpret_cast<uint16_t*>(header + 22);
    uint32_t wavSampleRate = *reinterpret_cast<uint32_t*>(header + 24);
    uint16_t bitsPerSample = *reinterpret_cast<uint16_t*>(header + 34);
    uint32_t dataSize = *reinterpret_cast<uint32_t*>(header + 40);

    if (outSampleRate) *outSampleRate = wavSampleRate;
    if (outNumChannels) *outNumChannels = numChannels;

    if (bitsPerSample != 16) {
        // Only support 16-bit for simplicity
        return {};
    }

    uint32_t numSamples = dataSize / sizeof(int16_t);
    std::vector<float> samples(numSamples);

    (void)numChannels;  // Used only for output parameter

    for (uint32_t i = 0; i < numSamples; i++) {
        int16_t i16;
        file.read(reinterpret_cast<char*>(&i16), 2);
        if (!file) break;
        samples[i] = static_cast<float>(i16) / 32767.0f;
    }

    return samples;
}

}  // namespace mgfx
