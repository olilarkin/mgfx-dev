#include "plate_visualizer.h"
#include <SDL3/SDL_log.h>
#include <algorithm>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace mgfx {

namespace {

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

// Mean square amplitude over the plate. The mode shapes are orthogonal, so this
// is just a weighted sum of squared mode amplitudes.
const char* kStatsShader = R"(
@group(0) @binding(1) var<storage, read> modes: array<ModeCoef>;
@group(0) @binding(2) var<storage, read_write> stats: array<vec4f>;

@compute @workgroup_size(1)
fn main() {
    var sum = 0.0;
    for (var n = 0u; n < params.gridSize; n++) {
        for (var m = 0u; m < params.gridSize; m++) {
            let c = modes[n * GRID + m];
            if (c.freq <= 0.0) {
                continue;
            }
            // Mean of the squared mode shape over the plate
            var w = 0.25;
            if (params.edges == 0u) {
                w = select(0.5, 1.0, m == 0u) * select(0.5, 1.0, n == 0u);
            }
            sum += (dot(c.g, c.g) + dot(c.h, c.h)) * w;
        }
    }
    stats[0] = vec4f(sum, 0.0, 0.0, 0.0);
}
)";

// Separable transform, part 1: sum over m for every (field column, mode row).
// xy accumulates the driven part, which is coherent (every mode moves at the
// drive frequency, so amplitudes add before squaring). z accumulates the freely
// ringing part, which is incoherent (every mode has its own frequency, so over
// time the energies add).
const char* kRowsShader = R"(
@group(0) @binding(1) var<storage, read> modes: array<ModeCoef>;
@group(0) @binding(2) var<storage, read_write> rows: array<vec4f>;

@compute @workgroup_size(64, 1)
fn main(@builtin(global_invocation_id) gid: vec3u) {
    let x = gid.x;
    let n = gid.y;
    if (x >= FIELD || n >= GRID) {
        return;
    }
    let px = (f32(x) + 0.5) / f32(FIELD);
    var acc = vec3f(0.0);
    if (n < params.gridSize) {
        for (var m = 0u; m < params.gridSize; m++) {
            let c = modes[n * GRID + m];
            if (c.freq <= 0.0) {
                continue;
            }
            let b = basis(m, px);
            acc += vec3f(c.g * b, dot(c.h, c.h) * b * b);
        }
    }
    rows[n * FIELD + x] = vec4f(acc, 0.0);
}
)";

// Separable transform, part 2: sum over n to get the squared amplitude per texel.
const char* kFieldShader = R"(
@group(0) @binding(1) var<storage, read> rows: array<vec4f>;
@group(0) @binding(2) var<storage, read_write> field: array<f32>;

@compute @workgroup_size(8, 8)
fn main(@builtin(global_invocation_id) gid: vec3u) {
    if (gid.x >= FIELD || gid.y >= FIELD) {
        return;
    }
    let py = (f32(gid.y) + 0.5) / f32(FIELD);
    var driven = vec2f(0.0);
    var ringing = 0.0;
    for (var n = 0u; n < params.gridSize; n++) {
        let r = rows[n * FIELD + gid.x];
        let b = basis(n, py);
        driven += r.xy * b;
        ringing += r.z * b * b;
    }
    field[gid.y * FIELD + gid.x] = dot(driven, driven) + ringing;
}
)";

// Shared by the sand and render shaders
const char* kVisPrelude = R"(
struct Vis {
    viewport: vec2f,       // Plate rectangle size in pixels
    fieldSize: u32,
    particleCount: u32,
    frame: u32,
    sandStep: f32,
    sandSettle: f32,
    pointSize: f32,        // Grain radius in pixels
    fieldOpacity: f32,
    time: f32,
    driveOn: f32,
    sandBrightness: f32,
    sandSpread: f32,
    pad0: f32,
    pad1: f32,
    pad2: f32,
    ripples: array<vec4f, 4>,  // x, y, age, strength
}

@group(0) @binding(1) var<uniform> vis: Vis;
@group(0) @binding(2) var<storage, read> field: array<f32>;
@group(0) @binding(3) var<storage, read> stats: array<vec4f>;

