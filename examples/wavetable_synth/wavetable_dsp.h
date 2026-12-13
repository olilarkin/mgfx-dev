#pragma once

#include "mgfx_rtsan.h"
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_log.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace aura {

static constexpr int kSampleRate = 44100;
static constexpr int kNumFrames = 64;       // Wavetable Z-slices
static constexpr int kFrameSize = 256;      // Samples per wavetable cycle
static constexpr int kMaxVoices = 8;
static constexpr int kNumBanks = 5;
static constexpr size_t kAudioRingSize = 16384;

enum class FilterMode : int {
    LowPass = 0,
    BandPass = 1,
    HighPass = 2
};

enum class LfoShape : int {
    Sine = 0,
    Triangle = 1,
    Saw = 2,
    SampleHold = 3
};

struct SynthParams {
    std::atomic<int> bank{0};
    std::atomic<float> morph{0.32f};        // 0..1 wavetable Z position
    std::atomic<float> warp{0.18f};         // 0..1 phase warp / wavefold
    std::atomic<float> unisonSpread{0.45f}; // 0..1 stereo unison spread
    std::atomic<float> detune{0.28f};       // 0..1 detune cents

    std::atomic<int> filterMode{0};         // FilterMode
    std::atomic<float> cutoff{0.62f};       // 0..1 normalized log freq (40Hz..16kHz)
    std::atomic<float> resonance{0.35f};    // 0..1
    std::atomic<float> envToFilter{0.42f};  // -1..1

    std::atomic<float> attack{0.08f};       // 0..1 (2ms..2.5s)
    std::atomic<float> decay{0.38f};        // 0..1 (10ms..3s)
    std::atomic<float> sustain{0.62f};      // 0..1
    std::atomic<float> release{0.42f};      // 0..1 (20ms..4s)

    std::atomic<int> lfoShape{0};           // LfoShape
    std::atomic<float> lfoRate{0.32f};      // 0..1 (0.08Hz..8Hz)
    std::atomic<float> lfoToMorph{0.38f};   // 0..1
    std::atomic<float> lfoToCutoff{0.22f};  // 0..1

    std::atomic<float> chorusMix{0.38f};    // 0..1
    std::atomic<float> delayMix{0.34f};     // 0..1
    std::atomic<float> delayTime{0.375f};   // seconds (sync-ish)
    std::atomic<float> masterVolume{0.72f}; // 0..1

    std::atomic<bool> autoJam{true};
    std::atomic<bool> audioMuted{false};
};

struct PresetDef {
    const char* name;
    int bank;
    float morph, warp, unisonSpread, detune;
    int filterMode;
    float cutoff, resonance, envToFilter;
    float attack, decay, sustain, release;
    int lfoShape;
    float lfoRate, lfoToMorph, lfoToCutoff;
    float chorusMix, delayMix;
    int arpMode; // 0=Lush Chords, 1=Cyber Arp, 2=Acid Bass, 3=Glass Pluck, 4=Deep Reese
};

inline const std::array<PresetDef, 5>& getPresets() {
    static const std::array<PresetDef, 5> presets = {{
        {"Solar Pad", 0, 0.30f, 0.16f, 0.65f, 0.35f, 0, 0.56f, 0.28f, 0.38f,
         0.28f, 0.45f, 0.72f, 0.58f, 0, 0.22f, 0.44f, 0.24f, 0.52f, 0.40f, 0},
        {"Cyber Arp", 1, 0.48f, 0.34f, 0.42f, 0.22f, 0, 0.50f, 0.48f, 0.55f,
         0.02f, 0.26f, 0.28f, 0.26f, 1, 0.38f, 0.36f, 0.28f, 0.30f, 0.44f, 1},
        {"Acid Pulse", 4, 0.60f, 0.52f, 0.25f, 0.18f, 0, 0.38f, 0.68f, 0.68f,
         0.01f, 0.20f, 0.22f, 0.18f, 2, 0.45f, 0.32f, 0.34f, 0.18f, 0.32f, 2},
        {"Crystal Bell", 2, 0.42f, 0.22f, 0.55f, 0.28f, 1, 0.68f, 0.32f, 0.40f,
         0.01f, 0.42f, 0.18f, 0.55f, 0, 0.30f, 0.42f, 0.18f, 0.46f, 0.50f, 3},
        {"Velvet Choir", 3, 0.35f, 0.12f, 0.78f, 0.42f, 0, 0.62f, 0.24f, 0.30f,
         0.34f, 0.50f, 0.80f, 0.64f, 0, 0.18f, 0.52f, 0.20f, 0.60f, 0.42f, 0}
    }};
    return presets;
}

inline const char* getBankName(int bank) {
    static const char* names[kNumBanks] = {
        "Harmonic Morph", "Acid Formant", "FM Glass Bell", "Spectral Choir", "Sub Fold"
    };
    return names[std::clamp(bank, 0, kNumBanks - 1)];
}

inline float normToCutoffHz(float norm) {
    float n = std::clamp(norm, 0.0f, 1.0f);
    return 40.0f * std::pow(400.0f, n); // 40 Hz .. 16,000 Hz
}

inline float cutoffHzToNorm(float hz) {
    float c = std::clamp(hz, 40.0f, 16000.0f);
    return std::log(c / 40.0f) / std::log(400.0f);
}

inline float normToAttackSec(float n) { return 0.003f + n * n * 1.8f; }
inline float normToDecaySec(float n)  { return 0.015f + n * n * 2.2f; }
inline float normToReleaseSec(float n){ return 0.020f + n * n * 2.8f; }
inline float normToLfoHz(float n)     { return 0.08f * std::pow(100.0f, std::clamp(n, 0.0f, 1.0f)); }

struct NoteEvent {
    int midiNote = 60;
    float velocity = 0.8f;
    bool isNoteOn = true;
};

class WavetableSynthEngine {
public:
    WavetableSynthEngine() {
        generateAllBanks();
        applyPreset(0);
        initAudio();
    }

    ~WavetableSynthEngine() {
        shutdownAudio();
    }

    WavetableSynthEngine(const WavetableSynthEngine&) = delete;
    WavetableSynthEngine& operator=(const WavetableSynthEngine&) = delete;

    SynthParams& params() { return params_; }
    const SynthParams& params() const { return params_; }

    void applyPreset(int idx) {
        const auto& presets = getPresets();
        idx = std::clamp(idx, 0, static_cast<int>(presets.size()) - 1);
        activePreset_.store(idx, std::memory_order_relaxed);
        const auto& p = presets[static_cast<size_t>(idx)];
        params_.bank.store(p.bank, std::memory_order_relaxed);
        params_.morph.store(p.morph, std::memory_order_relaxed);
        params_.warp.store(p.warp, std::memory_order_relaxed);
        params_.unisonSpread.store(p.unisonSpread, std::memory_order_relaxed);
        params_.detune.store(p.detune, std::memory_order_relaxed);
        params_.filterMode.store(p.filterMode, std::memory_order_relaxed);
        params_.cutoff.store(p.cutoff, std::memory_order_relaxed);
        params_.resonance.store(p.resonance, std::memory_order_relaxed);
        params_.envToFilter.store(p.envToFilter, std::memory_order_relaxed);
        params_.attack.store(p.attack, std::memory_order_relaxed);
        params_.decay.store(p.decay, std::memory_order_relaxed);
        params_.sustain.store(p.sustain, std::memory_order_relaxed);
        params_.release.store(p.release, std::memory_order_relaxed);
        params_.lfoShape.store(p.lfoShape, std::memory_order_relaxed);
        params_.lfoRate.store(p.lfoRate, std::memory_order_relaxed);
        params_.lfoToMorph.store(p.lfoToMorph, std::memory_order_relaxed);
        params_.lfoToCutoff.store(p.lfoToCutoff, std::memory_order_relaxed);
        params_.chorusMix.store(p.chorusMix, std::memory_order_relaxed);
        params_.delayMix.store(p.delayMix, std::memory_order_relaxed);
        arpPattern_.store(p.arpMode, std::memory_order_relaxed);
    }

    int activePreset() const { return activePreset_.load(std::memory_order_relaxed); }

    // Push note event from UI thread (lock-free SPSC)
    void noteOn(int midiNote, float velocity = 0.85f) {
        pushNoteEvent({midiNote, velocity, true});
    }

    void noteOff(int midiNote) {
        pushNoteEvent({midiNote, 0.0f, false});
    }

    // Access wavetable data for 3D visualization (immutable after construction)
    const std::array<std::array<float, kFrameSize>, kNumFrames>& bankData(int bankIdx) const {
        int b = std::clamp(bankIdx, 0, kNumBanks - 1);
        return banks_[static_cast<size_t>(b)];
    }

    // Telemetry for UI thread
    float liveLfoValue() const { return liveLfo_.load(std::memory_order_relaxed); }
    float liveLfoPhase() const { return liveLfoPhase_.load(std::memory_order_relaxed); }
    float liveModMorph() const { return liveModMorph_.load(std::memory_order_relaxed); }
    float liveModCutoff() const { return liveModCutoff_.load(std::memory_order_relaxed); }
    float liveEnvLevel() const { return liveEnvLevel_.load(std::memory_order_relaxed); }
    float liveEnvProgress() const { return liveEnvProgress_.load(std::memory_order_relaxed); }
    int activeVoiceCount() const { return activeVoices_.load(std::memory_order_relaxed); }
    float peakL() const { return peakL_.load(std::memory_order_relaxed); }
    float peakR() const { return peakR_.load(std::memory_order_relaxed); }
    float rmsL() const { return rmsL_.load(std::memory_order_relaxed); }
    float rmsR() const { return rmsR_.load(std::memory_order_relaxed); }

    // Bitmask of active notes in range [48..77] (C3..F5, 30 keys)
    uint64_t activeNoteMask() const { return activeNoteMask_.load(std::memory_order_relaxed); }

    // Copy latest stereo samples from ring buffer for FFT & oscilloscope
    void readRecentAudio(float* outL, float* outR, size_t count) const {
        size_t wp = ringWritePos_.load(std::memory_order_acquire);
        for (size_t i = 0; i < count; ++i) {
            size_t idx = (wp + kAudioRingSize - count + i) % kAudioRingSize;
            outL[i] = ringL_[idx];
            outR[i] = ringR_[idx];
        }
    }

    // Advance engine offline (e.g., if no audio device in headless CI)
    void pumpIfSilent(float dt) {
        if (audioCallbacksSeen_.load(std::memory_order_relaxed) > 0) return;
        int samples = std::clamp(static_cast<int>(dt * static_cast<float>(kSampleRate)), 64, 2048);
        std::array<float, 4096> dummy{};
        renderAudioBlock(dummy.data(), samples);
    }

    // Evaluate 2-pole SVF magnitude response at given frequency for UI plot
    float evaluateFilterMagnitudeDb(float freqHz) const {
        float cutHz = normToCutoffHz(liveModCutoff());
        float reso = params_.resonance.load(std::memory_order_relaxed);
        int mode = params_.filterMode.load(std::memory_order_relaxed);
        float q = 0.65f + reso * reso * 9.5f;
        float w = freqHz / std::max(cutHz, 1.0f);
        float w2 = w * w;
        float denomRe = 1.0f - w2;
        float denomIm = w / q;
        float denomMag = std::sqrt(denomRe * denomRe + denomIm * denomIm);
        float numMag = 1.0f;
        if (mode == 1) numMag = w / q;      // BandPass
        else if (mode == 2) numMag = w2;    // HighPass
        float mag = numMag / std::max(denomMag, 1e-5f);
        return 20.0f * std::log10(std::max(mag, 1e-4f));
    }

private:
    struct Voice {
        bool active = false;
        bool gate = false;
        int midiNote = 60;
        float velocity = 0.8f;
        float freq = 261.63f;
        std::array<double, 3> phase = {0.0, 0.33, 0.67}; // 3-voice unison

        // ADSR state
        enum class Stage { Idle, Attack, Decay, Sustain, Release } stage = Stage::Idle;
        float env = 0.0f;
        float stageTime = 0.0f;
        float releaseStart = 0.0f;

        // 2-pole SVF state (L and R)
        float ic1L = 0.0f, ic2L = 0.0f;
        float ic1R = 0.0f, ic2R = 0.0f;
        uint64_t age = 0;
    };

    void generateAllBanks() {
        const float twoPi = static_cast<float>(2.0 * M_PI);
        for (int b = 0; b < kNumBanks; ++b) {
            for (int f = 0; f < kNumFrames; ++f) {
                float z = static_cast<float>(f) / static_cast<float>(kNumFrames - 1);
                float maxAbs = 1e-5f;
                for (int s = 0; s < kFrameSize; ++s) {
                    float p = static_cast<float>(s) / static_cast<float>(kFrameSize);
                    float ang = p * twoPi;
                    float v = 0.0f;

                    switch (b) {
                        case 0: { // Harmonic Morph: warm sine -> lush saw -> formant ridge -> shimmer
                            int maxH = 1 + static_cast<int>(z * 18.0f);
                            for (int h = 1; h <= maxH; ++h) {
                                float hf = static_cast<float>(h);
                                float roll = 1.0f / std::pow(hf, 1.35f - z * 0.55f);
                                float bell = std::exp(-0.18f * std::pow(hf - (2.0f + z * 10.0f), 2.0f));
                                float amp = roll * (0.65f + 0.9f * bell);
                                v += amp * std::sin(hf * ang + z * 0.8f * hf);
                            }
                            break;
                        }
                        case 1: { // Acid Formant: sweeping resonant sync-like ripples
                            float formFreq = 2.0f + z * 11.0f;
                            float carrier = std::sin(ang);
                            float saw = 0.0f;
                            for (int h = 1; h <= 14; ++h) {
                                float hf = static_cast<float>(h);
                                float peak = std::exp(-0.22f * (hf - formFreq) * (hf - formFreq));
                                saw += (0.35f / hf + 0.95f * peak) * std::sin(hf * ang);
                            }
                            v = saw * (0.7f + 0.3f * std::cos(ang)) + 0.25f * std::sin(ang * formFreq) * (0.5f - 0.5f * carrier);
                            break;
                        }
                        case 2: { // FM Glass Bell: evolving FM index & modulator ratio
                            float idx = 0.3f + z * 4.8f;
                            float mod1 = std::sin(2.0f * ang);
                            float mod2 = std::sin(3.0f * ang + z * 2.4f);
                            v = std::sin(ang + idx * 0.65f * mod1 + idx * 0.35f * mod2)
                                + 0.35f * z * std::sin(4.0f * ang + 1.5f * mod1);
                            break;
                        }
                        case 3: { // Spectral Choir: A -> E -> I -> O -> U vowel harmonics
                            float f1 = 2.5f + 2.5f * std::sin(z * static_cast<float>(M_PI));
                            float f2 = 6.0f + 7.0f * std::sin(z * twoPi * 0.75f + 0.4f);
                            float f3 = 11.0f + 4.0f * z;
                            for (int h = 1; h <= 18; ++h) {
                                float hf = static_cast<float>(h);
                                float g1 = std::exp(-0.45f * (hf - f1) * (hf - f1));
                                float g2 = 0.75f * std::exp(-0.28f * (hf - f2) * (hf - f2));
                                float g3 = 0.45f * std::exp(-0.20f * (hf - f3) * (hf - f3));
                                v += (0.25f / hf + g1 + g2 + g3) * std::sin(hf * ang);
                            }
                            break;
                        }
                        case 4: { // Sub Fold: clean sub sine -> multi-stage wavefolder
                            float base = std::sin(ang) + 0.35f * z * std::sin(2.0f * ang + 0.5f);
                            float drive = 1.0f + z * 5.2f;
                            v = std::sin(base * drive) + 0.35f * std::tanh(base * (1.0f + z * 3.0f));
                            break;
                        }
                    }

                    banks_[static_cast<size_t>(b)][static_cast<size_t>(f)][static_cast<size_t>(s)] = v;
                    maxAbs = std::max(maxAbs, std::abs(v));
                }
                // Normalize each slice to peak 0.92
                float inv = 0.92f / maxAbs;
                for (int s = 0; s < kFrameSize; ++s) {
                    banks_[static_cast<size_t>(b)][static_cast<size_t>(f)][static_cast<size_t>(s)] *= inv;
                }
            }
        }
    }

    void initAudio() {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            SDL_Log("WavetableSynthEngine: Failed to init audio subsystem: %s", SDL_GetError());
            return;
        }
        SDL_AudioSpec spec{};
        spec.freq = kSampleRate;
        spec.format = SDL_AUDIO_F32;
        spec.channels = 2;

        audioDevice_ = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
        if (!audioDevice_) {
            SDL_Log("WavetableSynthEngine: Failed to open audio device: %s", SDL_GetError());
            return;
        }
        audioStream_ = SDL_CreateAudioStream(&spec, &spec);
        if (!audioStream_) {
            SDL_CloseAudioDevice(audioDevice_);
            audioDevice_ = 0;
            return;
        }
        SDL_BindAudioStream(audioDevice_, audioStream_);
        SDL_SetAudioStreamGetCallback(audioStream_, &WavetableSynthEngine::audioCallback, this);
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
        auto* self = static_cast<WavetableSynthEngine*>(userdata);
        if (additionalAmount <= 0) return;
        self->audioCallbacksSeen_.fetch_add(1, std::memory_order_relaxed);

        int frames = additionalAmount / static_cast<int>(sizeof(float) * 2);
        frames = std::min(frames, 2048);
        if (frames <= 0) return;

        self->renderAudioBlock(self->callbackScratch_.data(), frames);

        {
            mgfx::ScopedRealtimeDisable suppress;
            SDL_PutAudioStreamData(stream, self->callbackScratch_.data(),
                                   frames * static_cast<int>(sizeof(float) * 2));
        }
    }

    void pushNoteEvent(const NoteEvent& ev) {
        size_t head = noteQueueHead_.load(std::memory_order_relaxed);
        size_t next = (head + 1) % kNoteQueueSize;
        if (next != noteQueueTail_.load(std::memory_order_acquire)) {
            noteQueue_[head] = ev;
            noteQueueHead_.store(next, std::memory_order_release);
        }
    }

    void processNoteQueue() {
        size_t tail = noteQueueTail_.load(std::memory_order_relaxed);
        size_t head = noteQueueHead_.load(std::memory_order_acquire);
        while (tail != head) {
            const NoteEvent& ev = noteQueue_[tail];
            if (ev.isNoteOn) {
                triggerVoice(ev.midiNote, ev.velocity);
            } else {
                releaseVoice(ev.midiNote);
            }
            tail = (tail + 1) % kNoteQueueSize;
        }
        noteQueueTail_.store(tail, std::memory_order_release);
    }

    void triggerVoice(int midiNote, float velocity) {
        // Reuse existing voice for same note or find oldest/inactive
        int bestIdx = -1;
        uint64_t oldestAge = UINT64_MAX;
        for (int i = 0; i < kMaxVoices; ++i) {
            if (voices_[static_cast<size_t>(i)].active &&
                voices_[static_cast<size_t>(i)].midiNote == midiNote) {
                bestIdx = i;
                break;
            }
            if (!voices_[static_cast<size_t>(i)].active) {
                bestIdx = i;
                break;
            }
            if (voices_[static_cast<size_t>(i)].age < oldestAge) {
                oldestAge = voices_[static_cast<size_t>(i)].age;
                bestIdx = i;
            }
        }
        if (bestIdx < 0) bestIdx = 0;

        auto& v = voices_[static_cast<size_t>(bestIdx)];
        v.active = true;
        v.gate = true;
        v.midiNote = midiNote;
        v.velocity = velocity;
        v.freq = 440.0f * std::pow(2.0f, (static_cast<float>(midiNote) - 69.0f) / 12.0f);
        v.stage = Voice::Stage::Attack;
        v.stageTime = 0.0f;
        v.age = ++voiceCounter_;
        if (v.env < 0.01f) {
            v.phase = {0.0, 0.333, 0.666};
            v.ic1L = v.ic2L = v.ic1R = v.ic2R = 0.0f;
        }
    }

    void releaseVoice(int midiNote) {
        for (auto& v : voices_) {
            if (v.active && v.gate && v.midiNote == midiNote) {
                v.gate = false;
                v.stage = Voice::Stage::Release;
                v.stageTime = 0.0f;
                v.releaseStart = v.env;
            }
        }
    }

    void tickAutoJam(int numSamples) {
        bool jamOn = params_.autoJam.load(std::memory_order_relaxed);
        if (!jamOn) {
            if (lastJamNote_ >= 0) {
                releaseVoice(lastJamNote_);
                lastJamNote_ = -1;
            }
            for (int n : lastJamChord_) {
                if (n >= 0) releaseVoice(n);
            }
            lastJamChord_.fill(-1);
            return;
        }

        int mode = arpPattern_.load(std::memory_order_relaxed);
        double dt = static_cast<double>(numSamples) / static_cast<double>(kSampleRate);
        jamClock_ += dt;

        // Lush chord progression or rhythmic arpeggio
        if (mode == 0) { // Lush evolving 4-note chords every 2.4s (D minor 9 -> Bb maj7 -> F maj9 -> C add9)
            static const int chords[4][4] = {
                {50, 57, 60, 64}, // Dm9
                {46, 53, 57, 62}, // Bbmaj7
                {53, 57, 60, 67}, // Fmaj9
                {48, 55, 62, 64}  // Cadd9
            };
            double stepDur = 2.4;
            if (jamClock_ >= stepDur || jamStep_ == 0) {
                if (jamClock_ >= stepDur) jamClock_ -= stepDur;
                for (int n : lastJamChord_) {
                    if (n >= 0) releaseVoice(n);
                }
                int cIdx = (jamStep_++) % 4;
                for (int k = 0; k < 4; ++k) {
                    int note = chords[cIdx][k];
                    triggerVoice(note, 0.72f);
                    lastJamChord_[static_cast<size_t>(k)] = note;
                }
            }
        } else {
            // Clear any lingering chord
            for (int n : lastJamChord_) {
                if (n >= 0) releaseVoice(n);
            }
            lastJamChord_.fill(-1);

            static const int cyberArp[16] = {
                50, 57, 60, 64, 67, 64, 60, 57,
                46, 53, 57, 62, 65, 62, 57, 53
            };
            static const int acidBass[16] = {
                48, 48, 60, 48, 51, 48, 55, 58,
                48, 48, 60, 55, 53, 51, 55, 51
            };
            static const int glassPluck[16] = {
                57, 64, 67, 72, 76, 72, 67, 64,
                53, 60, 65, 69, 72, 69, 65, 60
            };

            const int* seq = (mode == 1) ? cyberArp : (mode == 2 ? acidBass : glassPluck);
            double stepDur = (mode == 2) ? 0.165 : (mode == 3 ? 0.22 : 0.15);

            if (lastJamNote_ >= 0 && jamClock_ >= stepDur * 0.65) {
                releaseVoice(lastJamNote_);
                lastJamNote_ = -1;
            }
            if (jamClock_ >= stepDur || jamStep_ == 0) {
                if (jamClock_ >= stepDur) jamClock_ -= stepDur;
                if (lastJamNote_ >= 0) releaseVoice(lastJamNote_);
                int step = (jamStep_++) % 16;
                int note = seq[step];
                float vel = (step % 4 == 0) ? 0.92f : 0.70f;
                triggerVoice(note, vel);
                lastJamNote_ = note;
            }
        }
    }

    inline float sampleWavetable(int bankIdx, float zNorm, float phase01, float warp) const {
        // Apply phase warp / fold
        float p = phase01;
        if (warp > 0.001f) {
            float bend = 0.5f - warp * 0.36f;
            if (p < bend) {
                p = 0.5f * (p / std::max(bend, 0.05f));
            } else {
                p = 0.5f + 0.5f * ((p - bend) / std::max(1.0f - bend, 0.05f));
            }
        }
        p -= std::floor(p);

        float fPos = std::clamp(zNorm, 0.0f, 1.0f) * static_cast<float>(kNumFrames - 1);
        int f0 = static_cast<int>(fPos);
        int f1 = std::min(f0 + 1, kNumFrames - 1);
        float fFrac = fPos - static_cast<float>(f0);

        float sPos = p * static_cast<float>(kFrameSize);
        int s0 = static_cast<int>(sPos) % kFrameSize;
        int s1 = (s0 + 1) % kFrameSize;
        float sFrac = sPos - std::floor(sPos);

        const auto& bank = banks_[static_cast<size_t>(bankIdx)];
        float v00 = bank[static_cast<size_t>(f0)][static_cast<size_t>(s0)];
        float v01 = bank[static_cast<size_t>(f0)][static_cast<size_t>(s1)];
        float v10 = bank[static_cast<size_t>(f1)][static_cast<size_t>(s0)];
        float v11 = bank[static_cast<size_t>(f1)][static_cast<size_t>(s1)];

        float a = v00 + (v01 - v00) * sFrac;
        float b = v10 + (v11 - v10) * sFrac;
        float out = a + (b - a) * fFrac;

        if (warp > 0.35f) {
            float fold = (warp - 0.35f) * 2.2f;
            out = std::sin(out * (1.0f + fold));
        }
        return out;
    }

    void renderAudioBlock(float* outStereo, int numFrames) {
        processNoteQueue();
        tickAutoJam(numFrames);

        const int bankIdx = std::clamp(params_.bank.load(std::memory_order_relaxed), 0, kNumBanks - 1);
        const float baseMorph = params_.morph.load(std::memory_order_relaxed);
        const float warp = params_.warp.load(std::memory_order_relaxed);
        const float unisonSpread = params_.unisonSpread.load(std::memory_order_relaxed);
        const float detune = params_.detune.load(std::memory_order_relaxed);
        const int filterMode = params_.filterMode.load(std::memory_order_relaxed);
        const float baseCutoff = params_.cutoff.load(std::memory_order_relaxed);
        const float resonance = params_.resonance.load(std::memory_order_relaxed);
        const float envToFilter = params_.envToFilter.load(std::memory_order_relaxed);

        const float atkSec = normToAttackSec(params_.attack.load(std::memory_order_relaxed));
        const float decSec = normToDecaySec(params_.decay.load(std::memory_order_relaxed));
        const float susLvl = params_.sustain.load(std::memory_order_relaxed);
        const float relSec = normToReleaseSec(params_.release.load(std::memory_order_relaxed));

        const int lfoShape = params_.lfoShape.load(std::memory_order_relaxed);
        const float lfoHz = normToLfoHz(params_.lfoRate.load(std::memory_order_relaxed));
        const float lfoToMorph = params_.lfoToMorph.load(std::memory_order_relaxed);
        const float lfoToCutoff = params_.lfoToCutoff.load(std::memory_order_relaxed);

        const float chorusMix = params_.chorusMix.load(std::memory_order_relaxed);
        const float delayMix = params_.delayMix.load(std::memory_order_relaxed);
        const float masterVol = params_.masterVolume.load(std::memory_order_relaxed);
        const bool muted = params_.audioMuted.load(std::memory_order_relaxed);

        const float invSr = 1.0f / static_cast<float>(kSampleRate);
        const float qRes = 0.65f + resonance * resonance * 8.5f;
        const float kDamp = 1.0f / qRes;

        const float detuneRatios[3] = {
            1.0f - detune * 0.014f,
            1.0f,
            1.0f + detune * 0.014f
        };
        const float panL[3] = {0.5f + 0.45f * unisonSpread, 0.707f, 0.5f - 0.45f * unisonSpread};
        const float panR[3] = {0.5f - 0.45f * unisonSpread, 0.707f, 0.5f + 0.45f * unisonSpread};

        float blockPeakL = 0.0f, blockPeakR = 0.0f;
        float blockSumSqL = 0.0f, blockSumSqR = 0.0f;
        float lastLfoVal = 0.0f;
        float lastModMorph = baseMorph;
        float lastModCutoff = baseCutoff;
        float maxEnv = 0.0f;
        float maxEnvProg = 0.0f;

        size_t ringWp = ringWritePos_.load(std::memory_order_relaxed);

        for (int n = 0; n < numFrames; ++n) {
            // Advance LFO
            lfoPhase_ += static_cast<double>(lfoHz) * static_cast<double>(invSr);
            if (lfoPhase_ >= 1.0) {
                lfoPhase_ -= 1.0;
                // Deterministic pseudo-random S&H
                shSeed_ = shSeed_ * 1664525u + 1013904223u;
                shValue_ = (static_cast<float>(shSeed_ & 0xFFFFu) / 32768.0f) - 1.0f;
            }
            float lp = static_cast<float>(lfoPhase_);
            float lfoVal = 0.0f;
            switch (lfoShape) {
                case 0: lfoVal = std::sin(lp * static_cast<float>(2.0 * M_PI)); break;
                case 1: lfoVal = 1.0f - 4.0f * std::abs(lp - 0.5f); break;
                case 2: lfoVal = 1.0f - 2.0f * lp; break;
                case 3: lfoVal = shValue_; break;
            }
            lastLfoVal = lfoVal;

            float modMorph = std::clamp(baseMorph + lfoVal * lfoToMorph * 0.48f, 0.0f, 1.0f);
            lastModMorph = modMorph;

            float mixL = 0.0f, mixR = 0.0f;

            for (auto& v : voices_) {
                if (!v.active) continue;

                // ADSR update
                v.stageTime += invSr;
                switch (v.stage) {
                    case Voice::Stage::Attack:
                        v.env += invSr / atkSec;
                        if (v.env >= 1.0f) {
                            v.env = 1.0f;
                            v.stage = Voice::Stage::Decay;
                            v.stageTime = 0.0f;
                        }
                        break;
                    case Voice::Stage::Decay: {
                        float t = std::clamp(v.stageTime / decSec, 0.0f, 1.0f);
                        v.env = 1.0f + (susLvl - 1.0f) * (1.0f - std::pow(1.0f - t, 2.0f));
                        if (t >= 1.0f) {
                            v.env = susLvl;
                            v.stage = Voice::Stage::Sustain;
                            v.stageTime = 0.0f;
                        }
                        break;
                    }
                    case Voice::Stage::Sustain:
                        v.env += (susLvl - v.env) * 0.002f;
                        break;
                    case Voice::Stage::Release: {
                        float t = std::clamp(v.stageTime / relSec, 0.0f, 1.0f);
                        v.env = v.releaseStart * std::pow(1.0f - t, 2.2f);
                        if (t >= 1.0f || v.env < 0.0005f) {
                            v.env = 0.0f;
                            v.active = false;
                            v.stage = Voice::Stage::Idle;
                        }
                        break;
                    }
                    case Voice::Stage::Idle:
                        v.active = false;
                        break;
                }

                if (!v.active) continue;

                // 3-voice stereo unison wavetable oscillator
                float oscL = 0.0f, oscR = 0.0f;
                for (int u = 0; u < 3; ++u) {
                    double inc = static_cast<double>(v.freq * detuneRatios[u]) * static_cast<double>(invSr);
                    v.phase[static_cast<size_t>(u)] += inc;
                    if (v.phase[static_cast<size_t>(u)] >= 1.0) {
                        v.phase[static_cast<size_t>(u)] -= 1.0;
                    }
                    float s = sampleWavetable(bankIdx, modMorph,
                                              static_cast<float>(v.phase[static_cast<size_t>(u)]), warp);
                    oscL += s * panL[u];
                    oscR += s * panR[u];
                }
                oscL *= 0.28f;
                oscR *= 0.28f;

                // Per-voice resonant 2-pole Cytomic SVF
                float vCutoffNorm = std::clamp(baseCutoff + v.env * envToFilter * 0.45f
                                               + lfoVal * lfoToCutoff * 0.35f, 0.02f, 0.98f);
                if (v.env >= maxEnv) {
                    maxEnv = v.env;
                    lastModCutoff = vCutoffNorm;
                    if (v.stage == Voice::Stage::Attack) maxEnvProg = 0.25f * v.env;
                    else if (v.stage == Voice::Stage::Decay) maxEnvProg = 0.25f + 0.25f * std::min(v.stageTime / decSec, 1.0f);
                    else if (v.stage == Voice::Stage::Sustain) maxEnvProg = 0.65f;
                    else if (v.stage == Voice::Stage::Release) maxEnvProg = 0.75f + 0.25f * std::min(v.stageTime / relSec, 1.0f);
                }

                float cutHz = normToCutoffHz(vCutoffNorm);
                float g = std::tan(static_cast<float>(M_PI) * std::min(cutHz, 16500.0f) * invSr);
                float a1 = 1.0f / (1.0f + g * (g + kDamp));
                float a2 = g * a1;
                float a3 = g * a2;

                auto processSvf = [&](float in, float& ic1, float& ic2) -> float {
                    float v3 = in - ic2;
                    float v1 = a1 * ic1 + a2 * v3;
                    float v2 = ic2 + a2 * ic1 + a3 * v3;
                    ic1 = 2.0f * v1 - ic1;
                    ic2 = 2.0f * v2 - ic2;
                    if (filterMode == 1) return v1;                     // BP
                    if (filterMode == 2) return in - kDamp * v1 - v2;   // HP
                    return v2;                                          // LP
                };

                float fltL = processSvf(oscL, v.ic1L, v.ic2L);
                float fltR = processSvf(oscR, v.ic1R, v.ic2R);

                float gain = v.env * v.velocity;
                mixL += fltL * gain;
                mixR += fltR * gain;
            }

            // Stereo Chorus
            chorusPhase_ += 0.42 * static_cast<double>(invSr);
            if (chorusPhase_ >= 1.0) chorusPhase_ -= 1.0;
            float cLfo1 = std::sin(static_cast<float>(chorusPhase_ * 2.0 * M_PI));
            float cLfo2 = std::cos(static_cast<float>(chorusPhase_ * 2.0 * M_PI));
            chorusBufL_[chorusWp_] = mixL;
            chorusBufR_[chorusWp_] = mixR;
            auto readChorus = [&](const std::array<float, kChorusSize>& buf, float delaySamples) {
                float rp = static_cast<float>(chorusWp_) - delaySamples;
                while (rp < 0.0f) rp += static_cast<float>(kChorusSize);
                int i0 = static_cast<int>(rp) % kChorusSize;
                int i1 = (i0 + 1) % kChorusSize;
                float fr = rp - std::floor(rp);
                return buf[static_cast<size_t>(i0)] * (1.0f - fr) + buf[static_cast<size_t>(i1)] * fr;
            };
            float wetCL = readChorus(chorusBufL_, 520.0f + cLfo1 * 210.0f);
            float wetCR = readChorus(chorusBufR_, 560.0f + cLfo2 * 210.0f);
            chorusWp_ = (chorusWp_ + 1) % kChorusSize;
            mixL = mixL * (1.0f - 0.4f * chorusMix) + wetCL * (0.55f * chorusMix);
            mixR = mixR * (1.0f - 0.4f * chorusMix) + wetCR * (0.55f * chorusMix);

            // Ping-Pong Stereo Delay
            size_t dSamplesL = static_cast<size_t>(0.375f * static_cast<float>(kSampleRate));
            size_t dSamplesR = static_cast<size_t>(0.500f * static_cast<float>(kSampleRate));
            size_t rpL = (delayWp_ + kDelaySize - dSamplesL) % kDelaySize;
            size_t rpR = (delayWp_ + kDelaySize - dSamplesR) % kDelaySize;
            float dL = delayBufL_[rpL];
            float dR = delayBufR_[rpR];
            delayBufL_[delayWp_] = mixL + dR * 0.42f;
            delayBufR_[delayWp_] = mixR + dL * 0.42f;
            delayWp_ = (delayWp_ + 1) % kDelaySize;
            mixL += dL * delayMix * 0.55f;
            mixR += dR * delayMix * 0.55f;

            // Soft limiter + master volume
            float outL = std::tanh(mixL * 1.15f) * masterVol;
            float outR = std::tanh(mixR * 1.15f) * masterVol;

            // Write to analysis ring buffer even when muted so visuals stay alive if desired
            ringL_[ringWp] = outL;
            ringR_[ringWp] = outR;
            ringWp = (ringWp + 1) % kAudioRingSize;

            blockPeakL = std::max(blockPeakL, std::abs(outL));
            blockPeakR = std::max(blockPeakR, std::abs(outR));
            blockSumSqL += outL * outL;
            blockSumSqR += outR * outR;

            if (muted) {
                outStereo[static_cast<size_t>(n) * 2] = 0.0f;
                outStereo[static_cast<size_t>(n) * 2 + 1] = 0.0f;
            } else {
                outStereo[static_cast<size_t>(n) * 2] = outL;
                outStereo[static_cast<size_t>(n) * 2 + 1] = outR;
            }
        }

        ringWritePos_.store(ringWp, std::memory_order_release);

        // Update UI telemetry atomics
        int count = 0;
        uint64_t mask = 0;
        for (const auto& v : voices_) {
            if (v.active) {
                ++count;
                if (v.midiNote >= 48 && v.midiNote < 48 + 36) {
                    mask |= (1ULL << static_cast<unsigned>(v.midiNote - 48));
                }
            }
        }
        activeVoices_.store(count, std::memory_order_relaxed);
        activeNoteMask_.store(mask, std::memory_order_relaxed);
        liveLfo_.store(lastLfoVal, std::memory_order_relaxed);
        liveLfoPhase_.store(static_cast<float>(lfoPhase_), std::memory_order_relaxed);
        liveModMorph_.store(lastModMorph, std::memory_order_relaxed);
        liveModCutoff_.store(count > 0 ? lastModCutoff : std::clamp(baseCutoff + lastLfoVal * lfoToCutoff * 0.35f, 0.02f, 0.98f),
                             std::memory_order_relaxed);
        liveEnvLevel_.store(maxEnv, std::memory_order_relaxed);
        liveEnvProgress_.store(maxEnvProg, std::memory_order_relaxed);

        float invN = 1.0f / static_cast<float>(std::max(numFrames, 1));
        peakL_.store(blockPeakL, std::memory_order_relaxed);
        peakR_.store(blockPeakR, std::memory_order_relaxed);
        rmsL_.store(std::sqrt(blockSumSqL * invN), std::memory_order_relaxed);
        rmsR_.store(std::sqrt(blockSumSqR * invN), std::memory_order_relaxed);
    }

    SynthParams params_;
    std::atomic<int> activePreset_{0};
    std::atomic<int> arpPattern_{0};

    std::array<std::array<std::array<float, kFrameSize>, kNumFrames>, kNumBanks> banks_{};
    std::array<Voice, kMaxVoices> voices_{};
    uint64_t voiceCounter_ = 0;

    // LFO & Auto-Jam state (audio thread)
    double lfoPhase_ = 0.0;
    uint32_t shSeed_ = 0x12345678u;
    float shValue_ = 0.0f;
    double jamClock_ = 0.0;
    int jamStep_ = 0;
    int lastJamNote_ = -1;
    std::array<int, 4> lastJamChord_ = {-1, -1, -1, -1};

    // Chorus & Delay lines (audio thread)
    static constexpr size_t kChorusSize = 4096;
    static constexpr size_t kDelaySize = 32768;
    std::array<float, kChorusSize> chorusBufL_{};
    std::array<float, kChorusSize> chorusBufR_{};
    size_t chorusWp_ = 0;
    double chorusPhase_ = 0.0;

    std::array<float, kDelaySize> delayBufL_{};
    std::array<float, kDelaySize> delayBufR_{};
    size_t delayWp_ = 0;

    // Note event SPSC queue
    static constexpr size_t kNoteQueueSize = 64;
    std::array<NoteEvent, kNoteQueueSize> noteQueue_{};
    std::atomic<size_t> noteQueueHead_{0};
    std::atomic<size_t> noteQueueTail_{0};

    // Audio analysis ring buffer
    std::array<float, kAudioRingSize> ringL_{};
    std::array<float, kAudioRingSize> ringR_{};
    std::atomic<size_t> ringWritePos_{0};

    // UI Telemetry
    std::atomic<float> liveLfo_{0.0f};
    std::atomic<float> liveLfoPhase_{0.0f};
    std::atomic<float> liveModMorph_{0.3f};
    std::atomic<float> liveModCutoff_{0.6f};
    std::atomic<float> liveEnvLevel_{0.0f};
    std::atomic<float> liveEnvProgress_{0.0f};
    std::atomic<int> activeVoices_{0};
    std::atomic<uint64_t> activeNoteMask_{0};
    std::atomic<float> peakL_{0.0f};
    std::atomic<float> peakR_{0.0f};
    std::atomic<float> rmsL_{0.0f};
    std::atomic<float> rmsR_{0.0f};
    std::atomic<uint64_t> audioCallbacksSeen_{0};

    // SDL3 audio
    SDL_AudioDeviceID audioDevice_ = 0;
    SDL_AudioStream* audioStream_ = nullptr;
    std::array<float, 4096> callbackScratch_{};
};

} // namespace aura
