#include "modal_plate.h"
#include <SDL3/SDL_log.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <string>

namespace mgfx {

namespace {

constexpr float kPi = 3.14159265358979f;

// Strike amplitude is divided by sqrt(active modes), so loudness does not depend
// on how many modes the current plate has below the cutoff.
constexpr float kStrikeGain = 2.0f;

WGPUStringView toStringView(const char* str) {
    WGPUStringView view = {};
    view.data = str;
    view.length = strlen(str);
    return view;
}

WGPUShaderModule createShader(WGPUDevice device, const std::string& code, const char* label) {
    WGPUShaderSourceWGSL wgslSource = {};
    wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgslSource.code.data = code.c_str();
    wgslSource.code.length = code.size();

    WGPUShaderModuleDescriptor desc = {};
    desc.nextInChain = &wgslSource.chain;
    desc.label = toStringView(label);
    return wgpuDeviceCreateShaderModule(device, &desc);
}

WGPUBuffer createBuffer(WGPUDevice device, uint64_t size, WGPUBufferUsage usage, const char* label) {
    WGPUBufferDescriptor desc = {};
    desc.size = size;
    desc.usage = usage;
    desc.label = toStringView(label);
    return wgpuDeviceCreateBuffer(device, &desc);
}

// Shared by every plate shader (audio and visual): the Params uniform at
// binding 0 and the definition of the mode table.
const char* kPrelude = R"(
const PI: f32 = 3.141592653589793;
const TAU: f32 = 6.283185307179586;
const GRID: u32 = 64u;
const MAX_MODES: u32 = 4096u;
const MAX_STRIKES: u32 = 4u;

struct Strike {
    pos: vec2f,
    amp: f32,
    offset: f32,   // Sample offset within the buffer
}

struct Params {
    sampleRate: f32,
    sampleCount: u32,
    gridSize: u32,
    strikeCount: u32,
    fundamental: f32,
    stiffness: f32,
    aspect: f32,
    edges: u32,        // 0 = free, 1 = pinned
    damping: f32,
    dampingHF: f32,
    maxFreq: f32,
    masterGain: f32,
    driveFreq: f32,
    drivePhase: f32,   // Turns, at the start of the buffer
    driveAmp: f32,
    hardness: f32,
    drivePos: vec2f,
    pickupL: vec2f,
    pickupR: vec2f,
    clearState: f32,
    pad: f32,
    strikes: array<Strike, 4>,
}

// Coefficients of one mode for the current audio buffer. With s the sample
// index, E(s) the driver phasor and K the sum of strikes that have landed:
//     z(s) = (h + K) * exp((-decay + i*TAU*freq) * s / sampleRate) + g * E(s)
struct ModeCoef {
    h: vec2f,      // Free (decaying) part at the start of the buffer
    g: vec2f,      // Driven (steady state) part
    freq: f32,     // Hz, 0 = mode not simulated
    decay: f32,    // 1/s
    wL: f32,       // Mode shape at the left pickup
    wR: f32,       // Mode shape at the right pickup
}

@group(0) @binding(0) var<uniform> params: Params;

fn basis(k: u32, x: f32) -> f32 {
    if (params.edges == 0u) {
        return cos(f32(k) * PI * x);
    }
    return sin(f32(k + 1u) * PI * x);
}

fn modeShape(m: u32, n: u32, p: vec2f) -> f32 {
    return basis(m, p.x) * basis(n, p.y);
}

// Frequency of mode (m, n) in Hz, or 0 if the mode is not simulated
fn modeFreq(m: u32, n: u32) -> f32 {
    if (m >= params.gridSize || n >= params.gridSize) {
        return 0.0;
    }
    var km = f32(m);
    var kn = f32(n);
    if (params.edges != 0u) {
        km += 1.0;
        kn += 1.0;
    }
    let k2 = km * km / params.aspect + kn * kn * params.aspect;
    if (k2 <= 0.0) {
        return 0.0;  // Rigid-body "mode" of the free plate
    }
    let f = params.fundamental * pow(k2, params.stiffness);
    if (f >= params.maxFreq) {
        return 0.0;
    }
    return f;
}

fn modeDecay(f: f32) -> f32 {
    return params.damping + params.dampingHF * f * 0.001;
}

fn cmul(a: vec2f, b: vec2f) -> vec2f {
    return vec2f(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x);
}

// Unit phasor for an angle given in turns (wrapped first to keep precision)
fn cis(turns: f32) -> vec2f {
    let a = TAU * fract(turns);
    return vec2f(cos(a), sin(a));
}
)";

// One invocation per mode: fold excitation into this buffer's coefficients and
// advance the stored state to the end of the buffer.
const char* kUpdateShader = R"(
@group(0) @binding(1) var<storage, read_write> state: array<vec2f>;
@group(0) @binding(2) var<storage, read_write> modes: array<ModeCoef>;
@group(0) @binding(3) var<storage, read_write> strikePhasors: array<vec2f>;

@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) gid: vec3u) {
    let i = gid.x;
    if (i >= MAX_MODES) {
        return;
    }
    let m = i % GRID;
    let n = i / GRID;
    let f = modeFreq(m, n);

    if (f <= 0.0) {
        state[i] = vec2f(0.0);
        modes[i] = ModeCoef(vec2f(0.0), vec2f(0.0), 0.0, 0.0, 0.0, 0.0);
        for (var j = 0u; j < MAX_STRIKES; j++) {
            strikePhasors[j * MAX_MODES + i] = vec2f(0.0);
        }
        return;
    }

    let d = modeDecay(f);
    let sr = params.sampleRate;
    let count = f32(params.sampleCount);

    var z0 = state[i];
    if (params.clearState != 0.0) {
        z0 = vec2f(0.0);
    }

    // Steady-state response to the driver: g = F / (d + i*(wd - w))
    var g = vec2f(0.0);
    if (params.driveAmp > 0.0) {
        let force = params.driveAmp * modeShape(m, n, params.drivePos);
        let dw = TAU * (params.driveFreq - f);
        g = force * vec2f(d, -dw) / (d * d + dw * dw);
    }

    // Whatever is not steady state rings freely. Recomputing this split every
    // buffer keeps z continuous when the driver changes frequency or level.
    let h = z0 - cmul(g, cis(params.drivePhase));

    // A strike landing at sample k is an impulse; rewinding it by k samples lets
    // the synth pass add it to h and reuse the same rotation.
    var total = h;
    let lowpass = exp(-(f * f) / (params.hardness * params.hardness));
    for (var j = 0u; j < MAX_STRIKES; j++) {
        var s = vec2f(0.0);
        if (j < params.strikeCount) {
            let strike = params.strikes[j];
            let amp = strike.amp * lowpass * modeShape(m, n, strike.pos);
            s = amp * exp(d * strike.offset / sr) * cis(-f * strike.offset / sr);
            total += s;
        }
        strikePhasors[j * MAX_MODES + i] = s;
    }

    let rotation = exp(-d * count / sr) * cis(f * count / sr);
    let driveEnd = cis(params.drivePhase + params.driveFreq * count / sr);
    state[i] = cmul(total, rotation) + cmul(g, driveEnd);

    modes[i] = ModeCoef(h, g, f, d,
                        modeShape(m, n, params.pickupL),
                        modeShape(m, n, params.pickupR));
}
)";

