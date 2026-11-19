#include "gpu_synthesizer.h"
#include <SDL3/SDL_log.h>
#include <cmath>
#include <cstring>
#include <chrono>

namespace mgfx {

// Helper to convert C string to WGPUStringView
static WGPUStringView toStringView(const char* str) {
    WGPUStringView view = {};
    view.data = str;
    view.length = strlen(str);
    return view;
}

// WGSL compute shader for additive synthesis
static const char* kComputeShaderCode = R"(
const TAU: f32 = 6.283185307179586;

struct Uniforms {
    timeOffset: f32,
    sampleCount: u32,
    oscillatorCount: u32,
    sampleRate: f32,
    masterGain: f32,
    padding0: f32,
    padding1: f32,
    padding2: f32,
}

struct Oscillator {
    frequency: f32,
    amplitude: f32,  // Amplitude at start of this buffer
    phase: f32,
    decay: f32,      // Decay rate for per-sample envelope
    startSample: u32, // Sample offset for sample-accurate timing
    sampleAge: u32,   // Total samples elapsed at buffer start (for attack ramp)
    padding0: f32,
    padding1: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var<storage, read> oscillators: array<Oscillator>;
@group(0) @binding(2) var<storage, read_write> output: array<vec2<f32>>;

@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) gid: vec3<u32>) {
    let sampleIdx = gid.x;
    if (sampleIdx >= uniforms.sampleCount) {
        return;
    }

    var sum: f32 = 0.0;

    for (var i: u32 = 0u; i < uniforms.oscillatorCount; i++) {
        let osc = oscillators[i];
        if (osc.amplitude < 0.0001) {
            continue;
        }

        // Sample-accurate timing: skip if this sample is before the oscillator starts
        if (sampleIdx < osc.startSample) {
            continue;
        }

        // Calculate time relative to oscillator start for proper envelope
        let oscSampleIdx = sampleIdx - osc.startSample;

        // Time for phase calculation (absolute, adjusted for start offset)
        let t = f32(oscSampleIdx) / uniforms.sampleRate + uniforms.timeOffset;
        // Time within this buffer for envelope (relative to osc start)
        let localT = f32(oscSampleIdx) / uniforms.sampleRate;

        // Use fract for phase wrapping to maintain precision
        let phase = fract(osc.frequency * t + osc.phase);

        // Smooth envelope decay within buffer
        // amplitude is value at buffer start, decay continues from there
        var envelope = osc.amplitude * exp(-osc.decay * localT);

        // Attack ramp to prevent clicks on note onset (about 2ms at 44.1kHz = ~88 samples)
        let attackSamples: u32 = 88u;
        let totalSamplesElapsed = osc.sampleAge + oscSampleIdx;
        if (totalSamplesElapsed < attackSamples) {
            let attackProgress = f32(totalSamplesElapsed) / f32(attackSamples);
            // Smooth attack curve (quadratic ease-in)
            envelope *= attackProgress * attackProgress;
        }

        // Skip if envelope is too small
        if (envelope < 0.0001) {
            continue;
        }

        // Sine wave oscillator
        sum += envelope * sin(TAU * phase);
    }

    // Apply master gain (auto-adjusted based on active voices)
    sum *= uniforms.masterGain;

    // Soft clipping using tanh with gentle drive
    let clipped = tanh(sum * 0.7);

    // Output stereo (same signal both channels for now)
    output[sampleIdx] = vec2<f32>(clipped, clipped);
}
)";

// Scale definitions - frequencies for 15 strings spanning ~2 octaves
// Base note is around C3/D3 region

// Helper: compute frequency from MIDI note number
static float midiToFreq(float midiNote) {
    return 440.0f * std::pow(2.0f, (midiNote - 69.0f) / 12.0f);
}

const char* GPUSynthesizer::scaleName(Scale s) {
    switch (s) {
        case Scale::CMajor: return "C Major (Western)";
        case Scale::Hijaz: return "Hijaz (Arabic)";
        case Scale::Bayati: return "Bayati (Arabic)";
        case Scale::PhrygianDominant: return "Phrygian Dominant";
        case Scale::DoubleHarmonic: return "Double Harmonic";
        case Scale::HungarianMinor: return "Hungarian Minor";
        default: return "Unknown";
    }
}