fn fieldTexel(x: i32, y: i32) -> f32 {
    let size = i32(FIELD);
    let cx = u32(clamp(x, 0, size - 1));
    let cy = u32(clamp(y, 0, size - 1));
    return field[cy * FIELD + cx];
}

// Bilinear sample of the squared amplitude at p in [0,1]^2
fn fieldAt(p: vec2f) -> f32 {
    let q = p * f32(FIELD) - 0.5;
    let base = floor(q);
    let f = q - base;
    let x = i32(base.x);
    let y = i32(base.y);
    let top = mix(fieldTexel(x, y), fieldTexel(x + 1, y), f.x);
    let bottom = mix(fieldTexel(x, y + 1), fieldTexel(x + 1, y + 1), f.x);
    return max(mix(top, bottom, f.y), 0.0);
}

fn plateRms() -> f32 {
    return sqrt(max(stats[0].x, 0.0));
}

// 0 when the plate is at rest, 1 when it vibrates strongly
fn activity(rms: f32) -> f32 {
    return clamp(sqrt(rms / 0.15), 0.0, 1.0) * smoothstep(0.00002, 0.0004, rms);
}
)";

const char* kSandShader = R"(
@group(0) @binding(4) var<storage, read_write> particles: array<vec4f>;

fn pcg(v: u32) -> u32 {
    let state = v * 747796405u + 2891336453u;
    let word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

fn rand(seed: ptr<function, u32>) -> f32 {
    *seed = pcg(*seed);
    return f32(*seed >> 8u) / 16777216.0;
}

@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) gid: vec3u) {
    let i = gid.x;
    if (i >= vis.particleCount) {
        return;
    }
    let p = particles[i];
    var seed = pcg(i ^ pcg(vis.frame));

    let rms = plateRms();
    let inv = 1.0 / max(rms, 1e-12);
    let level = activity(rms);

    // Local amplitude relative to the plate average, and which way is quieter
    let a = sqrt(fieldAt(p.xy)) * inv;
    let e = 1.0 / f32(FIELD);
    var grad = vec2f(
        sqrt(fieldAt(p.xy + vec2f(e, 0.0))) - sqrt(fieldAt(p.xy - vec2f(e, 0.0))),
        sqrt(fieldAt(p.xy + vec2f(0.0, e))) - sqrt(fieldAt(p.xy - vec2f(0.0, e))));
    let gradLen = length(grad);
    if (gradLen > 1e-20) {
        grad /= gradLen;
    } else {
        grad = vec2f(0.0);
    }

    // A grain bounces further the harder the plate shakes under it, so grains
    // pile up where it does not shake at all.
    // The small constant keeps grains on a nodal line jostling a little, which
    // gives the lines their width (real grains pile up instead).
    let energy = level * min(a, 2.5);
    let angle = TAU * rand(&seed);
    let hop = vec2f(cos(angle), sin(angle)) * (0.4 + 1.2 * rand(&seed));
    var step = vis.sandStep * (hop * (energy + level * vis.sandSpread) - vis.sandSettle * energy * grad);
    // Positions are normalized, so correct the step for a non-square plate
    let stretch = sqrt(params.aspect);
    step *= vec2f(1.0 / stretch, stretch);

    // Bounce off the plate edges
    var q = p.xy + step;
    q = abs(q);
    q = 1.0 - abs(1.0 - q);
    q = clamp(q, vec2f(0.0), vec2f(1.0));

    particles[i] = vec4f(q, mix(p.z, energy, 0.2), p.w);
}
)";

const char* kRenderShader = R"(
@group(0) @binding(4) var<storage, read> particles: array<vec4f>;

