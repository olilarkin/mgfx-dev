#include "mgfx_postprocess_effects.h"
#include <algorithm>
#include <cstring>
#include <cmath>

namespace mgfx {

namespace {

// Helper to convert C string to WGPUStringView
inline WGPUStringView toStringView(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

// Helper to create shader module from WGSL source
WGPUShaderModule createShaderModule(WGPUDevice device, const char* source) {
    WGPUShaderSourceWGSL wgslSource = {};
    wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgslSource.code = toStringView(source);

    WGPUShaderModuleDescriptor shaderDesc = {};
    shaderDesc.nextInChain = &wgslSource.chain;
    return wgpuDeviceCreateShaderModule(device, &shaderDesc);
}

// Common vertex shader for full-screen effects
const char* kFullscreenVS = R"(
struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 3>(
        vec2f(-1.0, -1.0),
        vec2f(3.0, -1.0),
        vec2f(-1.0, 3.0)
    );
    var uv = array<vec2f, 3>(
        vec2f(0.0, 1.0),
        vec2f(2.0, 1.0),
        vec2f(0.0, -1.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}
)";

// ─────────────────────────────────────────────────────────────────────────────
// Vignette Shader
// ─────────────────────────────────────────────────────────────────────────────

const char* kVignetteShader = R"(
struct Uniforms {
    intensity: f32,
    radius: f32,
    softness: f32,
    _padding: f32,
}

@group(0) @binding(0) var<uniform> u: Uniforms;
@group(0) @binding(1) var inputTexture: texture_2d<f32>;
@group(0) @binding(2) var inputSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 3>(
        vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0)
    );
    var uv = array<vec2f, 3>(
        vec2f(0.0, 1.0), vec2f(2.0, 1.0), vec2f(0.0, -1.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let color = textureSample(inputTexture, inputSampler, uv);

    // Calculate vignette
    let center = vec2f(0.5, 0.5);
    let dist = distance(uv, center) * 1.414;  // Normalize to [0, 1] at corners
    let vignette = smoothstep(u.radius, u.radius - u.softness, dist);
    let factor = mix(1.0, vignette, u.intensity);

    return vec4f(color.rgb * factor, color.a);
}
)";

// ─────────────────────────────────────────────────────────────────────────────
// Pixelate Shader
// ─────────────────────────────────────────────────────────────────────────────

const char* kPixelateShader = R"(
struct Uniforms {
    resolution: vec2f,
    pixelSize: f32,
    _padding: f32,
}

@group(0) @binding(0) var<uniform> u: Uniforms;
@group(0) @binding(1) var inputTexture: texture_2d<f32>;
@group(0) @binding(2) var inputSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 3>(
        vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0)
    );
    var uv = array<vec2f, 3>(
        vec2f(0.0, 1.0), vec2f(2.0, 1.0), vec2f(0.0, -1.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let pixelCount = u.resolution / u.pixelSize;
    let pixelUV = floor(uv * pixelCount) / pixelCount;
    return textureSample(inputTexture, inputSampler, pixelUV);
}
)";

// ─────────────────────────────────────────────────────────────────────────────
// Chromatic Aberration Shader
// ─────────────────────────────────────────────────────────────────────────────

const char* kChromaticShader = R"(
struct Uniforms {
    amount: f32,
    angle: f32,
    _padding: vec2f,
}

@group(0) @binding(0) var<uniform> u: Uniforms;
@group(0) @binding(1) var inputTexture: texture_2d<f32>;
@group(0) @binding(2) var inputSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 3>(
        vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0)
    );
    var uv = array<vec2f, 3>(
        vec2f(0.0, 1.0), vec2f(2.0, 1.0), vec2f(0.0, -1.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let dir = vec2f(cos(u.angle), sin(u.angle)) * u.amount;

    let r = textureSample(inputTexture, inputSampler, uv + dir).r;
    let g = textureSample(inputTexture, inputSampler, uv).g;
    let b = textureSample(inputTexture, inputSampler, uv - dir).b;
    let a = textureSample(inputTexture, inputSampler, uv).a;

    return vec4f(r, g, b, a);
}
)";

// ─────────────────────────────────────────────────────────────────────────────
// Color Grade Shader
// ─────────────────────────────────────────────────────────────────────────────

const char* kColorGradeShader = R"(
struct Uniforms {
    saturation: f32,
    contrast: f32,
    brightness: f32,
    gamma: f32,
    temperature: f32,
    _padding1: f32,
    _padding2: f32,
    _padding3: f32,
}

@group(0) @binding(0) var<uniform> u: Uniforms;
@group(0) @binding(1) var inputTexture: texture_2d<f32>;
@group(0) @binding(2) var inputSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 3>(
        vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0)
    );
    var uv = array<vec2f, 3>(
        vec2f(0.0, 1.0), vec2f(2.0, 1.0), vec2f(0.0, -1.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    var color = textureSample(inputTexture, inputSampler, uv).rgb;

    // Brightness
    color = color + vec3f(u.brightness);

    // Contrast
    color = (color - 0.5) * u.contrast + 0.5;

    // Saturation
    let luminance = dot(color, vec3f(0.2126, 0.7152, 0.0722));
    color = mix(vec3f(luminance), color, u.saturation);

    // Temperature (warm/cool shift)
    if (u.temperature > 0.0) {
        color.r = color.r + u.temperature * 0.1;
        color.b = color.b - u.temperature * 0.1;
    } else {
        color.r = color.r + u.temperature * 0.1;
        color.b = color.b - u.temperature * 0.1;
    }

    // Gamma correction
    color = pow(max(color, vec3f(0.0)), vec3f(1.0 / u.gamma));

    // Clamp to valid range
    color = clamp(color, vec3f(0.0), vec3f(1.0));

    return vec4f(color, 1.0);
}
)";

// ─────────────────────────────────────────────────────────────────────────────
// CRT Shader
// ─────────────────────────────────────────────────────────────────────────────