std::array<float, GPUSynthesizer::kNumStrings> GPUSynthesizer::getScaleFrequencies(Scale s) {
    std::array<float, kNumStrings> freqs{};

    // Base MIDI note (C3 = 48, D3 = 50)
    // Define scales as semitone intervals from root

    // All scales span about 2 octaves from the root
    std::array<int, kNumStrings> intervals{};

    switch (s) {
        case Scale::CMajor:
            // C D E F G A B C D E F G A B C (diatonic)
            intervals = {0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19, 21, 23, 24};
            break;

        case Scale::Hijaz:
            // D Eb F# G A Bb C D Eb F# G A Bb C D
            // Intervals: 0, 1, 4, 5, 7, 8, 10, 12, 13, 16, 17, 19, 20, 22, 24
            // The augmented 2nd (Eb to F#) is characteristic
            intervals = {0, 1, 4, 5, 7, 8, 10, 12, 13, 16, 17, 19, 20, 22, 24};
            break;

        case Scale::Bayati:
            // Approximation using quarter-tone neutral 2nd as minor 2nd
            // D Eb F G A Bb C D (similar to Dorian with b2)
            // 0, 1, 3, 5, 7, 8, 10, 12, 13, 15, 17, 19, 20, 22, 24
            intervals = {0, 1, 3, 5, 7, 8, 10, 12, 13, 15, 17, 19, 20, 22, 24};
            break;

        case Scale::PhrygianDominant:
            // E F G# A B C D E (5th mode of harmonic minor)
            // 0, 1, 4, 5, 7, 8, 10, 12, 13, 16, 17, 19, 20, 22, 24
            intervals = {0, 1, 4, 5, 7, 8, 10, 12, 13, 16, 17, 19, 20, 22, 24};
            break;

        case Scale::DoubleHarmonic:
            // C Db E F G Ab B C (Byzantine/Arabic)
            // 0, 1, 4, 5, 7, 8, 11, 12, 13, 16, 17, 19, 20, 23, 24
            intervals = {0, 1, 4, 5, 7, 8, 11, 12, 13, 16, 17, 19, 20, 23, 24};
            break;

        case Scale::HungarianMinor:
            // C D Eb F# G Ab B C
            // 0, 2, 3, 6, 7, 8, 11, 12, 14, 15, 18, 19, 20, 23, 24
            intervals = {0, 2, 3, 6, 7, 8, 11, 12, 14, 15, 18, 19, 20, 23, 24};
            break;

        default:
            intervals = {0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19, 21, 23, 24};
    }

    // Base note: D3 = MIDI 50 for most scales (good for Middle Eastern)
    float baseNote = (s == Scale::CMajor) ? 48.0f : 50.0f;  // C3 or D3

    for (int i = 0; i < kNumStrings; ++i) {
        freqs[i] = midiToFreq(baseNote + static_cast<float>(intervals[i]));
    }

    return freqs;
}