struct PlateOut {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_plate(@builtin(vertex_index) vi: u32) -> PlateOut {
    // One triangle covering the viewport
    let p = vec2f(f32((vi << 1u) & 2u), f32(vi & 2u));
    var out: PlateOut;
    out.position = vec4f(p * 2.0 - 1.0, 0.0, 1.0);
    out.uv = vec2f(p.x, 1.0 - p.y);
    return out;
}

fn hash21(p: vec2f) -> f32 {
    var q = fract(p * vec2f(123.34, 456.21));
    q += dot(q, q + 45.32);
    return fract(q.x * q.y);
}

// Amplitude colour ramp: deep blue -> teal -> amber
fn ramp(t: f32) -> vec3f {
    let cold = vec3f(0.05, 0.16, 0.42);
    let mid = vec3f(0.05, 0.50, 0.55);
    let hot = vec3f(1.00, 0.62, 0.22);
    return mix(mix(cold, mid, smoothstep(0.0, 0.5, t)), hot, smoothstep(0.45, 1.0, t));
}

// Antialiased ring; distances in pixels
fn ring(dist: f32, radius: f32, width: f32) -> f32 {
    return 1.0 - smoothstep(width * 0.5, width * 0.5 + 1.0, abs(dist - radius));
}

@fragment
fn fs_plate(in: PlateOut) -> @location(0) vec4f {
    let uv = in.uv;
    let px = uv * vis.viewport;
    let unit = vis.pointSize;  // Scales markers with the display

    // Brushed metal
    let streak = hash21(vec2f(floor(uv.x * 9.0), floor(uv.y * vis.viewport.y * 0.7)));
    let sheen = exp(-pow((uv.x + uv.y - 0.85) * 1.7, 2.0));
    var col = vec3f(0.070, 0.075, 0.090) + 0.014 * (streak - 0.5) + 0.030 * sheen;

    // Vibration amplitude, relative to the plate average
    let rms = plateRms();
    let a = sqrt(fieldAt(uv)) / max(rms, 1e-12);
    let t = clamp(a / 2.2, 0.0, 1.0);
    col += vis.fieldOpacity * activity(rms) * ramp(t) * t;

    // Strike ripples
    for (var k = 0u; k < 4u; k++) {
        let r = vis.ripples[k];
        if (r.w <= 0.0) {
            continue;
        }
        let d = length((uv - r.xy) * vis.viewport) / vis.viewport.y;
        let wave = exp(-pow((d - r.z * 0.9) * 45.0, 2.0)) * r.w * exp(-r.z * 4.0);
        col += wave * vec3f(0.55, 0.60, 0.70);
    }

    // Driver: amber ring, pulsing while it is running
    let driveDist = length(px - params.drivePos * vis.viewport);
    let pulse = 0.5 + 0.5 * sin(vis.time * 9.0);
    let driveCol = mix(vec3f(0.45, 0.47, 0.52), vec3f(1.0, 0.70, 0.25), vis.driveOn);
    col = mix(col, driveCol, ring(driveDist, 8.0 * unit, 1.6 * unit) * 0.9);
    col = mix(col, driveCol, (1.0 - smoothstep(2.0 * unit, 2.0 * unit + 1.0, driveDist))
                             * mix(0.5, 0.5 + 0.5 * pulse, vis.driveOn));

    // Pickups: small hollow squares (left = cyan, right = pink)
    let dl = abs(px - params.pickupL * vis.viewport);
    let dr = abs(px - params.pickupR * vis.viewport);
    col = mix(col, vec3f(0.35, 0.80, 0.90), ring(max(dl.x, dl.y), 4.0 * unit, 1.2 * unit) * 0.7);
    col = mix(col, vec3f(0.95, 0.45, 0.65), ring(max(dr.x, dr.y), 4.0 * unit, 1.2 * unit) * 0.7);

    // Bevelled edge
    let edge = min(min(px.x, px.y), min(vis.viewport.x - px.x, vis.viewport.y - px.y));
    col *= 0.55 + 0.45 * smoothstep(0.0, 3.0 * unit, edge);
    col += 0.05 * (1.0 - smoothstep(0.0, 1.5 * unit, abs(edge - 3.0 * unit)));

    return vec4f(col, 1.0);
}

struct GrainOut {
    @builtin(position) position: vec4f,
    @location(0) local: vec2f,
    @location(1) energy: f32,
}

@vertex
fn vs_grain(@builtin(vertex_index) vi: u32, @builtin(instance_index) ii: u32) -> GrainOut {
    const corners = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(-1.0, 1.0),
        vec2f(-1.0, 1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0));
    let p = particles[ii];
    let c = corners[vi];
    let center = vec2f(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0);
    var out: GrainOut;
    out.position = vec4f(center + c * vis.pointSize * 2.0 / vis.viewport, 0.0, 1.0);
    out.local = c;
    out.energy = p.z;
    return out;
}