// One invocation per audio sample: sum all modes at that sample.
const char* kSynthShader = R"(
@group(0) @binding(1) var<storage, read> modes: array<ModeCoef>;
@group(0) @binding(2) var<storage, read> strikePhasors: array<vec2f>;
@group(0) @binding(3) var<storage, read_write> output: array<vec2f>;

@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) gid: vec3u) {
    let sampleIdx = gid.x;
    if (sampleIdx >= params.sampleCount) {
        return;
    }
    let s = f32(sampleIdx);
    let sr = params.sampleRate;
    let drive = cis(params.drivePhase + params.driveFreq * s / sr);

    var sum = vec2f(0.0);
    for (var n = 0u; n < params.gridSize; n++) {
        for (var m = 0u; m < params.gridSize; m++) {
            let i = n * GRID + m;
            let c = modes[i];
            if (c.freq <= 0.0) {
                continue;
            }

            var a = c.h;
            for (var j = 0u; j < params.strikeCount; j++) {
                if (s >= params.strikes[j].offset) {
                    a += strikePhasors[j * MAX_MODES + i];
                }
            }

            // Skip modes that are inaudible
            if (dot(a, a) + dot(c.g, c.g) < 1e-14) {
                continue;
            }

            let rotation = exp(-c.decay * s / sr) * cis(c.freq * s / sr);
            let z = cmul(a, rotation) + cmul(c.g, drive);
            sum += vec2f(c.wL, c.wR) * z.x;
        }
    }

    output[sampleIdx] = tanh(sum * params.masterGain);
}
)";

} // namespace

