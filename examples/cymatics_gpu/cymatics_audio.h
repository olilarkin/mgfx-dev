#pragma once

#include "mgfx_rtsan.h"
#include "mgfx_audio_decode.h"

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_log.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace cymatics {

static constexpr int kSampleRate = 44100;
static constexpr size_t kRingSize = 16384;

enum class AudioMode : int {
    CymaticPulse = 0,
    DeepAmbient = 1,
    CyberBreak = 2,
    AudioFile = 3
};

class CymaticsAudioEngine {
public:
    CymaticsAudioEngine() {
        initAudio();
    }

    ~CymaticsAudioEngine() {
        shutdownAudio();
    }

    CymaticsAudioEngine(const CymaticsAudioEngine&) = delete;
    CymaticsAudioEngine& operator=(const CymaticsAudioEngine&) = delete;

    std::atomic<int> mode{static_cast<int>(AudioMode::CymaticPulse)};
    std::atomic<bool> muted{false};

    bool loadAudioFile(const std::string& path) {
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f) return false;
        auto sz = f.tellg();
        if (sz <= 0) return false;
        f.seekg(0, std::ios::beg);
        std::vector<uint8_t> raw(static_cast<size_t>(sz));
        if (!f.read(reinterpret_cast<char*>(raw.data()), sz)) return false;

        std::string ext = std::filesystem::path(path).extension().string();
        mgfx::AudioData decoded = mgfx::audio::decode(raw.data(), raw.size(), ext);
        if (!decoded.isValid()) return false;

        size_t frames = decoded.samples.size() / static_cast<size_t>(std::max(decoded.channels, 1));
        std::vector<float> stereo(frames * 2);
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
            fileStereo_ = std::move(stereo);
            fileFrames_ = frames;
            filePos_ = 0;
        }
        mode.store(static_cast<int>(AudioMode::AudioFile), std::memory_order_relaxed);
        return true;
    }

    void readRecentAudio(float* outL, float* outR, size_t count) const {
        size_t wp = ringWritePos_.load(std::memory_order_acquire);
        for (size_t i = 0; i < count; ++i) {
            size_t idx = (wp + kRingSize - count + i) % kRingSize;
            outL[i] = ringL_[idx];
            outR[i] = ringR_[idx];
        }
    }

    void pumpIfSilent(float dt) {
        if (callbacksSeen_.load(std::memory_order_relaxed) > 0) return;
        int samples = std::clamp(static_cast<int>(dt * static_cast<float>(kSampleRate)), 128, 2048);
        std::array<float, 4096> dummy{};
        renderBlock(dummy.data(), samples);
    }

