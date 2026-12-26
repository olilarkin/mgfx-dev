#include "mgfx_gaussian_splat_internal.h"
#include "mgfx_gaussian_splat_sort.h"

#include <algorithm>
#include <bit>
#include <optional>

namespace mgfx {
namespace {

using Vec3 = std::array<float, 3>;
using Vec4 = std::array<float, 4>;

struct Instance {
    Vec3 center;
    float opacity;
    Vec3 scale;
    uint32_t rgb;
    Vec4 rotation;
};
static_assert(sizeof(Instance) == 48);

struct Uniforms {
    std::array<float, 16> matrix;
    float width, height, scale, opacity;
};
static_assert(sizeof(Uniforms) == 80);

constexpr char shader[] = R"wgsl(
struct Camera {
    m: mat4x4f,
    size: vec2f,
    scale: f32,
    opacity: f32,
}
struct Splat {
    center: vec3f,
    opacity: f32,
    scale: vec3f,
    rgb: u32,
    q: vec4f,
}
@group(0) @binding(0) var<uniform> camera: Camera;
@group(0) @binding(1) var<storage, read> splats: array<Splat>;
@group(0) @binding(2) var<storage, read> order: array<u32>;

struct Vertex {
    @builtin(position) clip: vec4f,
    @location(0) uv: vec2f,
    @location(1) color: vec4f,
}
const cutoff = 1.0 / 255.0;

// Transform a projection gradient into the principal frame of the Gaussian.
fn local(s: Splat, g: vec3f) -> vec3f {
    let v = s.q.yzw;
    let t = 2.0 * cross(v, g);
    return (g - s.q.x * t + cross(v, t)) * s.scale * camera.scale;
}

@vertex fn vs(@builtin(instance_index) i: u32, @builtin(vertex_index) j: u32) -> Vertex {
    let s = splats[order[i]];
    let p = camera.m * vec4f(s.center, 1);
    let hidden = Vertex(vec4f(0, 0, -1, 1), vec2f(0), vec4f(0));
    if (p.w <= 0 || p.z < 0 || p.z > p.w || s.opacity * camera.opacity < cutoff) {
        return hidden;
    }

    // Differentiate the perspective divide. This also handles orthographic
    // projections and nonuniform transforms without a separate camera path.
    let rows = transpose(camera.m);
    let center = p.xy / p.w;
    let pixels = 0.5 * camera.size / p.w;
    let x = local(s, (rows[0].xyz - center.x * rows[3].xyz) * pixels.x);
    let y = local(s, (rows[1].xyz - center.y * rows[3].xyz) * pixels.y);

    // Covariance of the projected footprint. Compute the determinant via
    // the cross product to avoid cancellation for nearly edge-on splats.
    let variance = 0.3;
    let a = dot(x, x) + variance;
    let b = dot(x, y);
    let d = dot(y, y) + variance;
    let area = cross(x, y);
    let raw = dot(area, area);
    let det = raw + variance * (a + d - variance);
    let alpha = s.opacity * camera.opacity * sqrt(raw / det);
    if (!(alpha > cutoff)) { return hidden; }

    let delta = 0.5 * (a - d);
    let r = length(vec2f(delta, b));
    let major = 0.5 * (a + d) + r;
    var axis = vec2f(1, 0);
    if (r > 0) {
        axis = normalize(select(vec2f(b, r - delta), vec2f(r + delta, b), delta >= 0));
    }
    let basis = mat2x2f(axis, vec2f(-axis.y, axis.x));
    let sigma = sqrt(vec2f(major, det / major));
    let support = min(3.5, sqrt(2.0 * log(alpha / cutoff)));
    let corner = vec2f(f32(j & 1u), f32(j >> 1u)) * 2.0 - 1.0;
    // Bound the quad for very close splats. Keep UVs in standard deviations.
    let extent = min(vec2f(support), vec2f(length(camera.size)) / sigma);
    let uv = corner * extent;
    let offset = basis * (uv * sigma);
    let color = vec4f(unpack4x8unorm(s.rgb).rgb, alpha);
    return Vertex(vec4f(center + 2.0 * offset / camera.size, p.z / p.w, 1), uv, color);
}

@fragment fn fs(v: Vertex) -> @location(0) vec4f {
    let alpha = v.color.a * exp(-0.5 * dot(v.uv, v.uv));
    if (alpha < cutoff) { discard; }
    return vec4f(v.color.rgb * alpha, alpha);
}
)wgsl";

WGPURenderPipeline makePipeline(WGPUDevice device, WGPUTextureFormat format) {
    WGPUShaderSourceWGSL source{};
    source.chain.sType = WGPUSType_ShaderSourceWGSL;
    source.code = {shader, sizeof(shader) - 1};
    WGPUShaderModuleDescriptor desc{};
    desc.nextInChain = &source.chain;
    auto module = wgpuDeviceCreateShaderModule(device, &desc);
    if (!module) return nullptr;

    WGPUBlendState blend{};
    blend.color.operation = WGPUBlendOperation_Add;
    blend.color.srcFactor = WGPUBlendFactor_One;
    blend.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    blend.alpha = blend.color;
    WGPUColorTargetState target{};
    target.format = format;
    target.writeMask = WGPUColorWriteMask_All;
    target.blend = &blend;
    WGPUFragmentState fragment{};
    fragment.module = module;
    fragment.entryPoint = {"fs", 2};
    fragment.targetCount = 1;
    fragment.targets = &target;
    WGPURenderPipelineDescriptor pipeline{};
    pipeline.label = {"MGFX Gaussian splats", WGPU_STRLEN};
    pipeline.vertex.module = module;
    pipeline.vertex.entryPoint = {"vs", 2};
    pipeline.primitive.topology = WGPUPrimitiveTopology_TriangleStrip;
    pipeline.primitive.frontFace = WGPUFrontFace_CCW;
    pipeline.primitive.cullMode = WGPUCullMode_None;
    pipeline.multisample.count = 1;
    pipeline.multisample.mask = ~0u;
    pipeline.fragment = &fragment;
    auto result = wgpuDeviceCreateRenderPipeline(device, &pipeline);
    wgpuShaderModuleRelease(module);
    return result;
}

} // namespace

