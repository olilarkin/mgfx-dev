#include "honey_demo.h"

#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

namespace {

constexpr WGPUExtent3D Size{112, 64, 88};
constexpr uint32_t Nodes = Size.width * Size.height * Size.depthOrArrayLayers;
constexpr uint32_t Particles = 65536;
constexpr uint32_t StepsPerSecond = 120;
constexpr double Tick = 1.0 / StepsPerSecond;

WGPUStringView sv(const char* s) {
    return {s, std::strlen(s)};
}

WGPUBindGroupEntry bufferEntry(uint32_t slot, WGPUBuffer buffer) {
    WGPUBindGroupEntry entry{};
    entry.binding = slot;
    entry.buffer = buffer;
    entry.size = WGPU_WHOLE_SIZE;
    return entry;
}

WGPUBindGroup makeGroup(WGPUDevice device, WGPUBindGroupLayout layout,
                        std::initializer_list<WGPUBindGroupEntry> entries) {
    WGPUBindGroupDescriptor desc{};
    desc.layout = layout;
    desc.entryCount = entries.size();
    desc.entries = entries.begin();
    auto group = wgpuDeviceCreateBindGroup(device, &desc);
    wgpuBindGroupLayoutRelease(layout);
    return group;
}

}  // namespace

HoneyDemo::HoneyDemo(mgfx::Window& window, int captureFPS, int viscosity, bool pouring)
    : window_(window), captureFPS_(captureFPS), viscosity_(viscosity), pouring_(pouring) {
    updateTitle();
}

HoneyDemo::~HoneyDemo() {
    for (auto kernel : {scatter_, solve_, advect_, smooth_}) {
        if (kernel.group)
            wgpuBindGroupRelease(kernel.group);
        if (kernel.pipeline)
            wgpuComputePipelineRelease(kernel.pipeline);
    }
    if (renderGroup_)
        wgpuBindGroupRelease(renderGroup_);
    if (renderPipeline_)
        wgpuRenderPipelineRelease(renderPipeline_);
    if (field_)
        wgpuTextureRelease(field_);
    if (filtered_)
        wgpuTextureRelease(filtered_);
    for (auto buffer : {params_, steps_, particles_, deposits_, grid_, bounds_}) {
        if (buffer)
            wgpuBufferRelease(buffer);
    }
}