const char* kCRTShader = R"(
struct Uniforms {
    resolution: vec2f,
    time: f32,
    scanlineIntensity: f32,
    curvature: f32,
    chromaticAberration: f32,
    vignetteIntensity: f32,
    flickerIntensity: f32,
    noiseIntensity: f32,
    _padding: f32,
}

@group(0) @binding(0) var<uniform> u: Uniforms;
@group(0) @binding(1) var inputTexture: texture_2d<f32>;
@group(0) @binding(2) var inputSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 3>(
        vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0)
    );
    var uv = array<vec2f, 3>(
        vec2f(0.0, 1.0), vec2f(2.0, 1.0), vec2f(0.0, -1.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

// Simple hash for noise
fn hash(p: vec2f) -> f32 {
    var p3 = fract(vec3f(p.x, p.y, p.x) * 0.1031);
    p3 = p3 + dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    // Apply barrel distortion (curvature)
    var curvedUV = uv - 0.5;
    let dist = dot(curvedUV, curvedUV);
    curvedUV = curvedUV * (1.0 + u.curvature * dist);
    curvedUV = curvedUV + 0.5;

    // Compute out-of-bounds mask (0 = out of bounds, 1 = in bounds)
    // Using select to avoid non-uniform control flow
    let inBounds = select(0.0, 1.0,
        curvedUV.x >= 0.0 && curvedUV.x <= 1.0 &&
        curvedUV.y >= 0.0 && curvedUV.y <= 1.0);

    // Clamp UVs for texture sampling (sampler will clamp anyway but this is explicit)
    let sampleUV = clamp(curvedUV, vec2f(0.0), vec2f(1.0));

    // Chromatic aberration
    let caOffset = u.chromaticAberration * (sampleUV - 0.5);
    let r = textureSample(inputTexture, inputSampler, sampleUV + caOffset).r;
    let g = textureSample(inputTexture, inputSampler, sampleUV).g;
    let b = textureSample(inputTexture, inputSampler, sampleUV - caOffset).b;
    var color = vec3f(r, g, b);

    // Scanlines
    let scanline = sin(sampleUV.y * u.resolution.y * 3.14159) * 0.5 + 0.5;
    color = color * (1.0 - u.scanlineIntensity * (1.0 - scanline));

    // Flicker
    let flicker = 1.0 - u.flickerIntensity * sin(u.time * 10.0) * 0.5;
    color = color * flicker;

    // Noise
    let noise = hash(sampleUV * u.resolution + u.time * 1000.0) * 2.0 - 1.0;
    color = color + vec3f(noise * u.noiseIntensity);

    // Vignette
    let vignetteCenter = vec2f(0.5, 0.5);
    let vignetteDist = distance(sampleUV, vignetteCenter) * 1.414;
    let vignette = smoothstep(0.8, 0.4, vignetteDist);
    color = color * mix(1.0, vignette, u.vignetteIntensity);

    // Apply out-of-bounds mask (black for curved edges)
    color = color * inBounds;

    return vec4f(clamp(color, vec3f(0.0), vec3f(1.0)), 1.0);
}
)";

// ─────────────────────────────────────────────────────────────────────────────
// Film Grain Shader
// ─────────────────────────────────────────────────────────────────────────────

const char* kFilmGrainShader = R"(
struct Uniforms {
    time: f32,
    intensity: f32,
    speed: f32,
    colored: u32,
}

@group(0) @binding(0) var<uniform> u: Uniforms;
@group(0) @binding(1) var inputTexture: texture_2d<f32>;
@group(0) @binding(2) var inputSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 3>(
        vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0)
    );
    var uv = array<vec2f, 3>(
        vec2f(0.0, 1.0), vec2f(2.0, 1.0), vec2f(0.0, -1.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

fn hash(p: vec2f) -> f32 {
    var p3 = fract(vec3f(p.x, p.y, p.x) * 0.1031);
    p3 = p3 + dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

fn hash3(p: vec2f) -> vec3f {
    var p3 = fract(vec3f(p.x, p.y, p.x) * vec3f(0.1031, 0.1030, 0.0973));
    p3 = p3 + dot(p3, p3.yxz + 33.33);
    return fract((p3.xxy + p3.yxx) * p3.zyx);
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let color = textureSample(inputTexture, inputSampler, uv);

    // Animated grain
    let t = floor(u.time * u.speed);
    var grain: vec3f;

    if (u.colored != 0u) {
        grain = hash3(uv * 1000.0 + t) * 2.0 - 1.0;
    } else {
        let g = hash(uv * 1000.0 + t) * 2.0 - 1.0;
        grain = vec3f(g, g, g);
    }

    let result = color.rgb + grain * u.intensity;
    return vec4f(clamp(result, vec3f(0.0), vec3f(1.0)), color.a);
}
)";

// ─────────────────────────────────────────────────────────────────────────────
// Bloom Shaders (simplified single-pass version)
// ─────────────────────────────────────────────────────────────────────────────

const char* kBloomThresholdShader = R"(
struct Uniforms {
    threshold: f32,
    _padding1: f32,
    _padding2: f32,
    _padding3: f32,
}

@group(0) @binding(0) var<uniform> u: Uniforms;
@group(0) @binding(1) var inputTexture: texture_2d<f32>;
@group(0) @binding(2) var inputSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 3>(
        vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0)
    );
    var uv = array<vec2f, 3>(
        vec2f(0.0, 1.0), vec2f(2.0, 1.0), vec2f(0.0, -1.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let color = textureSample(inputTexture, inputSampler, uv);
    let luminance = dot(color.rgb, vec3f(0.2126, 0.7152, 0.0722));
    let brightness = max(luminance - u.threshold, 0.0);
    let contribution = brightness / (brightness + 1.0);
    return vec4f(color.rgb * contribution, 1.0);
}
)";

const char* kBloomBlurShader = R"(
struct Uniforms {
    direction: vec2f,
    _padding: vec2f,
}

@group(0) @binding(0) var<uniform> u: Uniforms;
@group(0) @binding(1) var inputTexture: texture_2d<f32>;
@group(0) @binding(2) var inputSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 3>(
        vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0)
    );
    var uv = array<vec2f, 3>(
        vec2f(0.0, 1.0), vec2f(2.0, 1.0), vec2f(0.0, -1.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let weights = array<f32, 5>(0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
    var result = textureSample(inputTexture, inputSampler, uv) * weights[0];
    for (var i = 1; i < 5; i++) {
        let offset = u.direction * f32(i);
        result = result + textureSample(inputTexture, inputSampler, uv + offset) * weights[i];
        result = result + textureSample(inputTexture, inputSampler, uv - offset) * weights[i];
    }
    return result;
}
)";

const char* kBloomCompositeShader = R"(
struct Uniforms {
    intensity: f32,
    _padding1: f32,
    _padding2: f32,
    _padding3: f32,
}

@group(0) @binding(0) var<uniform> u: Uniforms;
@group(0) @binding(1) var sceneTexture: texture_2d<f32>;
@group(0) @binding(2) var bloomTexture: texture_2d<f32>;
@group(0) @binding(3) var inputSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 3>(
        vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0)
    );
    var uv = array<vec2f, 3>(
        vec2f(0.0, 1.0), vec2f(2.0, 1.0), vec2f(0.0, -1.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let scene = textureSample(sceneTexture, inputSampler, uv);
    let bloom = textureSample(bloomTexture, inputSampler, uv);
    return vec4f(scene.rgb + bloom.rgb * u.intensity, scene.a);
}
)";