std::array<const char*, GPUSynthesizer::kNumStrings> GPUSynthesizer::getScaleNotes(Scale s) {
    // Return static arrays of note names for each scale
    // These are compile-time constant strings

    switch (s) {
        case Scale::CMajor: {
            static const char* notes[] = {
                "C3", "D3", "E3", "F3", "G3", "A3", "B3",
                "C4", "D4", "E4", "F4", "G4", "A4", "B4", "C5"
            };
            std::array<const char*, kNumStrings> arr;
            for (int i = 0; i < kNumStrings; ++i) arr[i] = notes[i];
            return arr;
        }
        case Scale::Hijaz: {
            static const char* notes[] = {
                "D3", "Eb3", "F#3", "G3", "A3", "Bb3", "C4",
                "D4", "Eb4", "F#4", "G4", "A4", "Bb4", "C5", "D5"
            };
            std::array<const char*, kNumStrings> arr;
            for (int i = 0; i < kNumStrings; ++i) arr[i] = notes[i];
            return arr;
        }
        case Scale::Bayati: {
            static const char* notes[] = {
                "D3", "Eb3", "F3", "G3", "A3", "Bb3", "C4",
                "D4", "Eb4", "F4", "G4", "A4", "Bb4", "C5", "D5"
            };
            std::array<const char*, kNumStrings> arr;
            for (int i = 0; i < kNumStrings; ++i) arr[i] = notes[i];
            return arr;
        }
        case Scale::PhrygianDominant: {
            static const char* notes[] = {
                "E3", "F3", "G#3", "A3", "B3", "C4", "D4",
                "E4", "F4", "G#4", "A4", "B4", "C5", "D5", "E5"
            };
            std::array<const char*, kNumStrings> arr;
            for (int i = 0; i < kNumStrings; ++i) arr[i] = notes[i];
            return arr;
        }
        case Scale::DoubleHarmonic: {
            static const char* notes[] = {
                "C3", "Db3", "E3", "F3", "G3", "Ab3", "B3",
                "C4", "Db4", "E4", "F4", "G4", "Ab4", "B4", "C5"
            };
            std::array<const char*, kNumStrings> arr;
            for (int i = 0; i < kNumStrings; ++i) arr[i] = notes[i];
            return arr;
        }
        case Scale::HungarianMinor: {
            static const char* notes[] = {
                "C3", "D3", "Eb3", "F#3", "G3", "Ab3", "B3",
                "C4", "D4", "Eb4", "F#4", "G4", "Ab4", "B4", "C5"
            };
            std::array<const char*, kNumStrings> arr;
            for (int i = 0; i < kNumStrings; ++i) arr[i] = notes[i];
            return arr;
        }
        default:
            return getScaleNotes(Scale::CMajor);
    }
}

void GPUSynthesizer::setScale(Scale scale) {
    currentScale_ = scale;
    stringFrequencies_ = getScaleFrequencies(scale);
    stringNotes_ = getScaleNotes(scale);
    SDL_Log("GPUSynthesizer: Scale changed to %s", scaleName(scale));
}

GPUSynthesizer::GPUSynthesizer(Context& ctx)
    : ctx_(ctx)
    , cpuOutputBuffer_(kBufferSize * 2)  // Stereo
{
    // Initialize scale
    setScale(Scale::CMajor);

    createComputePipeline();
    createBuffers();
}

GPUSynthesizer::~GPUSynthesizer() {
    if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
    if (stagingBuffer_) wgpuBufferRelease(stagingBuffer_);
    if (outputBuffer_) wgpuBufferRelease(outputBuffer_);
    if (oscillatorBuffer_) wgpuBufferRelease(oscillatorBuffer_);
    if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
    if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
    if (computePipeline_) wgpuComputePipelineRelease(computePipeline_);
    if (computeShader_) wgpuShaderModuleRelease(computeShader_);
}

void GPUSynthesizer::createComputePipeline() {
    WGPUDevice device = ctx_.device();

    // Create shader module
    WGPUShaderSourceWGSL wgslSource = {};
    wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgslSource.code = toStringView(kComputeShaderCode);

    WGPUShaderModuleDescriptor shaderDesc = {};
    shaderDesc.nextInChain = &wgslSource.chain;
    shaderDesc.label = toStringView("GPU Synth Compute Shader");
    computeShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

    if (!computeShader_) {
        SDL_Log("GPUSynthesizer: Failed to create shader module");
        return;
    }

    // Bind group layout
    WGPUBindGroupLayoutEntry entries[3] = {};

    // Uniforms
    entries[0].binding = 0;
    entries[0].visibility = WGPUShaderStage_Compute;
    entries[0].buffer.type = WGPUBufferBindingType_Uniform;
    entries[0].buffer.minBindingSize = sizeof(Uniforms);

    // Oscillators (read-only storage)
    entries[1].binding = 1;
    entries[1].visibility = WGPUShaderStage_Compute;
    entries[1].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
    entries[1].buffer.minBindingSize = kMaxOscillators * sizeof(Oscillator);

    // Output (read-write storage)
    entries[2].binding = 2;
    entries[2].visibility = WGPUShaderStage_Compute;
    entries[2].buffer.type = WGPUBufferBindingType_Storage;
    entries[2].buffer.minBindingSize = kBufferSize * sizeof(float) * 2;

    WGPUBindGroupLayoutDescriptor bglDesc = {};
    bglDesc.entryCount = 3;
    bglDesc.entries = entries;
    bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

    // Pipeline layout
    WGPUPipelineLayoutDescriptor plDesc = {};
    plDesc.bindGroupLayoutCount = 1;
    plDesc.bindGroupLayouts = &bindGroupLayout_;
    WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

    // Compute pipeline
    WGPUComputePipelineDescriptor pipelineDesc = {};
    pipelineDesc.layout = pipelineLayout;
    pipelineDesc.compute.module = computeShader_;
    pipelineDesc.compute.entryPoint = toStringView("main");
    computePipeline_ = wgpuDeviceCreateComputePipeline(device, &pipelineDesc);

    wgpuPipelineLayoutRelease(pipelineLayout);

    SDL_Log("GPUSynthesizer: Compute pipeline created");
}