bool HoneyDemo::init() {
    auto device = window_.device();
    mgfx::ResourceManager resources(".");
    auto code = resources.loadString("res://fluid.wgsl");
    auto shading = resources.loadString("res://honey.wgsl");
    if (code.empty() || shading.empty()) {
        std::fprintf(stderr, "Missing honey shaders\n");
        return false;
    }
    code += "\n" + shading;
    WGPUShaderSourceWGSL source{};
    source.chain.sType = WGPUSType_ShaderSourceWGSL;
    source.code = sv(code.c_str());
    WGPUShaderModuleDescriptor shader{};
    shader.nextInChain = &source.chain;
    shader.label = sv("Honey");
    auto module = wgpuDeviceCreateShaderModule(device, &shader);
    if (!module)
        return false;

    auto buffer = [&](const char* name, uint64_t bytes, WGPUBufferUsage usage) {
        WGPUBufferDescriptor desc{};
        desc.label = sv(name);
        desc.size = bytes;
        desc.usage = usage;
        return wgpuDeviceCreateBuffer(device, &desc);
    };
    static_assert(sizeof(Params) == 80);
    params_ = buffer("Frame", sizeof(Params), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    steps_ = buffer("Steps", StepsPerSecond * sizeof(Params),
                    WGPUBufferUsage_CopySrc | WGPUBufferUsage_CopyDst);
    particles_ = buffer("Particles", Particles * 32, WGPUBufferUsage_Storage);
    deposits_ = buffer("Momentum", Nodes * 16, WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);
    grid_ = buffer("Velocity and pressure", Nodes * 16, WGPUBufferUsage_Storage);
    bounds_ = buffer("Ray bounds", 64 * 48 * 16, WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);

    WGPUTextureDescriptor volume{};
    volume.label = sv("Density");
    volume.size = Size;
    volume.dimension = WGPUTextureDimension_3D;
    volume.format = WGPUTextureFormat_RGBA8Unorm;
    volume.mipLevelCount = 1;
    volume.sampleCount = 1;
    volume.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_StorageBinding;
    field_ = wgpuDeviceCreateTexture(device, &volume);
    filtered_ = wgpuDeviceCreateTexture(device, &volume);
    WGPUBindGroupEntry texture{};
    texture.binding = 5;
    texture.textureView = wgpuTextureCreateView(field_, nullptr);

    auto kernel = [&](const char* name, std::initializer_list<WGPUBindGroupEntry> entries) {
        WGPUComputePipelineDescriptor desc{};
        desc.label = sv(name);
        desc.compute.module = module;
        desc.compute.entryPoint = sv(name);
        Kernel k;
        k.pipeline = wgpuDeviceCreateComputePipeline(device, &desc);
        if (k.pipeline) {
            auto layout = wgpuComputePipelineGetBindGroupLayout(k.pipeline, 0);
            k.group = makeGroup(device, layout, entries);
        }
        return k;
    };
    auto frame = bufferEntry(0, params_);
    auto points = bufferEntry(1, particles_);
    auto mass = bufferEntry(2, deposits_);
    auto nodes = bufferEntry(3, grid_);
    scatter_ = kernel("scatter", {frame, points, mass, bufferEntry(4, bounds_)});
    solve_ = kernel("solve", {frame, mass, nodes, bufferEntry(4, bounds_), texture});
    advect_ = kernel("advect", {frame, points, nodes});

    WGPUColorTargetState color{};
    color.format = window_.surfaceFormat();
    color.writeMask = WGPUColorWriteMask_All;
    WGPUFragmentState fragment{};
    fragment.module = module;
    fragment.entryPoint = sv("shade");
    fragment.targetCount = 1;
    fragment.targets = &color;
    WGPURenderPipelineDescriptor desc{};
    desc.label = sv("Honey surface");
    desc.vertex.module = module;
    desc.vertex.entryPoint = sv("fullscreen");
    desc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    desc.multisample.count = 1;
    desc.multisample.mask = ~0u;
    desc.fragment = &fragment;
    renderPipeline_ = wgpuDeviceCreateRenderPipeline(device, &desc);

    WGPUSamplerDescriptor linear{};
    linear.magFilter = linear.minFilter = WGPUFilterMode_Linear;
    linear.addressModeU = linear.addressModeV = linear.addressModeW = WGPUAddressMode_ClampToEdge;
    linear.maxAnisotropy = 1;
    WGPUBindGroupEntry sampler{};
    sampler.binding = 7;
    sampler.sampler = wgpuDeviceCreateSampler(device, &linear);
    texture.binding = 6;
    WGPUBindGroupEntry filtered{};
    filtered.binding = 5;
    filtered.textureView = wgpuTextureCreateView(filtered_, nullptr);
    smooth_ = kernel("smoothSurface", {filtered, texture, sampler, bufferEntry(8, bounds_)});
    wgpuShaderModuleRelease(module);
    filtered.binding = 6;
    if (renderPipeline_) {
        auto layout = wgpuRenderPipelineGetBindGroupLayout(renderPipeline_, 0);
        renderGroup_ = makeGroup(
            device, layout,
            {frame, filtered, sampler, bufferEntry(8, bounds_), bufferEntry(9, particles_)});
    }
    wgpuSamplerRelease(sampler.sampler);
    wgpuTextureViewRelease(texture.textureView);
    wgpuTextureViewRelease(filtered.textureView);
    return scatter_.group && solve_.group && advect_.group && smooth_.group && renderGroup_;
}

float HoneyDemo::span() const {
    return std::max(84.f, 89.f * window_.height() / std::max(1, window_.width()));
}

HoneyDemo::Params HoneyDemo::step(bool surface) {
    const float t = float(time_);
    const float x = dragging_ ? std::clamp(dragX_, -36.f, 36.f)
                              : 12.f * std::sin(t * 0.93f) + 4.f * std::sin(t * 2.45f);
    const float y =
        dragging_ ? std::clamp(dragY_, 12.f, 42.f) : 36.f + 5.f * std::sin(t * 1.39f + 0.41f);
    const float z = 6.f * std::sin(t * 1.76f);
    const float tilt = 0.12f * std::sin(t * 1.03f) - 0.06f * std::sin(t * 2.1f);
    if (reset_) {
        x_ = x;
        y_ = y;
        z_ = z;
    }
    // Limit the dipper speed so successive slices of the jet can still touch.
    const float dx = std::clamp((x - x_) * 0.08f, -0.34f, 0.34f);
    const float dy = std::clamp((y - y_) * 0.08f, -0.15f, 0.25f);
    const float dz = (z - z_) * 0.08f;
    x_ += dx;
    y_ += dy;
    z_ += dz;
    const uint32_t count = pouring_ ? uint32_t(53 + 10 * std::sin(t * 2.8f)) : 0;
    Params params{{x_, y_, z_},
                  t,
                  {float(window_.pixelWidth()), float(window_.pixelHeight())},
                  span(),
                  float(viscosity_),
                  first_,
                  count,
                  reset_,
                  surface,
                  {dx, dy, dz, tilt},
                  {dragX_, dragY_, stirring_ ? 1.f : 0.f, 0}};
    if (!reset_)
        first_ = (first_ + count) % Particles;
    time_ += Tick;
    reset_ = false;
    return params;
}

void HoneyDemo::render(WGPUTextureView target, WGPUCommandEncoder encoder) {
    const auto now = Clock::now();
    const double elapsed = std::chrono::duration<double>(now - lastFrame_).count();
    lastFrame_ = now;
    if (reset_) {
        dragging_ = stirring_ = false;
        time_ = 0;
        first_ = 0;
        remainder_ = Tick;
    } else if (!paused_) {
        // Bound interactive catch-up after a stall. Offline captures can use
        // up to a full second of simulation per frame at low output rates.
        remainder_ += captureFPS_ ? 1.0 / captureFPS_ : std::min(elapsed, 8 * Tick);
    }

    // A single queue upload feeds all substeps. Copy each set of uniforms on the
    // command timeline so every scatter sees its own position and particle range.
    const auto count = std::min(StepsPerSecond, uint32_t(remainder_ / Tick));
    remainder_ -= count * Tick;
    std::array<Params, StepsPerSecond> steps;
    for (uint32_t i = 0; i < count; ++i)
        steps[i] = step(i + 1 == count);
    if (count) {
        wgpuQueueWriteBuffer(window_.queue(), steps_, 0, steps.data(), count * sizeof(Params));
    } else {
        // The viewport can change while the simulation is paused.
        float viewport[] = {float(window_.pixelWidth()), float(window_.pixelHeight()), span()};
        wgpuQueueWriteBuffer(window_.queue(), params_, offsetof(Params, screen), viewport,
                             sizeof(viewport));
    }
    for (uint32_t i = 0; i < count; ++i) {
        wgpuCommandEncoderCopyBufferToBuffer(encoder, steps_, i * sizeof(Params), params_, 0,
                                             sizeof(Params));
        wgpuCommandEncoderClearBuffer(encoder, deposits_, 0, WGPU_WHOLE_SIZE);
        if (steps[i].surface)
            wgpuCommandEncoderClearBuffer(encoder, bounds_, 0, WGPU_WHOLE_SIZE);
        auto pass = wgpuCommandEncoderBeginComputePass(encoder, nullptr);
        auto dispatch = [&](Kernel k, uint32_t threads) {
            wgpuComputePassEncoderSetPipeline(pass, k.pipeline);
            wgpuComputePassEncoderSetBindGroup(pass, 0, k.group, 0, nullptr);
            wgpuComputePassEncoderDispatchWorkgroups(pass, threads / 128, 1, 1);
        };
        dispatch(scatter_, Particles);
        dispatch(solve_, Nodes);
        dispatch(advect_, Particles);
        if (steps[i].surface)
            dispatch(smooth_, Nodes);
        wgpuComputePassEncoderEnd(pass);
        wgpuComputePassEncoderRelease(pass);
    }

    WGPURenderPassColorAttachment color{};
    color.view = target;
    color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = WGPUStoreOp_Store;
    WGPURenderPassDescriptor desc{};
    desc.colorAttachmentCount = 1;
    desc.colorAttachments = &color;
    auto pass = wgpuCommandEncoderBeginRenderPass(encoder, &desc);
    wgpuRenderPassEncoderSetPipeline(pass, renderPipeline_);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, renderGroup_, 0, nullptr);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
}