private:
    void initAudio() {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return;
        SDL_AudioSpec spec{};
        spec.freq = kSampleRate;
        spec.format = SDL_AUDIO_F32;
        spec.channels = 2;
        device_ = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
        if (!device_) return;
        stream_ = SDL_CreateAudioStream(&spec, &spec);
        if (!stream_) {
            SDL_CloseAudioDevice(device_);
            device_ = 0;
            return;
        }
        SDL_BindAudioStream(device_, stream_);
        SDL_SetAudioStreamGetCallback(stream_, &CymaticsAudioEngine::audioCallback, this);
        SDL_ResumeAudioDevice(device_);
    }

    void shutdownAudio() {
        if (stream_) {
            SDL_SetAudioStreamGetCallback(stream_, nullptr, nullptr);
            SDL_DestroyAudioStream(stream_);
            stream_ = nullptr;
        }
        if (device_) {
            SDL_CloseAudioDevice(device_);
            device_ = 0;
        }
    }

    static void SDLCALL audioCallback(void* userdata, SDL_AudioStream* stream,
                                      int additionalAmount, int /*totalAmount*/) {
        mgfx::ScopedRealtimeCheck rtsanCheck;
        auto* self = static_cast<CymaticsAudioEngine*>(userdata);
        if (additionalAmount <= 0) return;
        self->callbacksSeen_.fetch_add(1, std::memory_order_relaxed);
        int frames = std::min(additionalAmount / static_cast<int>(sizeof(float) * 2), 2048);
        if (frames <= 0) return;
        self->renderBlock(self->scratch_.data(), frames);
        {
            mgfx::ScopedRealtimeDisable suppress;
            SDL_PutAudioStreamData(stream, self->scratch_.data(),
                                   frames * static_cast<int>(sizeof(float) * 2));
        }
    }

    inline float nextNoise() {
        rng_ = rng_ * 1664525u + 1013904223u;
        return (static_cast<float>(rng_ & 0xFFFFu) / 32768.0f) - 1.0f;
    }

    void renderBlock(float* outStereo, int numFrames) {
        const auto m = static_cast<AudioMode>(mode.load(std::memory_order_relaxed));
        const bool isMuted = muted.load(std::memory_order_relaxed);
        const double invSr = 1.0 / static_cast<double>(kSampleRate);
        const double twoPi = 2.0 * M_PI;
        size_t wp = ringWritePos_.load(std::memory_order_relaxed);

        for (int n = 0; n < numFrames; ++n) {
            float l = 0.0f, r = 0.0f;
            if (m == AudioMode::AudioFile) {
                mgfx::ScopedRealtimeDisable suppress;
                std::unique_lock<std::mutex> lock(fileMutex_, std::try_to_lock);
                if (lock.owns_lock() && fileFrames_ > 0) {
                    l = fileStereo_[filePos_ * 2];
                    r = fileStereo_[filePos_ * 2 + 1];
                    filePos_ = (filePos_ + 1) % fileFrames_;
                }
            } else {
                clock_ += invSr;
                double t = clock_;
                if (m == AudioMode::DeepAmbient) {
                    // Lush resonant harmonic drones + crystalline shimmering overtones
                    static const double freqs[5] = {65.41, 130.81, 196.0, 293.66, 392.0};
                    float sL = 0.0f, sR = 0.0f;
                    for (int k = 0; k < 5; ++k) {
                        double f = freqs[k] * (1.0 + 0.004 * std::sin(t * (0.25 + 0.12 * k)));
                        double amp = (0.30 / (1.0 + 0.4 * k)) * (0.65 + 0.35 * std::sin(t * (0.3 + 0.17 * k) + k));
                        sL += static_cast<float>(amp * std::sin(twoPi * f * t));
                        sR += static_cast<float>(amp * std::sin(twoPi * f * 1.003 * t + 0.7));
                    }
                    // Bell ping every 1.6s
                    double bp = std::fmod(t, 1.6);
                    int bIdx = static_cast<int>(t / 1.6) % 4;
                    static const double bellF[4] = {587.33, 783.99, 880.0, 1174.66};
                    float bell = static_cast<float>(std::exp(-bp * 3.8) * std::sin(twoPi * bellF[bIdx] * t + 1.8 * std::exp(-bp * 6.0) * std::sin(twoPi * bellF[bIdx] * 2.0 * t)));
                    l = std::tanh(sL + bell * 0.25f);
                    r = std::tanh(sR + bell * 0.22f);
                } else {
                    // CymaticPulse (124 BPM) or CyberBreak (136 BPM)
                    double bpm = (m == AudioMode::CyberBreak) ? 136.0 : 124.0;
                    double beatDur = 60.0 / bpm;
                    double step16Dur = beatDur * 0.25;
                    double step16Pos = std::fmod(t, step16Dur) / step16Dur;
                    int step16 = static_cast<int>(t / step16Dur) % 16;
                    int bar = static_cast<int>(t / (beatDur * 4.0)) % 4;

                    // Kick
                    bool hitKick = (m == AudioMode::CymaticPulse)
                                   ? (step16 % 4 == 0)
                                   : (step16 == 0 || step16 == 6 || step16 == 10);
                    if (hitKick && step16Pos < 0.04) kickEnv_ = 1.0;
                    kickEnv_ *= 0.99962;
                    double kFreq = 44.0 + 150.0 * kickEnv_ * kickEnv_ * kickEnv_;
                    kickPhase_ += kFreq * invSr;
                    if (kickPhase_ >= 1.0) kickPhase_ -= 1.0;
                    float kick = static_cast<float>(std::sin(twoPi * kickPhase_) * kickEnv_) * 0.52f;

                    // Resonant bassline
                    static const double roots[4] = {55.0, 65.41, 73.42, 49.0};
                    double bf = roots[bar] * ((step16 % 4 == 2) ? 2.0 : 1.0);
                    bassPhase_ += bf * invSr;
                    if (bassPhase_ >= 1.0) bassPhase_ -= 1.0;
                    float bEnv = static_cast<float>(std::exp(-step16Pos * 4.8));
                    float bass = static_cast<float>(std::sin(twoPi * bassPhase_) + 0.5 * std::sin(twoPi * 2.0 * bassPhase_)
                                                    + 0.25 * std::sin(twoPi * 3.0 * bassPhase_)) * bEnv * 0.28f;

                    // Stereo hypnotic arpeggio
                    static const double arpNotes[8] = {220.0, 329.63, 440.0, 523.25, 659.25, 523.25, 440.0, 392.0};
                    double af = arpNotes[step16 & 7] * (bar == 2 ? 1.12246 : 1.0);
                    arpPhaseL_ += af * 0.997 * invSr;
                    arpPhaseR_ += af * 1.003 * invSr;
                    if (arpPhaseL_ >= 1.0) arpPhaseL_ -= 1.0;
                    if (arpPhaseR_ >= 1.0) arpPhaseR_ -= 1.0;
                    float aEnv = static_cast<float>(std::exp(-step16Pos * 7.5)) * 0.22f;
                    float arpL = static_cast<float>(std::sin(twoPi * arpPhaseL_) + 0.4 * std::sin(twoPi * 3.0 * arpPhaseL_)) * aEnv;
                    float arpR = static_cast<float>(std::sin(twoPi * arpPhaseR_) + 0.4 * std::sin(twoPi * 3.0 * arpPhaseR_)) * aEnv;

                    // Crisp snare/hat burst
                    float perc = 0.0f;
                    if (step16 == 4 || step16 == 12) {
                        perc = nextNoise() * static_cast<float>(std::exp(-step16Pos * 14.0)) * 0.24f;
                    } else if (step16 % 2 == 1) {
                        float w = nextNoise();
                        float hp = w - hatPrev_; hatPrev_ = w * 0.7f + hatPrev_ * 0.3f;
                        perc = hp * static_cast<float>(std::exp(-step16Pos * 28.0)) * 0.16f;
                    }

                    l = std::tanh(kick + bass + arpL + perc);
                    r = std::tanh(kick + bass + arpR + perc * 0.95f);
                }
            }

            ringL_[wp] = l;
            ringR_[wp] = r;
            wp = (wp + 1) % kRingSize;

            if (isMuted) {
                outStereo[static_cast<size_t>(n) * 2] = 0.0f;
                outStereo[static_cast<size_t>(n) * 2 + 1] = 0.0f;
            } else {
                outStereo[static_cast<size_t>(n) * 2] = l * 0.58f;
                outStereo[static_cast<size_t>(n) * 2 + 1] = r * 0.58f;
            }
        }
        ringWritePos_.store(wp, std::memory_order_release);
    }

    double clock_ = 0.0;
    double kickPhase_ = 0.0, kickEnv_ = 0.0;
    double bassPhase_ = 0.0;
    double arpPhaseL_ = 0.0, arpPhaseR_ = 0.0;
    float hatPrev_ = 0.0f;
    uint32_t rng_ = 0x517CC1B7u;

    mutable std::mutex fileMutex_;
    std::vector<float> fileStereo_;
    size_t fileFrames_ = 0;
    size_t filePos_ = 0;

    std::array<float, kRingSize> ringL_{};
    std::array<float, kRingSize> ringR_{};
    std::atomic<size_t> ringWritePos_{0};
    std::atomic<uint64_t> callbacksSeen_{0};

    SDL_AudioDeviceID device_ = 0;
    SDL_AudioStream* stream_ = nullptr;
    std::array<float, 4096> scratch_{};
};

} // namespace cymatics