// Helper to create a standard effect bind group layout (uniform + texture + sampler)
WGPUBindGroupLayout createStandardLayout(WGPUDevice device) {
    WGPUBindGroupLayoutEntry entries[3] = {};

    entries[0].binding = 0;
    entries[0].visibility = WGPUShaderStage_Fragment;
    entries[0].buffer.type = WGPUBufferBindingType_Uniform;

    entries[1].binding = 1;
    entries[1].visibility = WGPUShaderStage_Fragment;
    entries[1].texture.sampleType = WGPUTextureSampleType_Float;
    entries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

    entries[2].binding = 2;
    entries[2].visibility = WGPUShaderStage_Fragment;
    entries[2].sampler.type = WGPUSamplerBindingType_Filtering;

    WGPUBindGroupLayoutDescriptor layoutDesc = {};
    layoutDesc.entryCount = 3;
    layoutDesc.entries = entries;

    return wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);
}

} // anonymous namespace

// ─────────────────────────────────────────────────────────────────────────────
// VignetteEffect Implementation
// ─────────────────────────────────────────────────────────────────────────────

VignetteEffect::VignetteEffect() = default;

VignetteEffect::~VignetteEffect() {
    releaseResources();
}

void VignetteEffect::releaseResources() {
    if (pipeline_) { wgpuRenderPipelineRelease(pipeline_); pipeline_ = nullptr; }
    if (layout_) { wgpuBindGroupLayoutRelease(layout_); layout_ = nullptr; }
    if (uniformBuffer_) { wgpuBufferRelease(uniformBuffer_); uniformBuffer_ = nullptr; }
    if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
}

bool VignetteEffect::initialize(const PostProcessContext& ctx) {
    releaseResources();
    format_ = ctx.format;

    // Create shader module
    WGPUShaderModule shaderModule = createShaderModule(ctx.device, kVignetteShader);
    if (!shaderModule) return false;

    // Create layout and pipeline
    layout_ = createStandardLayout(ctx.device);
    pipeline_ = createFullscreenPipeline(ctx.device, shaderModule, layout_, format_);

    // Create uniform buffer
    WGPUBufferDescriptor bufDesc = {};
    bufDesc.size = 16;  // 4 floats
    bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    uniformBuffer_ = wgpuDeviceCreateBuffer(ctx.device, &bufDesc);

    // Create sampler
    sampler_ = createLinearSampler(ctx.device);

    wgpuShaderModuleRelease(shaderModule);
    return pipeline_ != nullptr;
}

void VignetteEffect::process(WGPUTextureView input, WGPUTextureView output,
                             WGPUCommandEncoder encoder, const PostProcessContext& ctx) {
    // Update uniforms
    struct Uniforms {
        float intensity;
        float radius;
        float softness;
        float padding;
    } uniforms = {intensity, radius, softness, 0.0f};
    wgpuQueueWriteBuffer(ctx.queue, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

    // Create bind group
    WGPUBindGroupEntry entries[3] = {};
    entries[0].binding = 0;
    entries[0].buffer = uniformBuffer_;
    entries[0].size = sizeof(uniforms);
    entries[1].binding = 1;
    entries[1].textureView = input;
    entries[2].binding = 2;
    entries[2].sampler = sampler_;

    WGPUBindGroupDescriptor bgDesc = {};
    bgDesc.layout = layout_;
    bgDesc.entryCount = 3;
    bgDesc.entries = entries;
    WGPUBindGroup bindGroup = wgpuDeviceCreateBindGroup(ctx.device, &bgDesc);

    // Create render pass
    WGPURenderPassColorAttachment colorAttachment = {};
    colorAttachment.view = output;
    colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    colorAttachment.loadOp = WGPULoadOp_Clear;
    colorAttachment.storeOp = WGPUStoreOp_Store;
    colorAttachment.clearValue = {0.0, 0.0, 0.0, 1.0};

    WGPURenderPassDescriptor passDesc = {};
    passDesc.colorAttachmentCount = 1;
    passDesc.colorAttachments = &colorAttachment;

    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);
    wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup, 0, nullptr);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
    wgpuBindGroupRelease(bindGroup);
}

void VignetteEffect::setFloat(const std::string& name, float value) {
    if (name == "intensity") intensity = value;
    else if (name == "radius") radius = value;
    else if (name == "softness") softness = value;
}

