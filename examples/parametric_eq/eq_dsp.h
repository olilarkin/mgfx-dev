#pragma once

#include "mgfx_rtsan.h"
#include "mgfx_resources.h"
#include "mgfx_audio_decode.h"

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_log.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace clarity {

static constexpr int kSampleRate = 44100;
static constexpr int kNumBands = 6;
static constexpr size_t kRingSize = 16384;

enum class BandType : int {
    LowCut = 0,
    LowShelf = 1,
    Bell = 2,
    Notch = 3,
    HighShelf = 4,
    HighCut = 5
};

inline const char* bandTypeShort(BandType t) {
    switch (t) {
        case BandType::LowCut:    return "LC";
        case BandType::LowShelf:  return "LS";
        case BandType::Bell:      return "BELL";
        case BandType::Notch:     return "NTCH";
        case BandType::HighShelf: return "HS";
        case BandType::HighCut:   return "HC";
    }
    return "BELL";
}

enum class AudioSource : int {
    SynthGroove = 0,
    WarmPad = 1,
    PinkNoise = 2,
    AudioFile = 3
};

struct BiquadCoeffs {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0;
    double a1 = 0.0, a2 = 0.0;
};

struct BiquadState {
    double z1 = 0.0, z2 = 0.0;

    inline double process(double x, const BiquadCoeffs& c) {
        double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
};

inline BiquadCoeffs computeRBJ(BandType type, float freqHz, float gainDb, float q, float sampleRate) {
    BiquadCoeffs c;
    double f0 = std::clamp(static_cast<double>(freqHz), 18.0, static_cast<double>(sampleRate) * 0.48);
    double Q = std::clamp(static_cast<double>(q), 0.25, 18.0);
    double A = std::pow(10.0, static_cast<double>(gainDb) / 40.0);
    double w0 = 2.0 * M_PI * f0 / static_cast<double>(sampleRate);
    double cosW = std::cos(w0);
    double sinW = std::sin(w0);
    double alpha = sinW / (2.0 * Q);

    double b0 = 1.0, b1 = 0.0, b2 = 0.0;
    double a0 = 1.0, a1 = 0.0, a2 = 0.0;

    switch (type) {
        case BandType::Bell:
            b0 = 1.0 + alpha * A;
            b1 = -2.0 * cosW;
            b2 = 1.0 - alpha * A;
            a0 = 1.0 + alpha / A;
            a1 = -2.0 * cosW;
            a2 = 1.0 - alpha / A;
            break;
        case BandType::LowShelf: {
            double sqA = std::sqrt(A);
            double shelfAlpha = sinW * 0.5 * std::sqrt((A + 1.0 / A) * (1.0 / std::clamp(Q * 0.85, 0.25, 2.0) - 1.0) + 2.0);
            if (!std::isfinite(shelfAlpha)) shelfAlpha = alpha;
            b0 = A * ((A + 1.0) - (A - 1.0) * cosW + 2.0 * sqA * shelfAlpha);
            b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cosW);
            b2 = A * ((A + 1.0) - (A - 1.0) * cosW - 2.0 * sqA * shelfAlpha);
            a0 = (A + 1.0) + (A - 1.0) * cosW + 2.0 * sqA * shelfAlpha;
            a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cosW);
            a2 = (A + 1.0) + (A - 1.0) * cosW - 2.0 * sqA * shelfAlpha;
            break;
        }
        case BandType::HighShelf: {
            double sqA = std::sqrt(A);
            double shelfAlpha = sinW * 0.5 * std::sqrt((A + 1.0 / A) * (1.0 / std::clamp(Q * 0.85, 0.25, 2.0) - 1.0) + 2.0);
            if (!std::isfinite(shelfAlpha)) shelfAlpha = alpha;
            b0 = A * ((A + 1.0) + (A - 1.0) * cosW + 2.0 * sqA * shelfAlpha);
            b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosW);
            b2 = A * ((A + 1.0) + (A - 1.0) * cosW - 2.0 * sqA * shelfAlpha);
            a0 = (A + 1.0) - (A - 1.0) * cosW + 2.0 * sqA * shelfAlpha;
            a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cosW);
            a2 = (A + 1.0) - (A - 1.0) * cosW - 2.0 * sqA * shelfAlpha;
            break;
        }
        case BandType::LowCut:
            b0 = (1.0 + cosW) * 0.5;
            b1 = -(1.0 + cosW);
            b2 = (1.0 + cosW) * 0.5;
            a0 = 1.0 + alpha;
            a1 = -2.0 * cosW;
            a2 = 1.0 - alpha;
            break;
        case BandType::HighCut:
            b0 = (1.0 - cosW) * 0.5;
            b1 = 1.0 - cosW;
            b2 = (1.0 - cosW) * 0.5;
            a0 = 1.0 + alpha;
            a1 = -2.0 * cosW;
            a2 = 1.0 - alpha;
            break;
        case BandType::Notch:
            b0 = 1.0;
            b1 = -2.0 * cosW;
            b2 = 1.0;
            a0 = 1.0 + alpha;
            a1 = -2.0 * cosW;
            a2 = 1.0 - alpha;
            break;
    }

    double invA0 = 1.0 / std::max(std::abs(a0), 1e-12);
    c.b0 = b0 * invA0;
    c.b1 = b1 * invA0;
    c.b2 = b2 * invA0;
    c.a1 = a1 * invA0;
    c.a2 = a2 * invA0;
    return c;
}

