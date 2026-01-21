#include "gpu_synthesizer.h"
#include <SDL3/SDL_log.h>
#include <cmath>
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

    // Time for phase calculation (absolute)
    let t = f32(sampleIdx) / uniforms.sampleRate + uniforms.timeOffset;
    // Time within this buffer (for smooth envelope decay)
    let localT = f32(sampleIdx) / uniforms.sampleRate;

    var sum: f32 = 0.0;

    for (var i: u32 = 0u; i < uniforms.oscillatorCount; i++) {
        let osc = oscillators[i];
        if (osc.amplitude < 0.0001) {
            continue;
        }

        // Use fract for phase wrapping to maintain precision
        let phase = fract(osc.frequency * t + osc.phase);

        // Smooth envelope decay within buffer
        // amplitude is value at buffer start, decay continues from there
        let envelope = osc.amplitude * exp(-osc.decay * localT);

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

GPUSynthesizer::GPUSynthesizer(Context& ctx)
    : ctx_(ctx)
    , cpuOutputBuffer_(kBufferSize * 2)  // Stereo
{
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

void GPUSynthesizer::pluck(int stringIndex, float pluckPosition, float amplitude) {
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
    voice.baseFrequency = kStringFrequencies[stringIndex];
    voice.pluckPosition = std::clamp(pluckPosition, 0.01f, 0.99f);
    voice.stringIndex = stringIndex;

    computeHarmonics(voice, amplitude);

    SDL_Log("GPUSynthesizer: Pluck string %d at %.2f, amp=%.2f, voice=%d",
            stringIndex, pluckPosition, amplitude, voiceIndex);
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

void GPUSynthesizer::updateOscillators() {
    std::vector<Oscillator> oscillators(kMaxOscillators);
    int oscIndex = 0;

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

            // Random phase for each harmonic to avoid comb filtering
            osc.phase = static_cast<float>(v * Voice::kMaxHarmonics + h) * 0.1f;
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

    // Calculate master gain: reduce gain when multiple voices are active
    // This prevents clipping when strumming multiple strings
    float masterGain = 1.0f;
    if (activeVoices > 1) {
        // Reduce gain progressively: 1 voice = 1.0, 2 = 0.7, 3 = 0.58, 4 = 0.5, etc.
        masterGain = 1.0f / std::sqrt(static_cast<float>(activeVoices));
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