const char* ModalPlate::shaderPrelude() {
    return kPrelude;
}

ModalPlate::ModalPlate(Context& ctx)
    : ctx_(ctx)
    , cpuOutput_(kBufferSize * 2, 0.0f)
{
    createPipelines();
    createBuffers();
}

ModalPlate::~ModalPlate() {
    if (updateBindGroup_) wgpuBindGroupRelease(updateBindGroup_);
    if (synthBindGroup_) wgpuBindGroupRelease(synthBindGroup_);
    if (stagingBuffer_) wgpuBufferRelease(stagingBuffer_);
    if (outputBuffer_) wgpuBufferRelease(outputBuffer_);
    if (strikeBuffer_) wgpuBufferRelease(strikeBuffer_);
    if (modeBuffer_) wgpuBufferRelease(modeBuffer_);
    if (stateBuffer_) wgpuBufferRelease(stateBuffer_);
    if (paramsBuffer_) wgpuBufferRelease(paramsBuffer_);
    if (updateLayout_) wgpuBindGroupLayoutRelease(updateLayout_);
    if (synthLayout_) wgpuBindGroupLayoutRelease(synthLayout_);
    if (updatePipeline_) wgpuComputePipelineRelease(updatePipeline_);
    if (synthPipeline_) wgpuComputePipelineRelease(synthPipeline_);
    if (updateShader_) wgpuShaderModuleRelease(updateShader_);
    if (synthShader_) wgpuShaderModuleRelease(synthShader_);
}

void ModalPlate::createPipelines() {
    WGPUDevice device = ctx_.device();

    updateShader_ = createShader(device, std::string(kPrelude) + kUpdateShader, "Modal Plate Update");
    synthShader_ = createShader(device, std::string(kPrelude) + kSynthShader, "Modal Plate Synth");
    if (!updateShader_ || !synthShader_) {
        SDL_Log("ModalPlate: Failed to create shader modules");
        return;
    }

    auto makeLayout = [device](const WGPUBufferBindingType types[4]) {
        WGPUBindGroupLayoutEntry entries[4] = {};
        for (uint32_t i = 0; i < 4; ++i) {
            entries[i].binding = i;
            entries[i].visibility = WGPUShaderStage_Compute;
            entries[i].buffer.type = types[i];
        }
        WGPUBindGroupLayoutDescriptor desc = {};
        desc.entryCount = 4;
        desc.entries = entries;
        return wgpuDeviceCreateBindGroupLayout(device, &desc);
    };

    auto makePipeline = [device](WGPUBindGroupLayout layout, WGPUShaderModule shader, const char* label) {
        WGPUPipelineLayoutDescriptor layoutDesc = {};
        layoutDesc.bindGroupLayoutCount = 1;
        layoutDesc.bindGroupLayouts = &layout;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &layoutDesc);

        WGPUComputePipelineDescriptor desc = {};
        desc.label = toStringView(label);
        desc.layout = pipelineLayout;
        desc.compute.module = shader;
        desc.compute.entryPoint = toStringView("main");
        WGPUComputePipeline pipeline = wgpuDeviceCreateComputePipeline(device, &desc);
        wgpuPipelineLayoutRelease(pipelineLayout);
        return pipeline;
    };

    const WGPUBufferBindingType updateTypes[4] = {
        WGPUBufferBindingType_Uniform, WGPUBufferBindingType_Storage,
        WGPUBufferBindingType_Storage, WGPUBufferBindingType_Storage};
    const WGPUBufferBindingType synthTypes[4] = {
        WGPUBufferBindingType_Uniform, WGPUBufferBindingType_ReadOnlyStorage,
        WGPUBufferBindingType_ReadOnlyStorage, WGPUBufferBindingType_Storage};

    updateLayout_ = makeLayout(updateTypes);
    synthLayout_ = makeLayout(synthTypes);
    updatePipeline_ = makePipeline(updateLayout_, updateShader_, "Modal Plate Update");
    synthPipeline_ = makePipeline(synthLayout_, synthShader_, "Modal Plate Synth");
}