void GPUSynthesizer::createBuffers() {
    WGPUDevice device = ctx_.device();

    // Uniform buffer
    WGPUBufferDescriptor uniformDesc = {};
    uniformDesc.size = sizeof(Uniforms);
    uniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    uniformBuffer_ = wgpuDeviceCreateBuffer(device, &uniformDesc);

    // Oscillator buffer
    WGPUBufferDescriptor oscDesc = {};
    oscDesc.size = kMaxOscillators * sizeof(Oscillator);
    oscDesc.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
    oscillatorBuffer_ = wgpuDeviceCreateBuffer(device, &oscDesc);

    // Output buffer (GPU-side)
    WGPUBufferDescriptor outputDesc = {};
    outputDesc.size = kBufferSize * sizeof(float) * 2;  // Stereo
    outputDesc.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc;
    outputBuffer_ = wgpuDeviceCreateBuffer(device, &outputDesc);

    // Staging buffer (for CPU readback)
    WGPUBufferDescriptor stagingDesc = {};
    stagingDesc.size = kBufferSize * sizeof(float) * 2;
    stagingDesc.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
    stagingBuffer_ = wgpuDeviceCreateBuffer(device, &stagingDesc);

    // Create bind group
    WGPUBindGroupEntry bgEntries[3] = {};
    bgEntries[0].binding = 0;
    bgEntries[0].buffer = uniformBuffer_;
    bgEntries[0].size = sizeof(Uniforms);

    bgEntries[1].binding = 1;
    bgEntries[1].buffer = oscillatorBuffer_;
    bgEntries[1].size = kMaxOscillators * sizeof(Oscillator);

    bgEntries[2].binding = 2;
    bgEntries[2].buffer = outputBuffer_;
    bgEntries[2].size = kBufferSize * sizeof(float) * 2;

    WGPUBindGroupDescriptor bgDesc = {};
    bgDesc.layout = bindGroupLayout_;
    bgDesc.entryCount = 3;
    bgDesc.entries = bgEntries;
    bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

    SDL_Log("GPUSynthesizer: Buffers created");
}

void GPUSynthesizer::pluck(int stringIndex, float pluckPosition, float amplitude, uint32_t sampleOffset) {
    if (stringIndex < 0 || stringIndex >= kNumStrings) return;

    int voiceIndex = findFreeVoice();
    if (voiceIndex < 0) {
        // Steal oldest voice
        float oldestTime = currentTime_;
        voiceIndex = 0;
        for (int i = 0; i < kMaxVoices; ++i) {
            if (voices_[i].startTime < oldestTime) {
                oldestTime = voices_[i].startTime;
                voiceIndex = i;
            }
        }
    }

    Voice& voice = voices_[voiceIndex];
    voice.active = true;
    voice.startTime = currentTime_;
    voice.baseFrequency = stringFrequencies_[stringIndex];
    voice.pluckPosition = std::clamp(pluckPosition, 0.01f, 0.99f);
    voice.stringIndex = stringIndex;
    voice.startSampleOffset = sampleOffset;  // Sample-accurate timing
    voice.samplesElapsed = 0;                 // Reset for attack ramp tracking

    computeHarmonics(voice, amplitude);
}