@fragment
fn fs_grain(in: GrainOut) -> @location(0) vec4f {
    let alpha = (1.0 - smoothstep(0.35, 1.0, length(in.local))) * vis.sandBrightness;
    // Resting grains are warm sand; bouncing grains are fainter and cooler
    let moving = clamp(in.energy * 0.8, 0.0, 1.0);
    let col = mix(vec3f(1.00, 0.86, 0.62), vec3f(0.55, 0.70, 0.95), moving);
    return vec4f(col * alpha * mix(1.0, 0.55, moving), alpha);
}
)";

} // namespace

PlateVisualizer::PlateVisualizer(Context& ctx, Window* window, ModalPlate& plate)
    : ctx_(ctx)
    , window_(window)
    , plate_(plate)
{
    createPipelines();
    createBuffers();
    scatter();
}

PlateVisualizer::~PlateVisualizer() {
    if (statsBindGroup_) wgpuBindGroupRelease(statsBindGroup_);
    if (rowsBindGroup_) wgpuBindGroupRelease(rowsBindGroup_);
    if (fieldBindGroup_) wgpuBindGroupRelease(fieldBindGroup_);
    if (sandBindGroup_) wgpuBindGroupRelease(sandBindGroup_);
    if (renderBindGroup_) wgpuBindGroupRelease(renderBindGroup_);
    if (particleBuffer_) wgpuBufferRelease(particleBuffer_);
    if (fieldBuffer_) wgpuBufferRelease(fieldBuffer_);
    if (rowsBuffer_) wgpuBufferRelease(rowsBuffer_);
    if (statsBuffer_) wgpuBufferRelease(statsBuffer_);
    if (visBuffer_) wgpuBufferRelease(visBuffer_);
    if (transformLayout_) wgpuBindGroupLayoutRelease(transformLayout_);
    if (sandLayout_) wgpuBindGroupLayoutRelease(sandLayout_);
    if (renderLayout_) wgpuBindGroupLayoutRelease(renderLayout_);
    if (grainPipeline_) wgpuRenderPipelineRelease(grainPipeline_);
    if (platePipeline_) wgpuRenderPipelineRelease(platePipeline_);
    if (sandPipeline_) wgpuComputePipelineRelease(sandPipeline_);
    if (fieldPipeline_) wgpuComputePipelineRelease(fieldPipeline_);
    if (rowsPipeline_) wgpuComputePipelineRelease(rowsPipeline_);
    if (statsPipeline_) wgpuComputePipelineRelease(statsPipeline_);
    if (renderShader_) wgpuShaderModuleRelease(renderShader_);
    if (sandShader_) wgpuShaderModuleRelease(sandShader_);
    if (fieldShader_) wgpuShaderModuleRelease(fieldShader_);
    if (rowsShader_) wgpuShaderModuleRelease(rowsShader_);
    if (statsShader_) wgpuShaderModuleRelease(statsShader_);
}