void ModalPlate::createBuffers() {
    WGPUDevice device = ctx_.device();

    const uint64_t stateSize = kMaxModes * 2 * sizeof(float);
    const uint64_t modeSize = kMaxModes * 8 * sizeof(float);
    const uint64_t strikeSize = static_cast<uint64_t>(kMaxStrikes) * kMaxModes * 2 * sizeof(float);
    const uint64_t outputSize = kBufferSize * 2 * sizeof(float);

    paramsBuffer_ = createBuffer(device, sizeof(Params),
                                 WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst, "Plate Params");
    // Storage buffers are zero-initialized, so the plate starts at rest
    stateBuffer_ = createBuffer(device, stateSize, WGPUBufferUsage_Storage, "Plate State");
    modeBuffer_ = createBuffer(device, modeSize, WGPUBufferUsage_Storage, "Plate Mode Coefficients");
    strikeBuffer_ = createBuffer(device, strikeSize, WGPUBufferUsage_Storage, "Plate Strike Phasors");
    outputBuffer_ = createBuffer(device, outputSize,
                                 WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc, "Plate Audio Output");
    stagingBuffer_ = createBuffer(device, outputSize,
                                  WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst, "Plate Audio Staging");

    auto makeBindGroup = [device](WGPUBindGroupLayout layout, WGPUBuffer buffers[4], const uint64_t sizes[4]) {
        WGPUBindGroupEntry entries[4] = {};
        for (uint32_t i = 0; i < 4; ++i) {
            entries[i].binding = i;
            entries[i].buffer = buffers[i];
            entries[i].size = sizes[i];
        }
        WGPUBindGroupDescriptor desc = {};
        desc.layout = layout;
        desc.entryCount = 4;
        desc.entries = entries;
        return wgpuDeviceCreateBindGroup(device, &desc);
    };

    if (!updateLayout_ || !synthLayout_) return;

    WGPUBuffer updateBuffers[4] = {paramsBuffer_, stateBuffer_, modeBuffer_, strikeBuffer_};
    const uint64_t updateSizes[4] = {sizeof(Params), stateSize, modeSize, strikeSize};
    updateBindGroup_ = makeBindGroup(updateLayout_, updateBuffers, updateSizes);

    WGPUBuffer synthBuffers[4] = {paramsBuffer_, modeBuffer_, strikeBuffer_, outputBuffer_};
    const uint64_t synthSizes[4] = {sizeof(Params), modeSize, strikeSize, outputSize};
    synthBindGroup_ = makeBindGroup(synthLayout_, synthBuffers, synthSizes);
}

// ----------------------------------------------------------------------------
// CPU mirror of the mode table (keep in sync with the shader prelude)
// ----------------------------------------------------------------------------

float ModalPlate::modeFrequency(int m, int n) const {
    if (m < 0 || n < 0 || m >= settings.gridSize || n >= settings.gridSize) return 0.0f;
    float km = static_cast<float>(m);
    float kn = static_cast<float>(n);
    if (settings.edges != Edges::Free) {
        km += 1.0f;
        kn += 1.0f;
    }
    float k2 = km * km / settings.aspect + kn * kn * settings.aspect;
    if (k2 <= 0.0f) return 0.0f;
    float f = settings.fundamental * std::pow(k2, settings.stiffness);
    return f >= maxFrequency() ? 0.0f : f;
}

float ModalPlate::modeDecay(float frequency) const {
    return settings.damping + settings.dampingHF * frequency * 0.001f;
}