inline float evaluateBiquadDb(const BiquadCoeffs& c, float freqHz, float sampleRate) {
    double w = 2.0 * M_PI * static_cast<double>(freqHz) / static_cast<double>(sampleRate);
    std::complex<double> z1(std::cos(-w), std::sin(-w));
    std::complex<double> z2(std::cos(-2.0 * w), std::sin(-2.0 * w));
    std::complex<double> num = c.b0 + c.b1 * z1 + c.b2 * z2;
    std::complex<double> den = 1.0 + c.a1 * z1 + c.a2 * z2;
    double mag = std::abs(num) / std::max(std::abs(den), 1e-12);
    return static_cast<float>(20.0 * std::log10(std::max(mag, 1e-5)));
}

struct BandParams {
    std::atomic<bool> enabled{true};
    std::atomic<int> type{static_cast<int>(BandType::Bell)};
    std::atomic<float> freq{1000.0f};
    std::atomic<float> gainDb{0.0f};
    std::atomic<float> q{1.0f};
    uint32_t color = 0xFF00E5FF;
};

struct BandPresetItem {
    bool enabled;
    BandType type;
    float freq;
    float gainDb;
    float q;
};

struct EqPreset {
    const char* name;
    std::array<BandPresetItem, kNumBands> bands;
};

inline const std::array<EqPreset, 5>& getEqPresets() {
    static const std::array<EqPreset, 5> presets = {{
        {"Studio Polish", {{
            {true, BandType::LowCut,    34.0f,   0.0f, 0.72f},
            {true, BandType::LowShelf,  95.0f,   2.8f, 0.85f},
            {true, BandType::Bell,     310.0f,  -2.6f, 1.35f},
            {true, BandType::Bell,    1450.0f,   1.8f, 1.20f},
            {true, BandType::Bell,    4400.0f,   3.4f, 1.45f},
            {true, BandType::HighShelf,10500.0f, 4.2f, 0.80f}
        }}},
        {"Warm Analog", {{
            {true, BandType::LowCut,    28.0f,   0.0f, 0.70f},
            {true, BandType::LowShelf, 130.0f,   4.5f, 0.75f},
            {true, BandType::Bell,     420.0f,   1.5f, 0.90f},
            {true, BandType::Bell,    2600.0f,  -2.4f, 1.15f},
            {true, BandType::HighShelf,8500.0f, -3.2f, 0.75f},
            {true, BandType::HighCut, 15500.0f,  0.0f, 0.75f}
        }}},
        {"Vocal Air", {{
            {true, BandType::LowCut,    85.0f,   0.0f, 0.80f},
            {true, BandType::Bell,     220.0f,  -3.5f, 1.40f},
            {true, BandType::Bell,     900.0f,  -1.4f, 1.20f},
            {true, BandType::Bell,    3200.0f,   4.2f, 1.30f},
            {true, BandType::Bell,    7200.0f,  -2.2f, 3.20f},
            {true, BandType::HighShelf,11500.0f, 5.5f, 0.78f}
        }}},
        {"Club Sub", {{
            {true, BandType::LowCut,    26.0f,   0.0f, 0.85f},
            {true, BandType::Bell,      62.0f,   6.2f, 1.25f},
            {true, BandType::Bell,     260.0f,  -4.2f, 1.50f},
            {true, BandType::Bell,    1800.0f,   2.0f, 1.10f},
            {true, BandType::HighShelf,7500.0f,  3.6f, 0.82f},
            {false,BandType::HighCut, 18000.0f,  0.0f, 0.70f}
        }}},
        {"Flat", {{
            {true, BandType::LowCut,    24.0f,   0.0f, 0.71f},
            {true, BandType::LowShelf, 100.0f,   0.0f, 0.80f},
            {true, BandType::Bell,     400.0f,   0.0f, 1.00f},
            {true, BandType::Bell,    1600.0f,   0.0f, 1.00f},
            {true, BandType::Bell,    5000.0f,   0.0f, 1.00f},
            {true, BandType::HighShelf,11000.0f, 0.0f, 0.80f}
        }}}
    }};
    return presets;
}