// ─────────────────────────────────────────────────────────────────────────────
// PixelateEffect Implementation
// ─────────────────────────────────────────────────────────────────────────────

PixelateEffect::PixelateEffect() = default;

PixelateEffect::~PixelateEffect() {
    releaseResources();
}

void PixelateEffect::releaseResources() {
    if (pipeline_) { wgpuRenderPipelineRelease(pipeline_); pipeline_ = nullptr; }
    if (layout_) { wgpuBindGroupLayoutRelease(layout_); layout_ = nullptr; }
    if (uniformBuffer_) { wgpuBufferRelease(uniformBuffer_); uniformBuffer_ = nullptr; }
    if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
}

bool PixelateEffect::initialize(const PostProcessContext& ctx) {
    releaseResources();
    format_ = ctx.format;

    WGPUShaderModule shaderModule = createShaderModule(ctx.device, kPixelateShader);
    if (!shaderModule) return false;

    layout_ = createStandardLayout(ctx.device);
    pipeline_ = createFullscreenPipeline(ctx.device, shaderModule, layout_, format_);

    WGPUBufferDescriptor bufDesc = {};
    bufDesc.size = 16;
    bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    uniformBuffer_ = wgpuDeviceCreateBuffer(ctx.device, &bufDesc);

    sampler_ = createLinearSampler(ctx.device);

    wgpuShaderModuleRelease(shaderModule);
    return pipeline_ != nullptr;
}

void PixelateEffect::process(WGPUTextureView input, WGPUTextureView output,
                             WGPUCommandEncoder encoder, const PostProcessContext& ctx) {
    struct Uniforms {
        float resolutionX, resolutionY;
        float pixelSize;
        float padding;
    } uniforms = {static_cast<float>(ctx.width), static_cast<float>(ctx.height), pixelSize, 0.0f};
    wgpuQueueWriteBuffer(ctx.queue, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

    WGPUBindGroupEntry entries[3] = {};
    entries[0].binding = 0;
    entries[0].buffer = uniformBuffer_;
    entries[0].size = sizeof(uniforms);
    entries[1].binding = 1;
    entries[1].textureView = input;
    entries[2].binding = 2;
    entries[2].sampler = sampler_;

    WGPUBindGroupDescriptor bgDesc = {};
    bgDesc.layout = layout_;
    bgDesc.entryCount = 3;
    bgDesc.entries = entries;
    WGPUBindGroup bindGroup = wgpuDeviceCreateBindGroup(ctx.device, &bgDesc);

    WGPURenderPassColorAttachment colorAttachment = {};
    colorAttachment.view = output;
    colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    colorAttachment.loadOp = WGPULoadOp_Clear;
    colorAttachment.storeOp = WGPUStoreOp_Store;
    colorAttachment.clearValue = {0.0, 0.0, 0.0, 1.0};

    WGPURenderPassDescriptor passDesc = {};
    passDesc.colorAttachmentCount = 1;
    passDesc.colorAttachments = &colorAttachment;

    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);
    wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup, 0, nullptr);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
    wgpuBindGroupRelease(bindGroup);
}

void PixelateEffect::setFloat(const std::string& name, float value) {
    if (name == "pixelSize") pixelSize = value;
}

// ─────────────────────────────────────────────────────────────────────────────
// ChromaticAberrationEffect Implementation
// ─────────────────────────────────────────────────────────────────────────────

ChromaticAberrationEffect::ChromaticAberrationEffect() = default;

ChromaticAberrationEffect::~ChromaticAberrationEffect() {
    releaseResources();
}

void ChromaticAberrationEffect::releaseResources() {
    if (pipeline_) { wgpuRenderPipelineRelease(pipeline_); pipeline_ = nullptr; }
    if (layout_) { wgpuBindGroupLayoutRelease(layout_); layout_ = nullptr; }
    if (uniformBuffer_) { wgpuBufferRelease(uniformBuffer_); uniformBuffer_ = nullptr; }
    if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
}

bool ChromaticAberrationEffect::initialize(const PostProcessContext& ctx) {
    releaseResources();
    format_ = ctx.format;

    WGPUShaderModule shaderModule = createShaderModule(ctx.device, kChromaticShader);
    if (!shaderModule) return false;

    layout_ = createStandardLayout(ctx.device);
    pipeline_ = createFullscreenPipeline(ctx.device, shaderModule, layout_, format_);

    WGPUBufferDescriptor bufDesc = {};
    bufDesc.size = 16;
    bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    uniformBuffer_ = wgpuDeviceCreateBuffer(ctx.device, &bufDesc);

    sampler_ = createLinearSampler(ctx.device);

    wgpuShaderModuleRelease(shaderModule);
    return pipeline_ != nullptr;
}

void ChromaticAberrationEffect::process(WGPUTextureView input, WGPUTextureView output,
                                        WGPUCommandEncoder encoder, const PostProcessContext& ctx) {
    struct Uniforms {
        float amount;
        float angle;
        float padding[2];
    } uniforms = {amount, angle, {0.0f, 0.0f}};
    wgpuQueueWriteBuffer(ctx.queue, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

    WGPUBindGroupEntry entries[3] = {};
    entries[0].binding = 0;
    entries[0].buffer = uniformBuffer_;
    entries[0].size = sizeof(uniforms);
    entries[1].binding = 1;
    entries[1].textureView = input;
    entries[2].binding = 2;
    entries[2].sampler = sampler_;

    WGPUBindGroupDescriptor bgDesc = {};
    bgDesc.layout = layout_;
    bgDesc.entryCount = 3;
    bgDesc.entries = entries;
    WGPUBindGroup bindGroup = wgpuDeviceCreateBindGroup(ctx.device, &bgDesc);

    WGPURenderPassColorAttachment colorAttachment = {};
    colorAttachment.view = output;
    colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    colorAttachment.loadOp = WGPULoadOp_Clear;
    colorAttachment.storeOp = WGPUStoreOp_Store;
    colorAttachment.clearValue = {0.0, 0.0, 0.0, 1.0};

    WGPURenderPassDescriptor passDesc = {};
    passDesc.colorAttachmentCount = 1;
    passDesc.colorAttachments = &colorAttachment;

    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);
    wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup, 0, nullptr);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
    wgpuBindGroupRelease(bindGroup);
}