void PlateVisualizer::createPipelines() {
    WGPUDevice device = ctx_.device();

    const std::string prelude = std::string(ModalPlate::shaderPrelude()) +
                                "const FIELD: u32 = " + std::to_string(kFieldSize) + "u;\n";
    const std::string visPrelude = prelude + kVisPrelude;

    statsShader_ = createShader(device, prelude + kStatsShader, "Plate Stats");
    rowsShader_ = createShader(device, prelude + kRowsShader, "Plate Field Rows");
    fieldShader_ = createShader(device, prelude + kFieldShader, "Plate Field");
    sandShader_ = createShader(device, visPrelude + kSandShader, "Plate Sand");
    renderShader_ = createShader(device, visPrelude + kRenderShader, "Plate Render");
    if (!statsShader_ || !rowsShader_ || !fieldShader_ || !sandShader_ || !renderShader_) {
        SDL_Log("PlateVisualizer: Failed to create shader modules");
        return;
    }

    auto makeLayout = [device](const std::vector<WGPUBufferBindingType>& types, WGPUShaderStage visibility) {
        std::vector<WGPUBindGroupLayoutEntry> entries(types.size());
        for (size_t i = 0; i < types.size(); ++i) {
            entries[i] = {};
            entries[i].binding = static_cast<uint32_t>(i);
            entries[i].visibility = visibility;
            entries[i].buffer.type = types[i];
        }
        WGPUBindGroupLayoutDescriptor desc = {};
        desc.entryCount = entries.size();
        desc.entries = entries.data();
        return wgpuDeviceCreateBindGroupLayout(device, &desc);
    };

    const auto uniform = WGPUBufferBindingType_Uniform;
    const auto readOnly = WGPUBufferBindingType_ReadOnlyStorage;
    const auto readWrite = WGPUBufferBindingType_Storage;

    transformLayout_ = makeLayout({uniform, readOnly, readWrite}, WGPUShaderStage_Compute);
    sandLayout_ = makeLayout({uniform, uniform, readOnly, readOnly, readWrite}, WGPUShaderStage_Compute);
    renderLayout_ = makeLayout({uniform, uniform, readOnly, readOnly, readOnly},
                               WGPUShaderStage_Vertex | WGPUShaderStage_Fragment);

    auto makePipelineLayout = [device](WGPUBindGroupLayout layout) {
        WGPUPipelineLayoutDescriptor desc = {};
        desc.bindGroupLayoutCount = 1;
        desc.bindGroupLayouts = &layout;
        return wgpuDeviceCreatePipelineLayout(device, &desc);
    };

    auto makeCompute = [&](WGPUBindGroupLayout layout, WGPUShaderModule shader, const char* label) {
        WGPUPipelineLayout pipelineLayout = makePipelineLayout(layout);
        WGPUComputePipelineDescriptor desc = {};
        desc.label = toStringView(label);
        desc.layout = pipelineLayout;
        desc.compute.module = shader;
        desc.compute.entryPoint = toStringView("main");
        WGPUComputePipeline pipeline = wgpuDeviceCreateComputePipeline(device, &desc);
        wgpuPipelineLayoutRelease(pipelineLayout);
        return pipeline;
    };

    statsPipeline_ = makeCompute(transformLayout_, statsShader_, "Plate Stats");
    rowsPipeline_ = makeCompute(transformLayout_, rowsShader_, "Plate Field Rows");
    fieldPipeline_ = makeCompute(transformLayout_, fieldShader_, "Plate Field");
    sandPipeline_ = makeCompute(sandLayout_, sandShader_, "Plate Sand");

    auto makeRender = [&](const char* vertexEntry, const char* fragmentEntry, bool additive, const char* label) {
        WGPUPipelineLayout pipelineLayout = makePipelineLayout(renderLayout_);

        WGPUBlendState blend = {};
        blend.color.operation = WGPUBlendOperation_Add;
        blend.color.srcFactor = WGPUBlendFactor_One;
        blend.color.dstFactor = WGPUBlendFactor_One;
        // Leave the destination alpha alone so the window stays opaque
        blend.alpha.operation = WGPUBlendOperation_Add;
        blend.alpha.srcFactor = WGPUBlendFactor_Zero;
        blend.alpha.dstFactor = WGPUBlendFactor_One;

        WGPUColorTargetState target = {};
        target.format = window_->surfaceFormat();
        target.blend = additive ? &blend : nullptr;
        target.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = renderShader_;
        fragment.entryPoint = toStringView(fragmentEntry);
        fragment.targetCount = 1;
        fragment.targets = &target;

        WGPURenderPipelineDescriptor desc = {};
        desc.label = toStringView(label);
        desc.layout = pipelineLayout;
        desc.vertex.module = renderShader_;
        desc.vertex.entryPoint = toStringView(vertexEntry);
        desc.fragment = &fragment;
        desc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        desc.primitive.frontFace = WGPUFrontFace_CCW;
        desc.primitive.cullMode = WGPUCullMode_None;
        desc.multisample.count = 1;
        desc.multisample.mask = 0xFFFFFFFF;

        WGPURenderPipeline pipeline = wgpuDeviceCreateRenderPipeline(device, &desc);
        wgpuPipelineLayoutRelease(pipelineLayout);
        return pipeline;
    };

    platePipeline_ = makeRender("vs_plate", "fs_plate", false, "Plate");
    grainPipeline_ = makeRender("vs_grain", "fs_grain", true, "Plate Sand Grains");
}