class ParametricEqEngine {
public:
    ParametricEqEngine() {
        static const uint32_t bandColors[kNumBands] = {
            0xFFFF5252, // Red-Coral (Low Cut)
            0xFFFFB300, // Amber (Low Shelf)
            0xFF00E676, // Emerald (Low Mid)
            0xFF00E5FF, // Cyan (Mid)
            0xFF7C4DFF, // Electric Violet (High Mid)
            0xFFE040FB  // Magenta (High Shelf)
        };
        for (int i = 0; i < kNumBands; ++i) {
            bands_[static_cast<size_t>(i)].color = bandColors[i];
        }
        applyPreset(0);
        initAudio();
    }

    ~ParametricEqEngine() {
        shutdownAudio();
    }

    ParametricEqEngine(const ParametricEqEngine&) = delete;
    ParametricEqEngine& operator=(const ParametricEqEngine&) = delete;

    BandParams& band(int idx) { return bands_[static_cast<size_t>(std::clamp(idx, 0, kNumBands - 1))]; }
    const BandParams& band(int idx) const { return bands_[static_cast<size_t>(std::clamp(idx, 0, kNumBands - 1))]; }

    void applyPreset(int idx) {
        const auto& presets = getEqPresets();
        idx = std::clamp(idx, 0, static_cast<int>(presets.size()) - 1);
        activePreset_.store(idx, std::memory_order_relaxed);
        const auto& p = presets[static_cast<size_t>(idx)];
        for (int i = 0; i < kNumBands; ++i) {
            auto& b = bands_[static_cast<size_t>(i)];
            const auto& pb = p.bands[static_cast<size_t>(i)];
            b.enabled.store(pb.enabled, std::memory_order_relaxed);
            b.type.store(static_cast<int>(pb.type), std::memory_order_relaxed);
            b.freq.store(pb.freq, std::memory_order_relaxed);
            b.gainDb.store(pb.gainDb, std::memory_order_relaxed);
            b.q.store(pb.q, std::memory_order_relaxed);
        }
    }

    int activePreset() const { return activePreset_.load(std::memory_order_relaxed); }

    bool loadAudioFile(const std::string& path) {
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f) {
            SDL_Log("ParametricEqEngine: Failed to open %s", path.c_str());
            return false;
        }
        auto fileSize = f.tellg();
        if (fileSize <= 0) return false;
        f.seekg(0, std::ios::beg);
        std::vector<uint8_t> raw(static_cast<size_t>(fileSize));
        if (!f.read(reinterpret_cast<char*>(raw.data()), fileSize)) return false;