void ChromaticAberrationEffect::setFloat(const std::string& name, float value) {
    if (name == "amount") amount = value;
    else if (name == "angle") angle = value;
}

// ─────────────────────────────────────────────────────────────────────────────
// ColorGradeEffect Implementation
// ─────────────────────────────────────────────────────────────────────────────

ColorGradeEffect::ColorGradeEffect() = default;

ColorGradeEffect::~ColorGradeEffect() {
    releaseResources();
}

void ColorGradeEffect::releaseResources() {
    if (pipeline_) { wgpuRenderPipelineRelease(pipeline_); pipeline_ = nullptr; }
    if (layout_) { wgpuBindGroupLayoutRelease(layout_); layout_ = nullptr; }
    if (uniformBuffer_) { wgpuBufferRelease(uniformBuffer_); uniformBuffer_ = nullptr; }
    if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
}

bool ColorGradeEffect::initialize(const PostProcessContext& ctx) {
    releaseResources();
    format_ = ctx.format;

    WGPUShaderModule shaderModule = createShaderModule(ctx.device, kColorGradeShader);
    if (!shaderModule) return false;

    layout_ = createStandardLayout(ctx.device);
    pipeline_ = createFullscreenPipeline(ctx.device, shaderModule, layout_, format_);

    WGPUBufferDescriptor bufDesc = {};
    bufDesc.size = 32;  // 8 floats with padding
    bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    uniformBuffer_ = wgpuDeviceCreateBuffer(ctx.device, &bufDesc);

    sampler_ = createLinearSampler(ctx.device);

    wgpuShaderModuleRelease(shaderModule);
    return pipeline_ != nullptr;
}

void ColorGradeEffect::process(WGPUTextureView input, WGPUTextureView output,
                               WGPUCommandEncoder encoder, const PostProcessContext& ctx) {
    struct Uniforms {
        float saturation;
        float contrast;
        float brightness;
        float gamma;
        float temperature;
        float padding[3];
    } uniforms = {saturation, contrast, brightness, gamma, temperature, {0.0f, 0.0f, 0.0f}};
    wgpuQueueWriteBuffer(ctx.queue, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

    WGPUBindGroupEntry entries[3] = {};
    entries[0].binding = 0;
    entries[0].buffer = uniformBuffer_;
    entries[0].size = sizeof(uniforms);
    entries[1].binding = 1;
    entries[1].textureView = input;
    entries[2].binding = 2;
    entries[2].sampler = sampler_;

    WGPUBindGroupDescriptor bgDesc = {};
    bgDesc.layout = layout_;
    bgDesc.entryCount = 3;
    bgDesc.entries = entries;
    WGPUBindGroup bindGroup = wgpuDeviceCreateBindGroup(ctx.device, &bgDesc);

    WGPURenderPassColorAttachment colorAttachment = {};
    colorAttachment.view = output;
    colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    colorAttachment.loadOp = WGPULoadOp_Clear;
    colorAttachment.storeOp = WGPUStoreOp_Store;
    colorAttachment.clearValue = {0.0, 0.0, 0.0, 1.0};

    WGPURenderPassDescriptor passDesc = {};
    passDesc.colorAttachmentCount = 1;
    passDesc.colorAttachments = &colorAttachment;

    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);
    wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup, 0, nullptr);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
    wgpuBindGroupRelease(bindGroup);
}

void ColorGradeEffect::setFloat(const std::string& name, float value) {
    if (name == "saturation") saturation = value;
    else if (name == "contrast") contrast = value;
    else if (name == "brightness") brightness = value;
    else if (name == "gamma") gamma = value;
    else if (name == "temperature") temperature = value;
}

// ─────────────────────────────────────────────────────────────────────────────
// CRTEffect Implementation
// ─────────────────────────────────────────────────────────────────────────────

CRTEffect::CRTEffect() = default;

CRTEffect::~CRTEffect() {
    releaseResources();
}

void CRTEffect::releaseResources() {
    if (pipeline_) { wgpuRenderPipelineRelease(pipeline_); pipeline_ = nullptr; }
    if (layout_) { wgpuBindGroupLayoutRelease(layout_); layout_ = nullptr; }
    if (uniformBuffer_) { wgpuBufferRelease(uniformBuffer_); uniformBuffer_ = nullptr; }
    if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
}

bool CRTEffect::initialize(const PostProcessContext& ctx) {
    releaseResources();
    format_ = ctx.format;

    WGPUShaderModule shaderModule = createShaderModule(ctx.device, kCRTShader);
    if (!shaderModule) return false;

    layout_ = createStandardLayout(ctx.device);
    pipeline_ = createFullscreenPipeline(ctx.device, shaderModule, layout_, format_);

    WGPUBufferDescriptor bufDesc = {};
    bufDesc.size = 48;  // 12 floats
    bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    uniformBuffer_ = wgpuDeviceCreateBuffer(ctx.device, &bufDesc);

    sampler_ = createLinearSampler(ctx.device);

    wgpuShaderModuleRelease(shaderModule);
    return pipeline_ != nullptr;
}