struct GaussianSplatRenderer::Impl {
    WGPUQueue queue = nullptr;
    WGPURenderPipeline pipeline = nullptr;
    WGPUBindGroup group = nullptr;
    std::array<WGPUBuffer, 3> buffers{};
    uint32_t count = 0;
    std::unique_ptr<detail::SplatGpuSort> gpu;
    std::vector<Vec3> centers;
    std::vector<uint32_t> keys, order, scratch;
    std::optional<Vec3> lastDirection;

    ~Impl() {
        if (group) wgpuBindGroupRelease(group);
        for (auto buffer : buffers) if (buffer) wgpuBufferRelease(buffer);
        if (pipeline) wgpuRenderPipelineRelease(pipeline);
        if (queue) wgpuQueueRelease(queue);
    }

    // Sort far to near. Translation adds the same constant to every clip Z.
    // The sign transform orders IEEE floats (including negative world depths)
    // as unsigned keys. Stable passes preserve source order for ties.
    void sortCPU(Vec3 direction) {
        for (uint32_t i = 0; i < centers.size(); ++i) {
            const auto& c = centers[i];
            float z = direction[0] * c[0] + direction[1] * c[1] + direction[2] * c[2];
            uint32_t bits = std::bit_cast<uint32_t>(z);
            if ((bits & 0x7fffffffu) == 0) bits = 0;  // +0 and -0 tie
            keys[i] = bits & 0x80000000u ? bits : bits ^ 0x7fffffffu;
            order[i] = i;
        }
        for (int shift = 0; shift < 32; shift += 8) {
            auto bucket = [shift](uint32_t key) { return (key >> shift) & 255; };
            std::array<uint32_t, 256> offsets{};
            for (auto key : keys) ++offsets[bucket(key)];
            uint32_t start = 0;
            for (auto& offset : offsets) {
                uint32_t count = offset;
                offset = start;
                start += count;
            }
            for (auto i : order) scratch[offsets[bucket(keys[i])]++] = i;
            order.swap(scratch);
        }
        wgpuQueueWriteBuffer(queue, buffers[2], 0, order.data(), order.size() * sizeof(uint32_t));
    }
};

GaussianSplatRenderer::GaussianSplatRenderer() : impl_(std::make_unique<Impl>()) {}
GaussianSplatRenderer::~GaussianSplatRenderer() = default;