int GPUSynthesizer::findFreeVoice() {
    for (int i = 0; i < kMaxVoices; ++i) {
        if (!voices_[i].active) {
            return i;
        }
    }

    // Check for voices that have decayed
    for (int i = 0; i < kMaxVoices; ++i) {
        float elapsed = currentTime_ - voices_[i].startTime;
        // Consider voice free if it's been playing for more than 5 seconds
        if (elapsed > 5.0f) {
            voices_[i].active = false;
            return i;
        }
    }

    return -1;
}

void GPUSynthesizer::computeHarmonics(Voice& voice, float amplitude) {
    // Karplus-Strong inspired harmonic distribution
    // Pluck position affects which harmonics are present
    // a_n = sin(n * pi * d) / n  where d is pluck position (0-1)
    // Higher harmonics decay faster

    float d = voice.pluckPosition;
    constexpr float kPi = 3.14159265358979f;

    for (int n = 1; n <= Voice::kMaxHarmonics; ++n) {
        // Harmonic amplitude based on pluck position
        float sinTerm = std::sin(static_cast<float>(n) * kPi * d);
        float harmonicAmp = std::abs(sinTerm) / static_cast<float>(n);

        // Scale by overall amplitude
        harmonicAmp *= amplitude;

        // Higher harmonics get faster decay (realistic string behavior)
        float baseDecay = 2.0f + extraDamping_;
        float harmonicDecay = baseDecay + static_cast<float>(n) * 0.5f;

        voice.harmonicAmplitudes[n - 1] = harmonicAmp;
        voice.harmonicDecays[n - 1] = harmonicDecay;
    }
}

void GPUSynthesizer::updateResonance() {
    if (!resonanceEnabled_) {
        // Clear resonance energy when disabled
        sympatheticEnergy_.fill(0.0f);
        return;
    }

    // First, collect all active oscillator frequencies and their amplitudes
    struct ActiveFreq {
        float frequency;
        float amplitude;
    };
    std::vector<ActiveFreq> activeFreqs;

    for (int v = 0; v < kMaxVoices; ++v) {
        const Voice& voice = voices_[v];
        if (!voice.active) continue;

        float elapsed = currentTime_ - voice.startTime;

        // Collect harmonics from active voices
        for (int h = 0; h < Voice::kMaxHarmonics; ++h) {
            float amp = voice.harmonicAmplitudes[h];
            if (amp < 0.001f) continue;

            float decay = voice.harmonicDecays[h];
            float envelope = amp * std::exp(-decay * elapsed);
            if (envelope < 0.001f) continue;

            float freq = voice.baseFrequency * static_cast<float>(h + 1);
            activeFreqs.push_back({freq, envelope});
        }
    }

    // For each string, calculate how much energy it receives from active oscillators
    for (int s = 0; s < kNumStrings; ++s) {
        float stringFreq = stringFrequencies_[s];
        float energyInput = 0.0f;

        // Check each active frequency
        for (const auto& af : activeFreqs) {
            // Check if this active frequency is near a harmonic of the string
            // (string resonates when excited at its natural frequency or harmonics)
            for (int harmonic = 1; harmonic <= 4; ++harmonic) {
                float targetFreq = stringFreq * static_cast<float>(harmonic);
                float ratio = af.frequency / targetFreq;

                // Check if frequencies are close (within ~1%)
                if (ratio > 0.99f && ratio < 1.01f) {
                    // Energy transfer is proportional to amplitude and inversely to harmonic number
                    float transfer = af.amplitude * kResonanceBuildupRate / static_cast<float>(harmonic);
                    energyInput += transfer;
                }
            }

            // Also check if the active frequency is a subharmonic (octave below, etc.)
            // This creates rich resonance when playing bass notes
            for (int subharm = 2; subharm <= 4; ++subharm) {
                float targetFreq = stringFreq / static_cast<float>(subharm);
                float ratio = af.frequency / targetFreq;

                if (ratio > 0.99f && ratio < 1.01f) {
                    float transfer = af.amplitude * kResonanceBuildupRate * 0.5f / static_cast<float>(subharm);
                    energyInput += transfer;
                }
            }
        }

        // Apply energy input scaled by resonance amount
        sympatheticEnergy_[s] += energyInput * resonanceAmount_;

        // Apply decay
        sympatheticEnergy_[s] *= kResonanceDecay;

        // Cap energy to prevent feedback runaway
        if (sympatheticEnergy_[s] > kResonanceMaxEnergy) {
            sympatheticEnergy_[s] = kResonanceMaxEnergy;
        }

        // Floor very small values
        if (sympatheticEnergy_[s] < 0.0001f) {
            sympatheticEnergy_[s] = 0.0f;
        }
    }
}