void CRTEffect::process(WGPUTextureView input, WGPUTextureView output,
                        WGPUCommandEncoder encoder, const PostProcessContext& ctx) {
    struct Uniforms {
        float resolutionX, resolutionY;
        float time;
        float scanlineIntensity;
        float curvature;
        float chromaticAberration;
        float vignetteIntensity;
        float flickerIntensity;
        float noiseIntensity;
        float padding;
    } uniforms = {
        static_cast<float>(ctx.width), static_cast<float>(ctx.height),
        ctx.time,
        scanlineIntensity, curvature, chromaticAberration,
        vignetteIntensity, flickerIntensity, noiseIntensity,
        0.0f
    };
    wgpuQueueWriteBuffer(ctx.queue, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

    WGPUBindGroupEntry entries[3] = {};
    entries[0].binding = 0;
    entries[0].buffer = uniformBuffer_;
    entries[0].size = sizeof(uniforms);
    entries[1].binding = 1;
    entries[1].textureView = input;
    entries[2].binding = 2;
    entries[2].sampler = sampler_;

    WGPUBindGroupDescriptor bgDesc = {};
    bgDesc.layout = layout_;
    bgDesc.entryCount = 3;
    bgDesc.entries = entries;
    WGPUBindGroup bindGroup = wgpuDeviceCreateBindGroup(ctx.device, &bgDesc);

    WGPURenderPassColorAttachment colorAttachment = {};
    colorAttachment.view = output;
    colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    colorAttachment.loadOp = WGPULoadOp_Clear;
    colorAttachment.storeOp = WGPUStoreOp_Store;
    colorAttachment.clearValue = {0.0, 0.0, 0.0, 1.0};

    WGPURenderPassDescriptor passDesc = {};
    passDesc.colorAttachmentCount = 1;
    passDesc.colorAttachments = &colorAttachment;

    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);
    wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup, 0, nullptr);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
    wgpuBindGroupRelease(bindGroup);
}

void CRTEffect::setFloat(const std::string& name, float value) {
    if (name == "scanlineIntensity" || name == "scanlines") scanlineIntensity = value;
    else if (name == "curvature") curvature = value;
    else if (name == "chromaticAberration" || name == "chromatic") chromaticAberration = value;
    else if (name == "vignetteIntensity" || name == "vignette") vignetteIntensity = value;
    else if (name == "flickerIntensity" || name == "flicker") flickerIntensity = value;
    else if (name == "noiseIntensity" || name == "noise") noiseIntensity = value;
}

// ─────────────────────────────────────────────────────────────────────────────
// FilmGrainEffect Implementation
// ─────────────────────────────────────────────────────────────────────────────

FilmGrainEffect::FilmGrainEffect() = default;

FilmGrainEffect::~FilmGrainEffect() {
    releaseResources();
}

void FilmGrainEffect::releaseResources() {
    if (pipeline_) { wgpuRenderPipelineRelease(pipeline_); pipeline_ = nullptr; }
    if (layout_) { wgpuBindGroupLayoutRelease(layout_); layout_ = nullptr; }
    if (uniformBuffer_) { wgpuBufferRelease(uniformBuffer_); uniformBuffer_ = nullptr; }
    if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
}

bool FilmGrainEffect::initialize(const PostProcessContext& ctx) {
    releaseResources();
    format_ = ctx.format;

    WGPUShaderModule shaderModule = createShaderModule(ctx.device, kFilmGrainShader);
    if (!shaderModule) return false;

    layout_ = createStandardLayout(ctx.device);
    pipeline_ = createFullscreenPipeline(ctx.device, shaderModule, layout_, format_);

    WGPUBufferDescriptor bufDesc = {};
    bufDesc.size = 16;
    bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    uniformBuffer_ = wgpuDeviceCreateBuffer(ctx.device, &bufDesc);

    sampler_ = createLinearSampler(ctx.device);

    wgpuShaderModuleRelease(shaderModule);
    return pipeline_ != nullptr;
}

void FilmGrainEffect::process(WGPUTextureView input, WGPUTextureView output,
                              WGPUCommandEncoder encoder, const PostProcessContext& ctx) {
    struct Uniforms {
        float time;
        float intensity;
        float speed;
        uint32_t colored;
    } uniforms = {ctx.time, intensity, speed, colored ? 1u : 0u};
    wgpuQueueWriteBuffer(ctx.queue, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

    WGPUBindGroupEntry entries[3] = {};
    entries[0].binding = 0;
    entries[0].buffer = uniformBuffer_;
    entries[0].size = sizeof(uniforms);
    entries[1].binding = 1;
    entries[1].textureView = input;
    entries[2].binding = 2;
    entries[2].sampler = sampler_;

    WGPUBindGroupDescriptor bgDesc = {};
    bgDesc.layout = layout_;
    bgDesc.entryCount = 3;
    bgDesc.entries = entries;
    WGPUBindGroup bindGroup = wgpuDeviceCreateBindGroup(ctx.device, &bgDesc);

    WGPURenderPassColorAttachment colorAttachment = {};
    colorAttachment.view = output;
    colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    colorAttachment.loadOp = WGPULoadOp_Clear;
    colorAttachment.storeOp = WGPUStoreOp_Store;
    colorAttachment.clearValue = {0.0, 0.0, 0.0, 1.0};

    WGPURenderPassDescriptor passDesc = {};
    passDesc.colorAttachmentCount = 1;
    passDesc.colorAttachments = &colorAttachment;

    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);
    wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup, 0, nullptr);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
    wgpuBindGroupRelease(bindGroup);
}

void FilmGrainEffect::setFloat(const std::string& name, float value) {
    if (name == "intensity") intensity = value;
    else if (name == "speed") speed = value;
    else if (name == "colored") colored = (value > 0.5f);
}

// ─────────────────────────────────────────────────────────────────────────────
// BloomPostEffect Implementation (simplified single-pass)
// ─────────────────────────────────────────────────────────────────────────────

BloomPostEffect::BloomPostEffect() = default;

BloomPostEffect::~BloomPostEffect() {
    releaseResources();
}