float ModalPlate::modeShape(int m, int n, float x, float y) const {
    if (settings.edges == Edges::Free) {
        return std::cos(static_cast<float>(m) * kPi * x) * std::cos(static_cast<float>(n) * kPi * y);
    }
    return std::sin(static_cast<float>(m + 1) * kPi * x) * std::sin(static_cast<float>(n + 1) * kPi * y);
}

const std::vector<ModalPlate::ModeInfo>& ModalPlate::modes() {
    const Settings& s = settings;
    const Settings& b = modesBuiltFor_;
    bool same = modesValid_ && s.fundamental == b.fundamental && s.stiffness == b.stiffness &&
                s.aspect == b.aspect && s.edges == b.edges && s.gridSize == b.gridSize;
    if (!same) {
        modes_.clear();
        for (int n = 0; n < s.gridSize; ++n) {
            for (int m = 0; m < s.gridSize; ++m) {
                float f = modeFrequency(m, n);
                if (f > 0.0f) modes_.push_back({f, m, n});
            }
        }
        std::sort(modes_.begin(), modes_.end(),
                  [](const ModeInfo& a, const ModeInfo& c) { return a.frequency < c.frequency; });
        modesBuiltFor_ = s;
        modesValid_ = true;
    }
    return modes_;
}

// ----------------------------------------------------------------------------
// Excitation
// ----------------------------------------------------------------------------

void ModalPlate::strike(float x, float y, float velocity) {
    StrikeGpu s = {};
    s.pos[0] = std::clamp(x, 0.0f, 1.0f);
    s.pos[1] = std::clamp(y, 0.0f, 1.0f);
    s.amp = velocity;  // Normalized in writeParams(), once the mode count is known
    s.offset = 0.0f;
    // Keep a bounded backlog; anything beyond kMaxStrikes spills into later buffers
    if (pendingStrikes_.size() < static_cast<size_t>(kMaxStrikes) * 8) {
        pendingStrikes_.push_back(s);
    }
}

void ModalPlate::setDriveFrequency(float hz) {
    driveFrequency_ = std::clamp(hz, 1.0f, maxFrequency());
}

void ModalPlate::setDrivePosition(float x, float y) {
    drivePos_[0] = std::clamp(x, 0.0f, 1.0f);
    drivePos_[1] = std::clamp(y, 0.0f, 1.0f);
}

void ModalPlate::writeParams() {
    settings.gridSize = std::clamp(settings.gridSize, 1, static_cast<int>(kGrid));
    settings.aspect = std::max(settings.aspect, 0.05f);

    Params p = {};
    p.sampleRate = static_cast<float>(kSampleRate);
    p.sampleCount = kBufferSize;
    p.gridSize = static_cast<uint32_t>(settings.gridSize);
    p.fundamental = settings.fundamental;
    p.stiffness = settings.stiffness;
    p.aspect = settings.aspect;
    p.edges = static_cast<uint32_t>(settings.edges);
    p.damping = settings.damping;
    p.dampingHF = settings.dampingHF;
    p.maxFreq = maxFrequency();
    p.masterGain = settings.masterGain;
    p.driveFreq = driveFrequency_;
    p.drivePhase = static_cast<float>(drivePhase_);
    // Scaling the force by the decay rate at the drive frequency makes the
    // on-resonance amplitude equal to driveLevel for every mode.
    p.driveAmp = driveEnabled_ ? driveLevel_ * modeDecay(driveFrequency_) : 0.0f;
    p.hardness = std::max(settings.hardness, 20.0f);
    p.drivePos[0] = drivePos_[0];
    p.drivePos[1] = drivePos_[1];
    p.pickupL[0] = settings.pickupL[0];
    p.pickupL[1] = settings.pickupL[1];
    p.pickupR[0] = settings.pickupR[0];
    p.pickupR[1] = settings.pickupR[1];
    p.clearState = clearPending_ ? 1.0f : 0.0f;
    clearPending_ = false;

    // Hand this buffer up to kMaxStrikes pending strikes, spread across the
    // buffer so that a burst of strikes does not collapse into one click.
    size_t count = std::min(pendingStrikes_.size(), static_cast<size_t>(kMaxStrikes));
    float norm = kStrikeGain / std::sqrt(static_cast<float>(std::max<size_t>(modes().size(), 1)));
    for (size_t j = 0; j < count; ++j) {
        p.strikes[j] = pendingStrikes_[j];
        p.strikes[j].amp *= norm;
        p.strikes[j].offset = static_cast<float>(j * kBufferSize / count);
    }
    p.strikeCount = static_cast<uint32_t>(count);
    pendingStrikes_.erase(pendingStrikes_.begin(), pendingStrikes_.begin() + static_cast<std::ptrdiff_t>(count));

    wgpuQueueWriteBuffer(ctx_.queue(), paramsBuffer_, 0, &p, sizeof(Params));
}