void GPUSynthesizer::updateOscillators() {
    // First update sympathetic resonance
    updateResonance();

    std::vector<Oscillator> oscillators(kMaxOscillators);
    int oscIndex = 0;

    // Add oscillators from active voices (plucked strings)
    for (int v = 0; v < kMaxVoices; ++v) {
        const Voice& voice = voices_[v];
        if (!voice.active) continue;

        float elapsed = currentTime_ - voice.startTime;

        // Add harmonics for this voice
        for (int h = 0; h < Voice::kMaxHarmonics && oscIndex < kMaxOscillators; ++h) {
            float amp = voice.harmonicAmplitudes[h];
            if (amp < 0.0001f) continue;

            // Check if harmonic has decayed below threshold
            float decay = voice.harmonicDecays[h];
            float envelope = amp * std::exp(-decay * elapsed);
            if (envelope < 0.0001f) continue;

            Oscillator& osc = oscillators[oscIndex++];
            osc.frequency = voice.baseFrequency * static_cast<float>(h + 1);
            osc.amplitude = envelope;  // Amplitude at buffer start
            osc.decay = decay;         // Decay rate for smooth per-sample envelope
            osc.startSample = voice.startSampleOffset;  // Sample-accurate timing
            osc.sampleAge = voice.samplesElapsed;       // For attack ramp calculation

            // Random phase for each harmonic to avoid comb filtering
            osc.phase = static_cast<float>(v * Voice::kMaxHarmonics + h) * 0.1f;
        }
    }

    // Add sympathetic resonance oscillators (one per resonating string)
    if (resonanceEnabled_) {
        for (int s = 0; s < kNumStrings && oscIndex < kMaxOscillators; ++s) {
            float energy = sympatheticEnergy_[s];
            if (energy < 0.001f) continue;

            // Add fundamental tone for sympathetic resonance
            // Use very slow decay (resonance is sustained by external energy)
            Oscillator& osc = oscillators[oscIndex++];
            osc.frequency = stringFrequencies_[s];
            osc.amplitude = energy;
            osc.decay = 0.5f;  // Gentle decay within buffer
            osc.phase = static_cast<float>(s) * 0.17f;  // Spread phases
            // Skip attack ramp - resonance builds up gradually via energy accumulation
            osc.sampleAge = 1000;

            // Optionally add first harmonic for richer resonance
            if (oscIndex < kMaxOscillators && energy > 0.05f) {
                Oscillator& osc2 = oscillators[oscIndex++];
                osc2.frequency = stringFrequencies_[s] * 2.0f;
                osc2.amplitude = energy * 0.3f;  // Quieter harmonic
                osc2.decay = 1.0f;
                osc2.phase = static_cast<float>(s) * 0.23f;
                osc2.sampleAge = 1000;  // Skip attack ramp
            }
        }
    }

    // Upload oscillator data
    wgpuQueueWriteBuffer(ctx_.queue(), oscillatorBuffer_, 0,
                         oscillators.data(), kMaxOscillators * sizeof(Oscillator));

    // Count active voices for gain compensation
    int activeVoices = 0;
    for (const auto& voice : voices_) {
        if (voice.active) activeVoices++;
    }

    // Count resonating strings for gain compensation
    int resonatingStrings = 0;
    if (resonanceEnabled_) {
        for (int s = 0; s < kNumStrings; ++s) {
            if (sympatheticEnergy_[s] > 0.01f) resonatingStrings++;
        }
    }

    // Calculate master gain: reduce gain when multiple sources are active
    float masterGain = 1.0f;
    int totalSources = activeVoices + resonatingStrings / 3;  // Resonance counts less
    if (totalSources > 1) {
        masterGain = 1.0f / std::sqrt(static_cast<float>(totalSources));
    }

    // Update uniforms
    Uniforms uniforms = {};
    uniforms.timeOffset = currentTime_;
    uniforms.sampleCount = kBufferSize;
    uniforms.oscillatorCount = static_cast<uint32_t>(oscIndex);
    uniforms.sampleRate = static_cast<float>(kSampleRate);
    uniforms.masterGain = masterGain;

    wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(Uniforms));
}