void BloomPostEffect::releaseResources() {
    // Pipelines
    if (thresholdPipeline_) { wgpuRenderPipelineRelease(thresholdPipeline_); thresholdPipeline_ = nullptr; }
    if (thresholdLayout_) { wgpuBindGroupLayoutRelease(thresholdLayout_); thresholdLayout_ = nullptr; }
    if (blurPipeline_) { wgpuRenderPipelineRelease(blurPipeline_); blurPipeline_ = nullptr; }
    if (blurLayout_) { wgpuBindGroupLayoutRelease(blurLayout_); blurLayout_ = nullptr; }
    if (compositePipeline_) { wgpuRenderPipelineRelease(compositePipeline_); compositePipeline_ = nullptr; }
    if (compositeLayout_) { wgpuBindGroupLayoutRelease(compositeLayout_); compositeLayout_ = nullptr; }

    // Textures
    if (thresholdView_) { wgpuTextureViewRelease(thresholdView_); thresholdView_ = nullptr; }
    if (thresholdTexture_) { wgpuTextureRelease(thresholdTexture_); thresholdTexture_ = nullptr; }
    if (blurViewA_) { wgpuTextureViewRelease(blurViewA_); blurViewA_ = nullptr; }
    if (blurTextureA_) { wgpuTextureRelease(blurTextureA_); blurTextureA_ = nullptr; }
    if (blurViewB_) { wgpuTextureViewRelease(blurViewB_); blurViewB_ = nullptr; }
    if (blurTextureB_) { wgpuTextureRelease(blurTextureB_); blurTextureB_ = nullptr; }

    if (uniformBuffer_) { wgpuBufferRelease(uniformBuffer_); uniformBuffer_ = nullptr; }
    if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
}

bool BloomPostEffect::initialize(const PostProcessContext& ctx) {
    releaseResources();
    format_ = ctx.format;
    width_ = ctx.width;
    height_ = ctx.height;

    // Create textures at half resolution for blur
    WGPUTextureDescriptor texDesc = {};
    texDesc.size = {static_cast<uint32_t>(width_ / 2), static_cast<uint32_t>(height_ / 2), 1};
    texDesc.format = format_;
    texDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    texDesc.dimension = WGPUTextureDimension_2D;
    texDesc.mipLevelCount = 1;
    texDesc.sampleCount = 1;

    WGPUTextureViewDescriptor viewDesc = {};
    viewDesc.format = format_;
    viewDesc.dimension = WGPUTextureViewDimension_2D;
    viewDesc.mipLevelCount = 1;
    viewDesc.arrayLayerCount = 1;

    thresholdTexture_ = wgpuDeviceCreateTexture(ctx.device, &texDesc);
    if (!thresholdTexture_) return false;
    thresholdView_ = wgpuTextureCreateView(thresholdTexture_, &viewDesc);

    blurTextureA_ = wgpuDeviceCreateTexture(ctx.device, &texDesc);
    if (!blurTextureA_) return false;
    blurViewA_ = wgpuTextureCreateView(blurTextureA_, &viewDesc);

    blurTextureB_ = wgpuDeviceCreateTexture(ctx.device, &texDesc);
    if (!blurTextureB_) return false;
    blurViewB_ = wgpuTextureCreateView(blurTextureB_, &viewDesc);

    // Create uniform buffer
    WGPUBufferDescriptor bufDesc = {};
    bufDesc.size = 16;
    bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    uniformBuffer_ = wgpuDeviceCreateBuffer(ctx.device, &bufDesc);

    // Create sampler
    sampler_ = createLinearSampler(ctx.device);

    // Create threshold pipeline
    WGPUShaderModule thresholdShader = createShaderModule(ctx.device, kBloomThresholdShader);
    if (!thresholdShader) return false;
    thresholdLayout_ = createStandardLayout(ctx.device);
    thresholdPipeline_ = createFullscreenPipeline(ctx.device, thresholdShader, thresholdLayout_, format_);
    wgpuShaderModuleRelease(thresholdShader);

    // Create blur pipeline
    WGPUShaderModule blurShader = createShaderModule(ctx.device, kBloomBlurShader);
    if (!blurShader) return false;
    blurLayout_ = createStandardLayout(ctx.device);
    blurPipeline_ = createFullscreenPipeline(ctx.device, blurShader, blurLayout_, format_);
    wgpuShaderModuleRelease(blurShader);

    // Create composite pipeline with special layout (scene + bloom + sampler)
    WGPUShaderModule compositeShader = createShaderModule(ctx.device, kBloomCompositeShader);
    if (!compositeShader) return false;

    WGPUBindGroupLayoutEntry compositeEntries[4] = {};
    compositeEntries[0].binding = 0;
    compositeEntries[0].visibility = WGPUShaderStage_Fragment;
    compositeEntries[0].buffer.type = WGPUBufferBindingType_Uniform;
    compositeEntries[1].binding = 1;
    compositeEntries[1].visibility = WGPUShaderStage_Fragment;
    compositeEntries[1].texture.sampleType = WGPUTextureSampleType_Float;
    compositeEntries[1].texture.viewDimension = WGPUTextureViewDimension_2D;
    compositeEntries[2].binding = 2;
    compositeEntries[2].visibility = WGPUShaderStage_Fragment;
    compositeEntries[2].texture.sampleType = WGPUTextureSampleType_Float;
    compositeEntries[2].texture.viewDimension = WGPUTextureViewDimension_2D;
    compositeEntries[3].binding = 3;
    compositeEntries[3].visibility = WGPUShaderStage_Fragment;
    compositeEntries[3].sampler.type = WGPUSamplerBindingType_Filtering;

    WGPUBindGroupLayoutDescriptor compositeLayoutDesc = {};
    compositeLayoutDesc.entryCount = 4;
    compositeLayoutDesc.entries = compositeEntries;
    compositeLayout_ = wgpuDeviceCreateBindGroupLayout(ctx.device, &compositeLayoutDesc);

    compositePipeline_ = createFullscreenPipeline(ctx.device, compositeShader, compositeLayout_, format_);
    wgpuShaderModuleRelease(compositeShader);

    return thresholdPipeline_ && blurPipeline_ && compositePipeline_;
}