        std::string ext = std::filesystem::path(path).extension().string();
        mgfx::AudioData decoded = mgfx::audio::decode(raw.data(), raw.size(), ext);
        if (!decoded.isValid()) {
            SDL_Log("ParametricEqEngine: Failed to decode %s", path.c_str());
            return false;
        }
        std::vector<float> stereo;
        size_t frames = decoded.samples.size() / static_cast<size_t>(std::max(decoded.channels, 1));
        stereo.resize(frames * 2);
        if (decoded.channels == 1) {
            for (size_t i = 0; i < frames; ++i) {
                stereo[i * 2] = decoded.samples[i];
                stereo[i * 2 + 1] = decoded.samples[i];
            }
        } else {
            int ch = decoded.channels;
            for (size_t i = 0; i < frames; ++i) {
                stereo[i * 2] = decoded.samples[i * static_cast<size_t>(ch)];
                stereo[i * 2 + 1] = decoded.samples[i * static_cast<size_t>(ch) + 1];
            }
        }
        {
            std::lock_guard<std::mutex> lock(fileMutex_);
            loadedFileStereo_ = std::move(stereo);
            loadedFileFrames_ = frames;
            loadedFilePos_ = 0;
            loadedFileName_ = path;
        }
        source_.store(static_cast<int>(AudioSource::AudioFile), std::memory_order_relaxed);
        return true;
    }

    std::string loadedFileName() const {
        std::lock_guard<std::mutex> lock(fileMutex_);
        return loadedFileName_;
    }

    // Parameters
    std::atomic<int> source{static_cast<int>(AudioSource::SynthGroove)};
    std::atomic<bool> bypass{false};
    std::atomic<bool> muted{false};
    std::atomic<float> outputGainDb{0.0f};
    std::atomic<float> stereoWidth{1.0f}; // 0=mono, 1=normal, 2=wide

    // Keep alias for loadAudioFile
    std::atomic<int>& source_ = source;

    // Telemetry
    float peakL() const { return peakL_.load(std::memory_order_relaxed); }
    float peakR() const { return peakR_.load(std::memory_order_relaxed); }
    float rmsL() const { return rmsL_.load(std::memory_order_relaxed); }
    float rmsR() const { return rmsR_.load(std::memory_order_relaxed); }
    float correlation() const { return correlation_.load(std::memory_order_relaxed); }
    float midLevel() const { return midLevel_.load(std::memory_order_relaxed); }
    float sideLevel() const { return sideLevel_.load(std::memory_order_relaxed); }
    float lufsEstimate() const { return lufsEstimate_.load(std::memory_order_relaxed); }

    void readRecentPrePost(float* preL, float* preR, float* postL, float* postR, size_t count) const {
        size_t wp = ringWritePos_.load(std::memory_order_acquire);
        for (size_t i = 0; i < count; ++i) {
            size_t idx = (wp + kRingSize - count + i) % kRingSize;
            preL[i]  = preRingL_[idx];
            preR[i]  = preRingR_[idx];
            postL[i] = postRingL_[idx];
            postR[i] = postRingR_[idx];
        }
    }

    void pumpIfSilent(float dt) {
        if (audioCallbacksSeen_.load(std::memory_order_relaxed) > 0) return;
        int samples = std::clamp(static_cast<int>(dt * static_cast<float>(kSampleRate)), 64, 2048);
        std::array<float, 4096> dummy{};
        renderBlock(dummy.data(), samples);
    }

    float evaluateBandDb(int idx, float freqHz) const {
        const auto& b = bands_[static_cast<size_t>(idx)];
        if (!b.enabled.load(std::memory_order_relaxed)) return 0.0f;
        auto c = computeRBJ(static_cast<BandType>(b.type.load(std::memory_order_relaxed)),
                            b.freq.load(std::memory_order_relaxed),
                            b.gainDb.load(std::memory_order_relaxed),
                            b.q.load(std::memory_order_relaxed),
                            static_cast<float>(kSampleRate));
        return evaluateBiquadDb(c, freqHz, static_cast<float>(kSampleRate));
    }

    float evaluateTotalDb(float freqHz) const {
        if (bypass.load(std::memory_order_relaxed)) return 0.0f;
        float total = outputGainDb.load(std::memory_order_relaxed);
        for (int i = 0; i < kNumBands; ++i) {
            total += evaluateBandDb(i, freqHz);
        }
        return total;
    }