const float* GPUSynthesizer::synthesize() {
    auto startTime = std::chrono::high_resolution_clock::now();

    // Update oscillator parameters
    updateOscillators();

    // Create command encoder
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);

    // Begin compute pass
    WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(encoder, nullptr);
    wgpuComputePassEncoderSetPipeline(pass, computePipeline_);
    wgpuComputePassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);

    // Dispatch workgroups
    uint32_t workgroupCount = (kBufferSize + kWorkgroupSize - 1) / kWorkgroupSize;
    wgpuComputePassEncoderDispatchWorkgroups(pass, workgroupCount, 1, 1);

    wgpuComputePassEncoderEnd(pass);
    wgpuComputePassEncoderRelease(pass);

    // Copy output to staging buffer
    wgpuCommandEncoderCopyBufferToBuffer(encoder, outputBuffer_, 0,
                                          stagingBuffer_, 0,
                                          kBufferSize * sizeof(float) * 2);

    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuCommandEncoderRelease(encoder);

    wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
    wgpuCommandBufferRelease(cmd);

    // Map staging buffer and read back
    bool mappingSuccess = false;
    WGPUBufferMapCallbackInfo callbackInfo = {};
    callbackInfo.mode = WGPUCallbackMode_WaitAnyOnly;
    callbackInfo.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void* userdata1, void*) {
        *static_cast<bool*>(userdata1) = (status == WGPUMapAsyncStatus_Success);
    };
    callbackInfo.userdata1 = &mappingSuccess;

    size_t bufferSize = kBufferSize * sizeof(float) * 2;
    WGPUFuture future = wgpuBufferMapAsync(stagingBuffer_, WGPUMapMode_Read, 0, bufferSize, callbackInfo);

    WGPUFutureWaitInfo waitInfo = {};
    waitInfo.future = future;
    WGPUWaitStatus waitStatus = wgpuInstanceWaitAny(ctx_.instance(), 1, &waitInfo, 100000000ULL);  // 100ms timeout

    if (waitStatus == WGPUWaitStatus_Success && waitInfo.completed && mappingSuccess) {
        const float* data = static_cast<const float*>(
            wgpuBufferGetConstMappedRange(stagingBuffer_, 0, bufferSize));
        if (data) {
            std::memcpy(cpuOutputBuffer_.data(), data, bufferSize);
        }
        wgpuBufferUnmap(stagingBuffer_);
    } else {
        // Fill with silence on error
        std::fill(cpuOutputBuffer_.begin(), cpuOutputBuffer_.end(), 0.0f);
    }

    // Advance time
    currentTime_ += static_cast<float>(kBufferSize) / static_cast<float>(kSampleRate);

    // Update sample counters and reset offsets for next buffer
    for (auto& voice : voices_) {
        if (voice.active) {
            // Increment samplesElapsed by the number of samples this voice played this buffer
            uint32_t samplesPlayed = kBufferSize - voice.startSampleOffset;
            voice.samplesElapsed += samplesPlayed;
            // Reset offset - only used for initial trigger buffer
            voice.startSampleOffset = 0;
        }
    }

    // Wrap time to prevent precision loss (wrap at 60 seconds)
    if (currentTime_ > 60.0f) {
        currentTime_ -= 60.0f;
        // Update voice start times
        for (auto& voice : voices_) {
            if (voice.active) {
                voice.startTime -= 60.0f;
            }
        }
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    lastComputeTimeMs_ = std::chrono::duration<float, std::milli>(endTime - startTime).count();

    return cpuOutputBuffer_.data();
}

} // namespace mgfx