std::unique_ptr<GaussianSplatRenderer> GaussianSplatRenderer::Create(
    WGPUDevice device, WGPUTextureFormat format, std::span<const GaussianSplat> model,
    std::string& error, GaussianSplatSort sort) {
    WGPULimits limits{};
    if (!device || format == WGPUTextureFormat_Undefined ||
        wgpuDeviceGetLimits(device, &limits) != WGPUStatus_Success) {
        error = "Expected a WebGPU device and color format";
        return nullptr;
    }
    if (model.empty() || model.size() > limits.maxStorageBufferBindingSize / sizeof(Instance) ||
        model.size() > limits.maxBufferSize / sizeof(Instance) || model.size() > UINT32_MAX) {
        error = "Empty cloud or splat data exceeds the device storage buffer limit";
        return nullptr;
    }
    auto renderer = std::unique_ptr<GaussianSplatRenderer>(new GaussianSplatRenderer);
    auto& state = *renderer->impl_;
    std::vector<Instance> instances;
    instances.reserve(model.size());
    state.count = static_cast<uint32_t>(model.size());
    for (const auto& s : model) {
        if (!detail::validSplat(s)) {
            error = "Invalid Gaussian position, scale, quaternion or color";
            return nullptr;
        }
        auto q = s.rotation;
        float len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        for (float& v : q) v /= len;
        uint32_t rgb = 0;
        for (int i = 0; i < 3; ++i) rgb |= uint32_t(s.color[i] * 255 + 0.5f) << (8 * i);
        instances.push_back({s.center, s.color[3], s.scale, rgb, q});
    }

    error = "Failed to create Gaussian splat GPU resources";
    state.queue = wgpuDeviceGetQueue(device);
    state.pipeline = makePipeline(device, format);
    if (!state.queue || !state.pipeline) return nullptr;
    const size_t sizes[] = {sizeof(Uniforms), model.size() * sizeof(Instance),
                            model.size() * sizeof(uint32_t)};
    WGPUBindGroupEntry entries[3]{};
    for (uint32_t i = 0; i < 3; ++i) {
        WGPUBufferDescriptor buffer{};
        buffer.size = sizes[i];
        buffer.usage = WGPUBufferUsage_CopyDst |
                       (i == 0 ? WGPUBufferUsage_Uniform : WGPUBufferUsage_Storage);
        if (i == 2) buffer.usage |= WGPUBufferUsage_CopySrc;
        state.buffers[i] = wgpuDeviceCreateBuffer(device, &buffer);
        if (!state.buffers[i]) return nullptr;
        entries[i].binding = i;
        entries[i].buffer = state.buffers[i];
        entries[i].size = sizes[i];
    }
    wgpuQueueWriteBuffer(state.queue, state.buffers[1], 0, instances.data(), sizes[1]);
    WGPUBindGroupDescriptor group{};
    group.layout = wgpuRenderPipelineGetBindGroupLayout(state.pipeline, 0);
    if (!group.layout) return nullptr;
    group.entryCount = 3;
    group.entries = entries;
    state.group = wgpuDeviceCreateBindGroup(device, &group);
    wgpuBindGroupLayoutRelease(group.layout);
    if (!state.group) return nullptr;
    // Avoid dispatch overhead on small clouds. A forced GPU request must
    // either use compute or fail, so comparisons cannot silently time CPU twice.
    if (sort == GaussianSplatSort::GPU ||
        (sort == GaussianSplatSort::Auto && state.count >= 65536)) {
        auto gpu = std::make_unique<detail::SplatGpuSort>();
        if (gpu->init(device, state.queue, state.buffers[1], state.buffers[2], state.count, limits)) {
            state.gpu = std::move(gpu);
        } else if (sort == GaussianSplatSort::GPU) {
            error = "Cannot initialize Gaussian splat GPU radix sort on this device";
            return nullptr;
        }
    }
    if (!state.gpu) {
        state.centers.reserve(model.size());
        for (const auto& s : model) state.centers.push_back(s.center);
        state.keys.resize(model.size());
        state.order.resize(model.size());
        state.scratch.resize(model.size());
    }
    error.clear();
    return renderer;
}

GaussianSplatSort GaussianSplatRenderer::sortMode() const {
    return impl_->gpu ? GaussianSplatSort::GPU : GaussianSplatSort::CPU;
}

WGPUBuffer GaussianSplatRenderer::sort(const std::array<float, 3>& direction) {
    if (impl_->lastDirection != direction) {
        for (float v : direction) if (!std::isfinite(v)) return nullptr;
        if (impl_->gpu) {
            if (!impl_->gpu->submit(impl_->queue, direction)) return nullptr;
        } else {
            impl_->sortCPU(direction);
        }
        impl_->lastDirection = direction;
    }
    return impl_->buffers[2];
}

bool GaussianSplatRenderer::draw(WGPURenderPassEncoder pass, std::span<const float, 16> m,
                                 float width, float height, float scale, float opacity) {
    if (!pass || !(width > 0 && height > 0 && scale >= 0 && opacity >= 0 && opacity <= 1) ||
        !std::isfinite(width) || !std::isfinite(height) || !std::isfinite(scale)) return false;
    for (float v : m) if (!std::isfinite(v)) return false;
    if (!scale || !opacity) return true;
    if (!sort({m[2], m[6], m[10]})) return false;
    Uniforms uniforms{{}, width, height, scale, opacity};
    std::copy(m.begin(), m.end(), uniforms.matrix.begin());
    wgpuQueueWriteBuffer(impl_->queue, impl_->buffers[0], 0, &uniforms, sizeof(uniforms));
    wgpuRenderPassEncoderSetPipeline(pass, impl_->pipeline);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, impl_->group, 0, nullptr);
    wgpuRenderPassEncoderDraw(pass, 4, impl_->count, 0, 0);
    return true;
}

} // namespace mgfx