void PlateVisualizer::createBuffers() {
    WGPUDevice device = ctx_.device();
    if (!transformLayout_ || !sandLayout_ || !renderLayout_) return;

    const uint64_t statsSize = 4 * sizeof(float);
    const uint64_t rowsSize = static_cast<uint64_t>(kFieldSize) * ModalPlate::kGrid * 4 * sizeof(float);
    const uint64_t fieldSize = static_cast<uint64_t>(kFieldSize) * kFieldSize * sizeof(float);
    const uint64_t particleSize = static_cast<uint64_t>(kMaxParticles) * 4 * sizeof(float);

    visBuffer_ = createBuffer(device, sizeof(VisParams),
                              WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst, "Plate Vis Params");
    statsBuffer_ = createBuffer(device, statsSize, WGPUBufferUsage_Storage, "Plate Stats");
    rowsBuffer_ = createBuffer(device, rowsSize, WGPUBufferUsage_Storage, "Plate Field Rows");
    fieldBuffer_ = createBuffer(device, fieldSize, WGPUBufferUsage_Storage, "Plate Field");
    particleBuffer_ = createBuffer(device, particleSize,
                                   WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst, "Plate Sand");

    auto makeBindGroup = [device](WGPUBindGroupLayout layout, const std::vector<WGPUBuffer>& buffers) {
        std::vector<WGPUBindGroupEntry> entries(buffers.size());
        for (size_t i = 0; i < buffers.size(); ++i) {
            entries[i] = {};
            entries[i].binding = static_cast<uint32_t>(i);
            entries[i].buffer = buffers[i];
            entries[i].size = WGPU_WHOLE_SIZE;
        }
        WGPUBindGroupDescriptor desc = {};
        desc.layout = layout;
        desc.entryCount = entries.size();
        desc.entries = entries.data();
        return wgpuDeviceCreateBindGroup(device, &desc);
    };

    WGPUBuffer params = plate_.paramsBuffer();
    WGPUBuffer modes = plate_.modeBuffer();

    statsBindGroup_ = makeBindGroup(transformLayout_, {params, modes, statsBuffer_});
    rowsBindGroup_ = makeBindGroup(transformLayout_, {params, modes, rowsBuffer_});
    fieldBindGroup_ = makeBindGroup(transformLayout_, {params, rowsBuffer_, fieldBuffer_});
    sandBindGroup_ = makeBindGroup(sandLayout_, {params, visBuffer_, fieldBuffer_, statsBuffer_, particleBuffer_});
    renderBindGroup_ = makeBindGroup(renderLayout_, {params, visBuffer_, fieldBuffer_, statsBuffer_, particleBuffer_});
}

void PlateVisualizer::scatter() {
    if (!particleBuffer_) return;
    std::vector<float> data(static_cast<size_t>(kMaxParticles) * 4);
    std::mt19937 rng(1787);  // Chladni published his figures in 1787
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    for (int i = 0; i < kMaxParticles; ++i) {
        data[static_cast<size_t>(i) * 4 + 0] = dist(rng);
        data[static_cast<size_t>(i) * 4 + 1] = dist(rng);
        data[static_cast<size_t>(i) * 4 + 2] = 0.0f;
        data[static_cast<size_t>(i) * 4 + 3] = 0.0f;
    }
    wgpuQueueWriteBuffer(ctx_.queue(), particleBuffer_, 0, data.data(), data.size() * sizeof(float));
}

void PlateVisualizer::addRipple(float x, float y, float strength) {
    ripples_[static_cast<size_t>(nextRipple_)] = {x, y, 0.0f, strength};
    nextRipple_ = (nextRipple_ + 1) % kMaxRipples;
}

void PlateVisualizer::writeVisParams() {
    vis_.fieldSize = kFieldSize;
    vis_.particleCount = static_cast<uint32_t>(std::clamp(settings.particleCount, 0, static_cast<int>(kMaxParticles)));
    vis_.frame = frame_;
    vis_.sandSettle = settings.sandSettle;
    vis_.fieldOpacity = settings.fieldOpacity;
    vis_.sandBrightness = settings.sandBrightness;
    vis_.sandSpread = settings.sandSpread;
    vis_.time = time_;
    vis_.driveOn = plate_.driveEnabled() ? 1.0f : 0.0f;
    for (int k = 0; k < kMaxRipples; ++k) {
        std::memcpy(vis_.ripples[k], ripples_[static_cast<size_t>(k)].data(), 4 * sizeof(float));
    }
    wgpuQueueWriteBuffer(ctx_.queue(), visBuffer_, 0, &vis_, sizeof(VisParams));
}