const float* ModalPlate::synthesize() {
    if (!isValid()) return cpuOutput_.data();

    auto startTime = std::chrono::high_resolution_clock::now();

    writeParams();

    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);

    WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(encoder, nullptr);
    wgpuComputePassEncoderSetPipeline(pass, updatePipeline_);
    wgpuComputePassEncoderSetBindGroup(pass, 0, updateBindGroup_, 0, nullptr);
    wgpuComputePassEncoderDispatchWorkgroups(pass, kMaxModes / kWorkgroupSize, 1, 1);
    wgpuComputePassEncoderEnd(pass);
    wgpuComputePassEncoderRelease(pass);

    pass = wgpuCommandEncoderBeginComputePass(encoder, nullptr);
    wgpuComputePassEncoderSetPipeline(pass, synthPipeline_);
    wgpuComputePassEncoderSetBindGroup(pass, 0, synthBindGroup_, 0, nullptr);
    wgpuComputePassEncoderDispatchWorkgroups(pass, kBufferSize / kWorkgroupSize, 1, 1);
    wgpuComputePassEncoderEnd(pass);
    wgpuComputePassEncoderRelease(pass);

    const size_t byteSize = kBufferSize * 2 * sizeof(float);
    wgpuCommandEncoderCopyBufferToBuffer(encoder, outputBuffer_, 0, stagingBuffer_, 0, byteSize);

    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuCommandEncoderRelease(encoder);
    wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
    wgpuCommandBufferRelease(cmd);

    // Blocking readback (same approach as wgpu_synth)
    bool mapped = false;
    WGPUBufferMapCallbackInfo callbackInfo = {};
    callbackInfo.mode = WGPUCallbackMode_WaitAnyOnly;
    callbackInfo.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void* userdata1, void*) {
        *static_cast<bool*>(userdata1) = (status == WGPUMapAsyncStatus_Success);
    };
    callbackInfo.userdata1 = &mapped;

    WGPUFuture future = wgpuBufferMapAsync(stagingBuffer_, WGPUMapMode_Read, 0, byteSize, callbackInfo);
    WGPUFutureWaitInfo waitInfo = {};
    waitInfo.future = future;
    WGPUWaitStatus waitStatus = wgpuInstanceWaitAny(ctx_.instance(), 1, &waitInfo, 2000000000ULL);

    if (waitStatus == WGPUWaitStatus_Success && waitInfo.completed && mapped) {
        const void* data = wgpuBufferGetConstMappedRange(stagingBuffer_, 0, byteSize);
        if (data) std::memcpy(cpuOutput_.data(), data, byteSize);
        wgpuBufferUnmap(stagingBuffer_);
    } else {
        std::fill(cpuOutput_.begin(), cpuOutput_.end(), 0.0f);
    }

    float peak = 0.0f;
    for (float v : cpuOutput_) peak = std::max(peak, std::abs(v));
    outputPeak_ = peak;

    // Advance the driver phase in double precision, wrapped to one turn
    drivePhase_ += static_cast<double>(driveFrequency_) * kBufferSize / kSampleRate;
    drivePhase_ -= std::floor(drivePhase_);

    auto endTime = std::chrono::high_resolution_clock::now();
    lastComputeTimeMs_ = std::chrono::duration<float, std::milli>(endTime - startTime).count();

    return cpuOutput_.data();
}

} // namespace mgfx