void BloomPostEffect::process(WGPUTextureView input, WGPUTextureView output,
                              WGPUCommandEncoder /*encoder*/, const PostProcessContext& ctx) {
    // Use separate command encoders for internal passes (like the working BloomEffect)
    // This ensures proper GPU synchronization between passes

    // 1. Threshold pass - extract bright pixels
    {
        struct Uniforms { float threshold; float padding[3]; } uniforms = {threshold, {0, 0, 0}};
        wgpuQueueWriteBuffer(ctx.queue, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        WGPUBindGroupEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].buffer = uniformBuffer_;
        entries[0].size = sizeof(uniforms);
        entries[1].binding = 1;
        entries[1].textureView = input;
        entries[2].binding = 2;
        entries[2].sampler = sampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = thresholdLayout_;
        bgDesc.entryCount = 3;
        bgDesc.entries = entries;
        WGPUBindGroup bindGroup = wgpuDeviceCreateBindGroup(ctx.device, &bgDesc);

        WGPUCommandEncoder thresholdEncoder = wgpuDeviceCreateCommandEncoder(ctx.device, nullptr);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = thresholdView_;
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {0.0f, 0.0f, 0.0f, 1.0f};

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 1;
        passDesc.colorAttachments = &colorAttachment;

        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(thresholdEncoder, &passDesc);
        wgpuRenderPassEncoderSetPipeline(pass, thresholdPipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup, 0, nullptr);
        wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(thresholdEncoder, nullptr);
        wgpuQueueSubmit(ctx.queue, 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(thresholdEncoder);
        wgpuBindGroupRelease(bindGroup);
    }

    // 2. Blur passes (ping-pong between A and B)
    float pixelSize = 2.0f / static_cast<float>(width_ / 2);
    WGPUTextureView blurInput = thresholdView_;
    WGPUTextureView blurOutputs[2] = {blurViewA_, blurViewB_};

    for (int i = 0; i < blurPasses * 2; i++) {
        bool horizontal = (i % 2 == 0);
        struct Uniforms { float dirX, dirY, padding[2]; } uniforms = {
            horizontal ? pixelSize : 0.0f,
            horizontal ? 0.0f : pixelSize,
            {0, 0}
        };
        wgpuQueueWriteBuffer(ctx.queue, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        WGPUBindGroupEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].buffer = uniformBuffer_;
        entries[0].size = sizeof(uniforms);
        entries[1].binding = 1;
        entries[1].textureView = blurInput;
        entries[2].binding = 2;
        entries[2].sampler = sampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = blurLayout_;
        bgDesc.entryCount = 3;
        bgDesc.entries = entries;
        WGPUBindGroup bindGroup = wgpuDeviceCreateBindGroup(ctx.device, &bgDesc);

        WGPUTextureView blurOutput = blurOutputs[i % 2];

        WGPUCommandEncoder blurEncoder = wgpuDeviceCreateCommandEncoder(ctx.device, nullptr);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = blurOutput;
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {0.0f, 0.0f, 0.0f, 1.0f};

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 1;
        passDesc.colorAttachments = &colorAttachment;

        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(blurEncoder, &passDesc);
        wgpuRenderPassEncoderSetPipeline(pass, blurPipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup, 0, nullptr);
        wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(blurEncoder, nullptr);
        wgpuQueueSubmit(ctx.queue, 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(blurEncoder);
        wgpuBindGroupRelease(bindGroup);

        blurInput = blurOutput;
    }

    // 3. Composite pass - combine scene with blurred bloom
    {
        struct Uniforms { float intensity; float padding[3]; } uniforms = {intensity, {0, 0, 0}};
        wgpuQueueWriteBuffer(ctx.queue, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        WGPUBindGroupEntry entries[4] = {};
        entries[0].binding = 0;
        entries[0].buffer = uniformBuffer_;
        entries[0].size = sizeof(uniforms);
        entries[1].binding = 1;
        entries[1].textureView = input;  // Original scene
        entries[2].binding = 2;
        entries[2].textureView = blurInput;  // Final blurred bloom texture
        entries[3].binding = 3;
        entries[3].sampler = sampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = compositeLayout_;
        bgDesc.entryCount = 4;
        bgDesc.entries = entries;
        WGPUBindGroup bindGroup = wgpuDeviceCreateBindGroup(ctx.device, &bgDesc);

        WGPUCommandEncoder compositeEncoder = wgpuDeviceCreateCommandEncoder(ctx.device, nullptr);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = output;
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {0.0f, 0.0f, 0.0f, 1.0f};

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 1;
        passDesc.colorAttachments = &colorAttachment;

        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(compositeEncoder, &passDesc);
        wgpuRenderPassEncoderSetPipeline(pass, compositePipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup, 0, nullptr);
        wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(compositeEncoder, nullptr);
        wgpuQueueSubmit(ctx.queue, 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(compositeEncoder);
        wgpuBindGroupRelease(bindGroup);
    }
}

void BloomPostEffect::setFloat(const std::string& name, float value) {
    if (name == "threshold") threshold = value;
    else if (name == "intensity") intensity = value;
    else if (name == "blurPasses") setInt(name, static_cast<int>(std::lround(std::clamp(value, 1.0f, 10.0f))));
}

void BloomPostEffect::setInt(const std::string& name, int value) {
    if (name == "blurPasses") blurPasses = std::max(1, std::min(value, 10));
}

// ─────────────────────────────────────────────────────────────────────────────
// Factory function
// ─────────────────────────────────────────────────────────────────────────────

std::unique_ptr<PostProcessEffect> createEffect(const std::string& name) {
    if (name == "vignette") return std::make_unique<VignetteEffect>();
    if (name == "pixelate") return std::make_unique<PixelateEffect>();
    if (name == "chromatic") return std::make_unique<ChromaticAberrationEffect>();
    if (name == "colorgrade") return std::make_unique<ColorGradeEffect>();
    if (name == "crt") return std::make_unique<CRTEffect>();
    if (name == "filmgrain") return std::make_unique<FilmGrainEffect>();
    if (name == "bloom") return std::make_unique<BloomPostEffect>();
    return nullptr;
}

} // namespace mgfx