private:
    void initAudio() {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            SDL_Log("ParametricEqEngine: SDL_InitSubSystem(AUDIO) failed: %s", SDL_GetError());
            return;
        }
        SDL_AudioSpec spec{};
        spec.freq = kSampleRate;
        spec.format = SDL_AUDIO_F32;
        spec.channels = 2;

        audioDevice_ = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
        if (!audioDevice_) return;
        audioStream_ = SDL_CreateAudioStream(&spec, &spec);
        if (!audioStream_) {
            SDL_CloseAudioDevice(audioDevice_);
            audioDevice_ = 0;
            return;
        }
        SDL_BindAudioStream(audioDevice_, audioStream_);
        SDL_SetAudioStreamGetCallback(audioStream_, &ParametricEqEngine::audioCallback, this);
        SDL_ResumeAudioDevice(audioDevice_);
    }

    void shutdownAudio() {
        if (audioStream_) {
            SDL_SetAudioStreamGetCallback(audioStream_, nullptr, nullptr);
            SDL_DestroyAudioStream(audioStream_);
            audioStream_ = nullptr;
        }
        if (audioDevice_) {
            SDL_CloseAudioDevice(audioDevice_);
            audioDevice_ = 0;
        }
    }

    static void SDLCALL audioCallback(void* userdata, SDL_AudioStream* stream,
                                      int additionalAmount, int /*totalAmount*/) {
        mgfx::ScopedRealtimeCheck rtsanCheck;
        auto* self = static_cast<ParametricEqEngine*>(userdata);
        if (additionalAmount <= 0) return;
        self->audioCallbacksSeen_.fetch_add(1, std::memory_order_relaxed);

        int frames = additionalAmount / static_cast<int>(sizeof(float) * 2);
        frames = std::min(frames, 2048);
        if (frames <= 0) return;

        self->renderBlock(self->callbackScratch_.data(), frames);
        {
            mgfx::ScopedRealtimeDisable suppress;
            SDL_PutAudioStreamData(stream, self->callbackScratch_.data(),
                                   frames * static_cast<int>(sizeof(float) * 2));
        }
    }

    inline float nextWhite() {
        rngState_ = rngState_ * 1664525u + 1013904223u;
        return (static_cast<float>(rngState_ & 0xFFFFu) / 32768.0f) - 1.0f;
    }

    inline float nextPink(float& b0, float& b1, float& b2, float& b3, float& b4, float& b5, float& b6) {
        float w = nextWhite();
        b0 = 0.99886f * b0 + w * 0.0555179f;
        b1 = 0.99332f * b1 + w * 0.0750759f;
        b2 = 0.96900f * b2 + w * 0.1538520f;
        b3 = 0.86650f * b3 + w * 0.3104856f;
        b4 = 0.55000f * b4 + w * 0.5329522f;
        b5 = -0.7616f * b5 - w * 0.0168980f;
        float pink = (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f) * 0.11f;
        b6 = w * 0.115926f;
        return pink;
    }

    void generateSourceSample(AudioSource src, float& outL, float& outR) {
        const double invSr = 1.0 / static_cast<double>(kSampleRate);
        const double twoPi = 2.0 * M_PI;

        if (src == AudioSource::PinkNoise) {
            outL = nextPink(pkL_[0], pkL_[1], pkL_[2], pkL_[3], pkL_[4], pkL_[5], pkL_[6]) * 0.55f;
            outR = nextPink(pkR_[0], pkR_[1], pkR_[2], pkR_[3], pkR_[4], pkR_[5], pkR_[6]) * 0.55f;
            return;
        }

        if (src == AudioSource::AudioFile) {
            mgfx::ScopedRealtimeDisable suppress;
            std::unique_lock<std::mutex> lock(fileMutex_, std::try_to_lock);
            if (lock.owns_lock() && loadedFileFrames_ > 0) {
                outL = loadedFileStereo_[loadedFilePos_ * 2];
                outR = loadedFileStereo_[loadedFilePos_ * 2 + 1];
                loadedFilePos_ = (loadedFilePos_ + 1) % loadedFileFrames_;
                return;
            }
        }

        // Musical stereo procedural synthesis
        sampleClock_ += invSr;
        double t = sampleClock_;

        if (src == AudioSource::WarmPad) {
            // Wide stereo detuned lush pad spanning low warmth to high air
            static const double notes[4] = {110.0, 164.81, 220.0, 261.63}; // A minor 7
            float sL = 0.0f, sR = 0.0f;
            double chordShift = std::pow(2.0, (static_cast<int>(t / 3.5) % 4) * (2.0 / 12.0));
            for (int k = 0; k < 4; ++k) {
                double f = notes[k] * (k == 0 ? 1.0 : chordShift);
                double pL = std::fmod(t * f * (1.0 - 0.0025 * (k + 1)), 1.0);
                double pR = std::fmod(t * f * (1.0 + 0.0025 * (k + 1)), 1.0);
                // Band-limited-ish harmonic blend
                float vL = static_cast<float>(std::sin(twoPi * pL) + 0.45 * std::sin(twoPi * 2.0 * pL)
                                              + 0.22 * std::sin(twoPi * 3.0 * pL) + 0.12 * std::sin(twoPi * 5.0 * pL));
                float vR = static_cast<float>(std::sin(twoPi * pR) + 0.45 * std::sin(twoPi * 2.0 * pR)
                                              + 0.22 * std::sin(twoPi * 3.0 * pR) + 0.12 * std::sin(twoPi * 5.0 * pR));
                float pan = 0.25f + 0.5f * (static_cast<float>(k) / 3.0f);
                sL += vL * (1.0f - pan * 0.5f);
                sR += vR * (0.5f + pan * 0.5f);
            }
            float airL = nextPink(pkL_[0], pkL_[1], pkL_[2], pkL_[3], pkL_[4], pkL_[5], pkL_[6]) * 0.06f;
            float airR = nextPink(pkR_[0], pkR_[1], pkR_[2], pkR_[3], pkR_[4], pkR_[5], pkR_[6]) * 0.06f;
            outL = sL * 0.14f + airL;
            outR = sR * 0.14f + airR;
            return;
        }

        // Default: SynthGroove (full-spectrum studio reference loop: kick + sub bass + stereo saw chords + crisp hi-hat)
        const double bpm = 122.0;
        const double beatDur = 60.0 / bpm;
        const double beatPos = std::fmod(t, beatDur) / beatDur;
        const double step16Pos = std::fmod(t, beatDur * 0.25) / (beatDur * 0.25);
        const int barIdx = static_cast<int>(t / (beatDur * 4.0)) % 4;

        // 1. Punchy 4-on-the-floor kick (50Hz..160Hz pitch drop)
        double kickEnv = std::exp(-beatPos * 10.5);
        double kickFreq = 46.0 + 135.0 * std::exp(-beatPos * 28.0);
        kickPhase_ += kickFreq * invSr;
        if (kickPhase_ >= 1.0) kickPhase_ -= 1.0;
        float kick = static_cast<float>(std::sin(twoPi * kickPhase_) * kickEnv) * 0.42f;

        // 2. Rolling bassline
        static const double bassRoots[4] = {55.0, 65.41, 73.42, 61.74}; // A1, C2, D2, B1
        double bassF = bassRoots[barIdx];
        bassPhase_ += bassF * invSr;
        if (bassPhase_ >= 1.0) bassPhase_ -= 1.0;
        double bassEnv = std::exp(-step16Pos * 4.2);
        float bassSaw = static_cast<float>(std::sin(twoPi * bassPhase_) + 0.5 * std::sin(twoPi * 2.0 * bassPhase_)
                                           + 0.3 * std::sin(twoPi * 3.0 * bassPhase_) + 0.18 * std::sin(twoPi * 4.0 * bassPhase_));
        float bass = bassSaw * static_cast<float>(bassEnv) * 0.24f;

        // 3. Stereo rich synth chords (mid + upper harmonics)
        static const double chordFreqs[4][3] = {
            {220.0, 261.63, 329.63},
            {261.63, 329.63, 392.00},
            {293.66, 349.23, 440.00},
            {246.94, 329.63, 392.00}
        };
        float chordL = 0.0f, chordR = 0.0f;
        double chordEnv = 0.55 + 0.45 * std::sin(beatPos * M_PI);
        for (int k = 0; k < 3; ++k) {
            double cf = chordFreqs[barIdx][k];
            double pL = std::fmod(t * cf * 0.996, 1.0);
            double pR = std::fmod(t * cf * 1.004, 1.0);
            float sawL = static_cast<float>((2.0 * pL - 1.0) * 0.45 + std::sin(twoPi * pL) * 0.55);
            float sawR = static_cast<float>((2.0 * pR - 1.0) * 0.45 + std::sin(twoPi * pR) * 0.55);
            chordL += sawL * (k == 0 ? 0.5f : (k == 1 ? 0.85f : 0.35f));
            chordR += sawR * (k == 0 ? 0.5f : (k == 1 ? 0.35f : 0.85f));
        }
        chordL *= static_cast<float>(chordEnv) * 0.14f;
        chordR *= static_cast<float>(chordEnv) * 0.14f;

        // 4. Crisp stereo hi-hat on offbeats / 16ths (high-pass shimmer 6kHz-16kHz)
        int step16 = static_cast<int>(t / (beatDur * 0.25)) % 16;
        double hatDecay = (step16 % 4 == 2) ? 14.0 : 34.0;
        float hatEnv = static_cast<float>(std::exp(-step16Pos * hatDecay)) * ((step16 % 2 == 0) ? 0.16f : 0.09f);
        float wL = nextWhite();
        float wR = nextWhite();
        // Simple 1-pole HP on white noise for silky air hats
        float hpL = wL - hatPrevL_; hatPrevL_ = wL * 0.65f + hatPrevL_ * 0.35f;
        float hpR = wR - hatPrevR_; hatPrevR_ = wR * 0.65f + hatPrevR_ * 0.35f;

        outL = std::tanh(kick + bass + chordL + hpL * hatEnv);
        outR = std::tanh(kick + bass + chordR + hpR * hatEnv);
    }

    void renderBlock(float* outStereo, int numFrames) {
        // Compute current biquad coefficients for all 6 bands
        std::array<BiquadCoeffs, kNumBands> coeffs{};
        std::array<bool, kNumBands> bandOn{};
        for (int i = 0; i < kNumBands; ++i) {
            const auto& b = bands_[static_cast<size_t>(i)];
            bandOn[static_cast<size_t>(i)] = b.enabled.load(std::memory_order_relaxed);
            coeffs[static_cast<size_t>(i)] = computeRBJ(
                static_cast<BandType>(b.type.load(std::memory_order_relaxed)),
                b.freq.load(std::memory_order_relaxed),
                b.gainDb.load(std::memory_order_relaxed),
                b.q.load(std::memory_order_relaxed),
                static_cast<float>(kSampleRate)
            );
        }

        const auto src = static_cast<AudioSource>(source.load(std::memory_order_relaxed));
        const bool isBypass = bypass.load(std::memory_order_relaxed);
        const bool isMuted = muted.load(std::memory_order_relaxed);
        const float outLin = std::pow(10.0f, outputGainDb.load(std::memory_order_relaxed) / 20.0f);
        const float width = stereoWidth.load(std::memory_order_relaxed);

        size_t wp = ringWritePos_.load(std::memory_order_relaxed);

        float pkL = 0.0f, pkR = 0.0f;
        float sumSqL = 0.0f, sumSqR = 0.0f;
        float sumLR = 0.0f;
        float sumMidSq = 0.0f, sumSideSq = 0.0f;

        for (int n = 0; n < numFrames; ++n) {
            float inL = 0.0f, inR = 0.0f;
            generateSourceSample(src, inL, inR);

            double xL = static_cast<double>(inL);
            double xR = static_cast<double>(inR);

            if (!isBypass) {
                for (int b = 0; b < kNumBands; ++b) {
                    if (!bandOn[static_cast<size_t>(b)]) continue;
                    xL = stateL_[static_cast<size_t>(b)].process(xL, coeffs[static_cast<size_t>(b)]);
                    xR = stateR_[static_cast<size_t>(b)].process(xR, coeffs[static_cast<size_t>(b)]);
                }
                // M/S stereo width shaping + output gain
                double mid = 0.5 * (xL + xR);
                double side = 0.5 * (xL - xR) * static_cast<double>(width);
                xL = (mid + side) * static_cast<double>(outLin);
                xR = (mid - side) * static_cast<double>(outLin);
            }

            float pL = std::tanh(static_cast<float>(xL));
            float pR = std::tanh(static_cast<float>(xR));

            preRingL_[wp] = inL;
            preRingR_[wp] = inR;
            postRingL_[wp] = pL;
            postRingR_[wp] = pR;
            wp = (wp + 1) % kRingSize;

            pkL = std::max(pkL, std::abs(pL));
            pkR = std::max(pkR, std::abs(pR));
            sumSqL += pL * pL;
            sumSqR += pR * pR;
            sumLR  += pL * pR;
            float m = 0.5f * (pL + pR);
            float s = 0.5f * (pL - pR);
            sumMidSq  += m * m;
            sumSideSq += s * s;

            if (isMuted) {
                outStereo[static_cast<size_t>(n) * 2] = 0.0f;
                outStereo[static_cast<size_t>(n) * 2 + 1] = 0.0f;
            } else {
                outStereo[static_cast<size_t>(n) * 2] = pL * 0.65f;
                outStereo[static_cast<size_t>(n) * 2 + 1] = pR * 0.65f;
            }
        }

        ringWritePos_.store(wp, std::memory_order_release);

        float invN = 1.0f / static_cast<float>(std::max(numFrames, 1));
        float rL = std::sqrt(sumSqL * invN);
        float rR = std::sqrt(sumSqR * invN);
        float denom = std::sqrt(sumSqL * sumSqR) + 1e-6f;
        float corr = std::clamp(sumLR / denom, -1.0f, 1.0f);
        float meanPower = 0.5f * (sumSqL + sumSqR) * invN;
        float lufs = -0.691f + 10.0f * std::log10(std::max(meanPower, 1e-7f));

        peakL_.store(pkL, std::memory_order_relaxed);
        peakR_.store(pkR, std::memory_order_relaxed);
        rmsL_.store(rL, std::memory_order_relaxed);
        rmsR_.store(rR, std::memory_order_relaxed);
        correlation_.store(corr, std::memory_order_relaxed);
        midLevel_.store(std::sqrt(sumMidSq * invN), std::memory_order_relaxed);
        sideLevel_.store(std::sqrt(sumSideSq * invN), std::memory_order_relaxed);
        lufsEstimate_.store(lufs, std::memory_order_relaxed);
    }

    std::array<BandParams, kNumBands> bands_{};
    std::array<BiquadState, kNumBands> stateL_{};
    std::array<BiquadState, kNumBands> stateR_{};
    std::atomic<int> activePreset_{0};

    // Procedural audio state
    double sampleClock_ = 0.0;
    double kickPhase_ = 0.0;
    double bassPhase_ = 0.0;
    float hatPrevL_ = 0.0f, hatPrevR_ = 0.0f;
    uint32_t rngState_ = 0xA341316Cu;
    std::array<float, 7> pkL_{};
    std::array<float, 7> pkR_{};

    // Optional loaded audio file
    mutable std::mutex fileMutex_;
    std::vector<float> loadedFileStereo_;
    size_t loadedFileFrames_ = 0;
    size_t loadedFilePos_ = 0;
    std::string loadedFileName_;

    // Pre/Post analysis rings
    std::array<float, kRingSize> preRingL_{};
    std::array<float, kRingSize> preRingR_{};
    std::array<float, kRingSize> postRingL_{};
    std::array<float, kRingSize> postRingR_{};
    std::atomic<size_t> ringWritePos_{0};

    // Telemetry
    std::atomic<float> peakL_{0.0f}, peakR_{0.0f};
    std::atomic<float> rmsL_{0.0f}, rmsR_{0.0f};
    std::atomic<float> correlation_{0.85f};
    std::atomic<float> midLevel_{0.3f}, sideLevel_{0.15f};
    std::atomic<float> lufsEstimate_{-14.0f};
    std::atomic<uint64_t> audioCallbacksSeen_{0};

    // SDL3 audio
    SDL_AudioDeviceID audioDevice_ = 0;
    SDL_AudioStream* audioStream_ = nullptr;
    std::array<float, 4096> callbackScratch_{};
};

} // namespace clarity