void HoneyDemo::updateTitle() {
    const char* names[] = {"Runny", "Classic", "Thick"};
    std::string title = std::string("Honey  /  ") + names[viscosity_ - 1];
    if (paused_)
        title += "  /  Paused";
    title += "     Drag to move     Right-drag to stir     1-3 viscosity     P ";
    title += pouring_ ? "stop pour" : "pour";
    title += paused_ ? "     Space resume" : "     Space pause";
    title += "     R reset";
    window_.setTitle(title.c_str());
}

void HoneyDemo::movePointer(float x, float y) {
    const float scale = span() / std::max(1, window_.height());
    dragX_ = (x - window_.width() * 0.5f) * scale;
    dragY_ = 27.f + (window_.height() * 0.5f - y) * scale;
}

void HoneyDemo::onEvent(const mgfx::Event& event) {
    using Type = mgfx::Event::Type;
    switch (event.type) {
        case Type::MouseButtonDown:
            dragging_ = event.button.button == SDL_BUTTON_LEFT;
            stirring_ = event.button.button == SDL_BUTTON_RIGHT;
            movePointer(event.button.x, event.button.y);
            break;
        case Type::MouseMotion:
            if (dragging_ || stirring_)
                movePointer(event.motion.x, event.motion.y);
            break;
        case Type::MouseButtonUp:
        case Type::WindowFocusLost:
            dragging_ = stirring_ = false;
            break;
        case Type::KeyDown:
            if (event.key.repeat)
                break;
            switch (event.key.keycode) {
                case SDLK_SPACE:
                    paused_ = !paused_;
                    break;
                case SDLK_P:
                    pouring_ = !pouring_;
                    break;
                case SDLK_R:
                    reset_ = true;
                    break;
                case SDLK_1:
                case SDLK_2:
                case SDLK_3:
                    viscosity_ = event.key.keycode - SDLK_1 + 1;
                    break;
                case SDLK_F:
                    window_.setFullscreen(!window_.isFullscreen());
                    break;
                case SDLK_ESCAPE:
                    window_.close();
                    return;
                default:
                    return;
            }
            updateTitle();
            break;
        default:
            break;
    }
}