void PlateVisualizer::update(float deltaTime) {
    if (!isValid() || !statsPipeline_ || !sandBindGroup_) return;

    time_ += deltaTime;
    ++frame_;
    for (auto& r : ripples_) {
        if (r[3] <= 0.0f) continue;
        r[2] += deltaTime;
        if (r[2] > 1.5f) r[3] = 0.0f;
    }

    // Frame-rate independent sand speed (clamped so a hitch does not fling it)
    vis_.sandStep = settings.sandSpeed * std::clamp(deltaTime * 60.0f, 0.25f, 2.0f);
    writeVisParams();

    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);
    WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(encoder, nullptr);

    wgpuComputePassEncoderSetPipeline(pass, statsPipeline_);
    wgpuComputePassEncoderSetBindGroup(pass, 0, statsBindGroup_, 0, nullptr);
    wgpuComputePassEncoderDispatchWorkgroups(pass, 1, 1, 1);

    wgpuComputePassEncoderSetPipeline(pass, rowsPipeline_);
    wgpuComputePassEncoderSetBindGroup(pass, 0, rowsBindGroup_, 0, nullptr);
    wgpuComputePassEncoderDispatchWorkgroups(pass, kFieldSize / 64, ModalPlate::kGrid, 1);

    wgpuComputePassEncoderSetPipeline(pass, fieldPipeline_);
    wgpuComputePassEncoderSetBindGroup(pass, 0, fieldBindGroup_, 0, nullptr);
    wgpuComputePassEncoderDispatchWorkgroups(pass, kFieldSize / 8, kFieldSize / 8, 1);

    if (vis_.particleCount > 0) {
        wgpuComputePassEncoderSetPipeline(pass, sandPipeline_);
        wgpuComputePassEncoderSetBindGroup(pass, 0, sandBindGroup_, 0, nullptr);
        wgpuComputePassEncoderDispatchWorkgroups(pass, (vis_.particleCount + 63) / 64, 1, 1);
    }

    wgpuComputePassEncoderEnd(pass);
    wgpuComputePassEncoderRelease(pass);

    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuCommandEncoderRelease(encoder);
    wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
    wgpuCommandBufferRelease(cmd);
}

void PlateVisualizer::render(WGPURenderPassEncoder pass, float x, float y, float width, float height,
                             float targetWidth, float targetHeight, float displayScale) {
    if (!isValid() || !renderBindGroup_ || width < 1.0f || height < 1.0f) return;

    // The viewport size and grain size depend on the layout, which is only
    // known at render time, so write those two fields separately.
    vis_.viewport[0] = width;
    vis_.viewport[1] = height;
    vis_.pointSize = settings.pointSize * displayScale;
    wgpuQueueWriteBuffer(ctx_.queue(), visBuffer_, 0, &vis_, sizeof(VisParams));

    wgpuRenderPassEncoderSetViewport(pass, x, y, width, height, 0.0f, 1.0f);
    wgpuRenderPassEncoderSetScissorRect(pass, static_cast<uint32_t>(x), static_cast<uint32_t>(y),
                                        static_cast<uint32_t>(width), static_cast<uint32_t>(height));
    wgpuRenderPassEncoderSetBindGroup(pass, 0, renderBindGroup_, 0, nullptr);

    wgpuRenderPassEncoderSetPipeline(pass, platePipeline_);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);

    if (vis_.particleCount > 0) {
        wgpuRenderPassEncoderSetPipeline(pass, grainPipeline_);
        wgpuRenderPassEncoderDraw(pass, 6, vis_.particleCount, 0, 0);
    }

    // Restore the full-target viewport for whatever draws next (ImGui)
    wgpuRenderPassEncoderSetViewport(pass, 0.0f, 0.0f, targetWidth, targetHeight, 0.0f, 1.0f);
    wgpuRenderPassEncoderSetScissorRect(pass, 0, 0, static_cast<uint32_t>(targetWidth),
                                        static_cast<uint32_t>(targetHeight));
}

} // namespace mgfx
