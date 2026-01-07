#include "camera_demo.h"
#include <cstring>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

namespace {

inline WGPUStringView toStringView(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

// Shared vertex shader for all effects
const char* kVertexShader = R"(
struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var positions = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
    );
    var uvs = array<vec2f, 6>(
        vec2f(0.0, 1.0), vec2f(1.0, 1.0), vec2f(1.0, 0.0),
        vec2f(0.0, 1.0), vec2f(1.0, 0.0), vec2f(0.0, 0.0)
    );

    var output: VertexOutput;
    output.position = vec4f(positions[vertexIndex], 0.0, 1.0);
    output.uv = uvs[vertexIndex];
    return output;
}
)";

// Fragment shaders for each effect
const char* kFragmentNone = R"(
@group(0) @binding(0) var tex: texture_2d<f32>;
@group(0) @binding(1) var samp: sampler;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    return textureSample(tex, samp, uv);
}
)";

const char* kFragmentGrayscale = R"(
@group(0) @binding(0) var tex: texture_2d<f32>;
@group(0) @binding(1) var samp: sampler;
struct Uniforms { strength: f32, param1: f32, param2: f32, param3: f32 }
@group(0) @binding(2) var<uniform> u: Uniforms;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let color = textureSample(tex, samp, uv);
    let gray = dot(color.rgb, vec3f(0.299, 0.587, 0.114));
    let result = mix(color.rgb, vec3f(gray), u.strength);
    return vec4f(result, color.a);
}
)";

const char* kFragmentSepia = R"(
@group(0) @binding(0) var tex: texture_2d<f32>;
@group(0) @binding(1) var samp: sampler;
struct Uniforms { strength: f32, param1: f32, param2: f32, param3: f32 }
@group(0) @binding(2) var<uniform> u: Uniforms;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let color = textureSample(tex, samp, uv);
    let sepia = vec3f(
        dot(color.rgb, vec3f(0.393, 0.769, 0.189)),
        dot(color.rgb, vec3f(0.349, 0.686, 0.168)),
        dot(color.rgb, vec3f(0.272, 0.534, 0.131))
    );
    let result = mix(color.rgb, sepia, u.strength);
    return vec4f(result, color.a);
}
)";

const char* kFragmentInvert = R"(
@group(0) @binding(0) var tex: texture_2d<f32>;
@group(0) @binding(1) var samp: sampler;
struct Uniforms { strength: f32, param1: f32, param2: f32, param3: f32 }
@group(0) @binding(2) var<uniform> u: Uniforms;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let color = textureSample(tex, samp, uv);
    let inverted = vec3f(1.0) - color.rgb;
    let result = mix(color.rgb, inverted, u.strength);
    return vec4f(result, color.a);
}
)";

const char* kFragmentVignette = R"(
@group(0) @binding(0) var tex: texture_2d<f32>;
@group(0) @binding(1) var samp: sampler;
struct Uniforms { strength: f32, param1: f32, param2: f32, param3: f32 }
@group(0) @binding(2) var<uniform> u: Uniforms;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let color = textureSample(tex, samp, uv);
    let center = vec2f(0.5, 0.5);
    let dist = distance(uv, center);
    let vignette = 1.0 - smoothstep(0.3, 0.9, dist * u.strength * 1.5);
    return vec4f(color.rgb * vignette, color.a);
}
)";

const char* kFragmentPixelate = R"(
@group(0) @binding(0) var tex: texture_2d<f32>;
@group(0) @binding(1) var samp: sampler;
struct Uniforms { strength: f32, pixelSize: f32, param2: f32, param3: f32 }
@group(0) @binding(2) var<uniform> u: Uniforms;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let dims = vec2f(textureDimensions(tex));
    let pixelSize = max(1.0, u.pixelSize * u.strength);
    let pixelUV = floor(uv * dims / pixelSize) * pixelSize / dims;
    return textureSample(tex, samp, pixelUV);
}
)";

const char* kFragmentEdgeDetect = R"(
@group(0) @binding(0) var tex: texture_2d<f32>;
@group(0) @binding(1) var samp: sampler;
struct Uniforms { strength: f32, param1: f32, param2: f32, param3: f32 }
@group(0) @binding(2) var<uniform> u: Uniforms;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let dims = vec2f(textureDimensions(tex));
    let texel = 1.0 / dims;

    // Sobel edge detection
    let tl = textureSample(tex, samp, uv + vec2f(-texel.x, -texel.y)).rgb;
    let t  = textureSample(tex, samp, uv + vec2f(0.0, -texel.y)).rgb;
    let tr = textureSample(tex, samp, uv + vec2f(texel.x, -texel.y)).rgb;
    let l  = textureSample(tex, samp, uv + vec2f(-texel.x, 0.0)).rgb;
    let c  = textureSample(tex, samp, uv).rgb;
    let r  = textureSample(tex, samp, uv + vec2f(texel.x, 0.0)).rgb;
    let bl = textureSample(tex, samp, uv + vec2f(-texel.x, texel.y)).rgb;
    let b  = textureSample(tex, samp, uv + vec2f(0.0, texel.y)).rgb;
    let br = textureSample(tex, samp, uv + vec2f(texel.x, texel.y)).rgb;

    let gx = -tl - 2.0*l - bl + tr + 2.0*r + br;
    let gy = -tl - 2.0*t - tr + bl + 2.0*b + br;
    let edge = sqrt(gx*gx + gy*gy);

    let result = mix(c, edge, u.strength);
    return vec4f(result, 1.0);
}
)";

const char* kFragmentPosterize = R"(
@group(0) @binding(0) var tex: texture_2d<f32>;
@group(0) @binding(1) var samp: sampler;
struct Uniforms { strength: f32, levels: f32, param2: f32, param3: f32 }
@group(0) @binding(2) var<uniform> u: Uniforms;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let color = textureSample(tex, samp, uv);
    let levels = max(2.0, u.levels);
    let posterized = floor(color.rgb * levels) / (levels - 1.0);
    let result = mix(color.rgb, posterized, u.strength);
    return vec4f(result, color.a);
}
)";

const char* kFragmentChromatic = R"(
@group(0) @binding(0) var tex: texture_2d<f32>;
@group(0) @binding(1) var samp: sampler;
struct Uniforms { strength: f32, param1: f32, param2: f32, param3: f32 }
@group(0) @binding(2) var<uniform> u: Uniforms;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let offset = u.strength * 0.01;
    let center = vec2f(0.5, 0.5);
    let dir = normalize(uv - center);

    let r = textureSample(tex, samp, uv + dir * offset).r;
    let g = textureSample(tex, samp, uv).g;
    let b = textureSample(tex, samp, uv - dir * offset).b;

    return vec4f(r, g, b, 1.0);
}
)";

const char* getFragmentShader(CameraDemo::Effect effect) {
    switch (effect) {
        case CameraDemo::Effect::None: return kFragmentNone;
        case CameraDemo::Effect::Grayscale: return kFragmentGrayscale;
        case CameraDemo::Effect::Sepia: return kFragmentSepia;
        case CameraDemo::Effect::Invert: return kFragmentInvert;
        case CameraDemo::Effect::Vignette: return kFragmentVignette;
        case CameraDemo::Effect::Pixelate: return kFragmentPixelate;
        case CameraDemo::Effect::EdgeDetect: return kFragmentEdgeDetect;
        case CameraDemo::Effect::Posterize: return kFragmentPosterize;
        case CameraDemo::Effect::ChromaticAberration: return kFragmentChromatic;
        default: return kFragmentNone;
    }
}

} // anonymous namespace

const char* CameraDemo::effectName(Effect e) {
    switch (e) {
        case Effect::None: return "None";
        case Effect::Grayscale: return "Grayscale";
        case Effect::Sepia: return "Sepia";
        case Effect::Invert: return "Invert";
        case Effect::Vignette: return "Vignette";
        case Effect::Pixelate: return "Pixelate";
        case Effect::EdgeDetect: return "Edge Detect";
        case Effect::Posterize: return "Posterize";
        case Effect::ChromaticAberration: return "Chromatic Aberration";
        default: return "Unknown";
    }
}

CameraDemo::CameraDemo(mgfx::Context& ctx)
    : ctx_(ctx), window_(ctx.windows()[0]) {
    // Enumerate available cameras
    cameras_ = mgfx::Camera::enumerate();

    // Create placeholder texture (dark gray)
    {
        WGPUTextureDescriptor desc = {};
        desc.size = {2, 2, 1};
        desc.mipLevelCount = 1;
        desc.sampleCount = 1;
        desc.dimension = WGPUTextureDimension_2D;
        desc.format = WGPUTextureFormat_BGRA8Unorm;
        desc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        placeholderTexture_ = wgpuDeviceCreateTexture(ctx_.device(), &desc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_BGRA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        placeholderTextureView_ = wgpuTextureCreateView(placeholderTexture_, &viewDesc);

        // Upload dark gray pixels
        uint8_t pixels[16] = {
            50, 50, 50, 255,  50, 50, 50, 255,
            50, 50, 50, 255,  50, 50, 50, 255
        };
        WGPUExtent3D size = {2, 2, 1};
        WGPUTexelCopyBufferLayout layout = {};
        layout.bytesPerRow = 8;
        layout.rowsPerImage = 2;
        WGPUTexelCopyTextureInfo destInfo = {};
        destInfo.texture = placeholderTexture_;
        wgpuQueueWriteTexture(ctx_.queue(), &destInfo, pixels, sizeof(pixels), &layout, &size);
    }

    // Create sampler
    WGPUSamplerDescriptor samplerDesc = {};
    samplerDesc.magFilter = WGPUFilterMode_Linear;
    samplerDesc.minFilter = WGPUFilterMode_Linear;
    samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeW = WGPUAddressMode_ClampToEdge;
    samplerDesc.maxAnisotropy = 1;
    sampler_ = wgpuDeviceCreateSampler(ctx_.device(), &samplerDesc);

    createPipeline();
    createEffectPipelines();
    createBindGroup();

    // Open first camera if available
    if (!cameras_.empty()) {
        openCamera(0);
    }
}

CameraDemo::~CameraDemo() {
    camera_.close();

    if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
    if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
    if (effectBindGroupLayout_) wgpuBindGroupLayoutRelease(effectBindGroupLayout_);
    if (effectUniformBuffer_) wgpuBufferRelease(effectUniformBuffer_);
    if (sampler_) wgpuSamplerRelease(sampler_);
    if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
    if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);

    for (int i = 0; i < static_cast<int>(Effect::Count); ++i) {
        if (effectPipelines_[i]) wgpuRenderPipelineRelease(effectPipelines_[i]);
        if (effectShaders_[i]) wgpuShaderModuleRelease(effectShaders_[i]);
    }

    if (placeholderTextureView_) wgpuTextureViewRelease(placeholderTextureView_);
    if (placeholderTexture_) wgpuTextureRelease(placeholderTexture_);
}

void CameraDemo::openCamera(int index) {
    if (index < 0 || index >= static_cast<int>(cameras_.size())) {
        return;
    }

    // Release old bind group since texture will change
    if (bindGroup_) {
        wgpuBindGroupRelease(bindGroup_);
        bindGroup_ = nullptr;
    }

    camera_.close();
    hasFrame_ = false;
    selectedCamera_ = index;

    if (camera_.open(cameras_[static_cast<size_t>(index)].id)) {
        createBindGroup();
    }
}

void CameraDemo::createPipeline() {
    WGPUDevice device = ctx_.device();

    // Combine vertex + fragment for None effect (passthrough)
    std::string shaderSource = kVertexShader;
    shaderSource += kFragmentNone;

    WGPUShaderSourceWGSL wgslSource = {};
    wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgslSource.code = toStringView(shaderSource.c_str());

    WGPUShaderModuleDescriptor shaderDesc = {};
    shaderDesc.nextInChain = &wgslSource.chain;
    shaderDesc.label = toStringView("Camera Shader");
    shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

    // Bind group layout (texture + sampler only for passthrough)
    WGPUBindGroupLayoutEntry bglEntries[2] = {};
    bglEntries[0].binding = 0;
    bglEntries[0].visibility = WGPUShaderStage_Fragment;
    bglEntries[0].texture.sampleType = WGPUTextureSampleType_Float;
    bglEntries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

    bglEntries[1].binding = 1;
    bglEntries[1].visibility = WGPUShaderStage_Fragment;
    bglEntries[1].sampler.type = WGPUSamplerBindingType_Filtering;

    WGPUBindGroupLayoutDescriptor bglDesc = {};
    bglDesc.entryCount = 2;
    bglDesc.entries = bglEntries;
    bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

    // Pipeline layout
    WGPUPipelineLayoutDescriptor plDesc = {};
    plDesc.bindGroupLayoutCount = 1;
    plDesc.bindGroupLayouts = &bindGroupLayout_;
    WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

    // Color target
    WGPUColorTargetState colorTarget = {};
    colorTarget.format = window_->surfaceFormat();
    colorTarget.writeMask = WGPUColorWriteMask_All;

    WGPUFragmentState fragmentState = {};
    fragmentState.module = shaderModule_;
    fragmentState.entryPoint = toStringView("fs_main");
    fragmentState.targetCount = 1;
    fragmentState.targets = &colorTarget;

    // Pipeline
    WGPURenderPipelineDescriptor pipelineDesc = {};
    pipelineDesc.label = toStringView("Camera Pipeline");
    pipelineDesc.layout = pipelineLayout;
    pipelineDesc.vertex.module = shaderModule_;
    pipelineDesc.vertex.entryPoint = toStringView("vs_main");
    pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
    pipelineDesc.primitive.cullMode = WGPUCullMode_None;
    pipelineDesc.multisample.count = 1;
    pipelineDesc.multisample.mask = ~0u;
    pipelineDesc.fragment = &fragmentState;

    pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
    wgpuPipelineLayoutRelease(pipelineLayout);
}

void CameraDemo::createEffectPipelines() {
    WGPUDevice device = ctx_.device();

    // Bind group layout with uniform buffer for effects
    WGPUBindGroupLayoutEntry bglEntries[3] = {};
    bglEntries[0].binding = 0;
    bglEntries[0].visibility = WGPUShaderStage_Fragment;
    bglEntries[0].texture.sampleType = WGPUTextureSampleType_Float;
    bglEntries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

    bglEntries[1].binding = 1;
    bglEntries[1].visibility = WGPUShaderStage_Fragment;
    bglEntries[1].sampler.type = WGPUSamplerBindingType_Filtering;

    bglEntries[2].binding = 2;
    bglEntries[2].visibility = WGPUShaderStage_Fragment;
    bglEntries[2].buffer.type = WGPUBufferBindingType_Uniform;

    WGPUBindGroupLayoutDescriptor bglDesc = {};
    bglDesc.entryCount = 3;
    bglDesc.entries = bglEntries;
    effectBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

    // Create uniform buffer (strength + 3 extra params)
    WGPUBufferDescriptor bufDesc = {};
    bufDesc.size = 16; // 4 floats
    bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    effectUniformBuffer_ = wgpuDeviceCreateBuffer(device, &bufDesc);

    // Pipeline layout for effects
    WGPUPipelineLayoutDescriptor plDesc = {};
    plDesc.bindGroupLayoutCount = 1;
    plDesc.bindGroupLayouts = &effectBindGroupLayout_;
    WGPUPipelineLayout effectPipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

    // Create a pipeline for each effect (except None which uses the base pipeline)
    for (int i = 1; i < static_cast<int>(Effect::Count); ++i) {
        Effect effect = static_cast<Effect>(i);

        std::string shaderSource = kVertexShader;
        shaderSource += getFragmentShader(effect);

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource.c_str());

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        effectShaders_[i] = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = effectShaders_[i];
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = effectPipelineLayout;
        pipelineDesc.vertex.module = effectShaders_[i];
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        effectPipelines_[i] = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
    }

    wgpuPipelineLayoutRelease(effectPipelineLayout);
}

void CameraDemo::createBindGroup() {
    if (bindGroup_) {
        wgpuBindGroupRelease(bindGroup_);
        bindGroup_ = nullptr;
    }

    // Use camera texture if available, otherwise placeholder
    WGPUTextureView textureView = camera_.textureView();
    if (!textureView) {
        textureView = placeholderTextureView_;
    }

    // Create bind group based on current effect
    if (currentEffect_ == Effect::None) {
        WGPUBindGroupEntry bgEntries[2] = {};
        bgEntries[0].binding = 0;
        bgEntries[0].textureView = textureView;

        bgEntries[1].binding = 1;
        bgEntries[1].sampler = sampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 2;
        bgDesc.entries = bgEntries;
        bindGroup_ = wgpuDeviceCreateBindGroup(ctx_.device(), &bgDesc);
    } else {
        WGPUBindGroupEntry bgEntries[3] = {};
        bgEntries[0].binding = 0;
        bgEntries[0].textureView = textureView;

        bgEntries[1].binding = 1;
        bgEntries[1].sampler = sampler_;

        bgEntries[2].binding = 2;
        bgEntries[2].buffer = effectUniformBuffer_;
        bgEntries[2].size = 16;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = effectBindGroupLayout_;
        bgDesc.entryCount = 3;
        bgDesc.entries = bgEntries;
        bindGroup_ = wgpuDeviceCreateBindGroup(ctx_.device(), &bgDesc);
    }
}

void CameraDemo::onUpdate(float /*deltaTime*/) {
    // Try to update texture with new camera frame
    if (camera_.isOpen()) {
        bool hadFrame = hasFrame_;
        if (camera_.updateTexture(ctx_.device(), ctx_.queue())) {
            hasFrame_ = true;
            // Recreate bind group when we get first frame
            if (!hadFrame) {
                createBindGroup();
            }
        }
    }

    // Update effect uniforms
    if (currentEffect_ != Effect::None) {
        float uniforms[4] = { effectStrength_, static_cast<float>(pixelateSize_), 6.0f, 0.0f };
        wgpuQueueWriteBuffer(ctx_.queue(), effectUniformBuffer_, 0, uniforms, sizeof(uniforms));
    }
}

void CameraDemo::onRender(WGPURenderPassEncoder encoder) {
    if (currentEffect_ == Effect::None) {
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
    } else {
        wgpuRenderPassEncoderSetPipeline(encoder, effectPipelines_[static_cast<int>(currentEffect_)]);
    }
    wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
    wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
}

void CameraDemo::onImGui() {
#ifdef MGFX_HAS_IMGUI
    // Position windows on first run
    static bool firstRun = true;
    if (firstRun) {
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(300, 200), ImGuiCond_FirstUseEver);
    }

    ImGui::Begin("Camera");

    if (cameras_.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "No cameras found");
    } else {
        // Camera selection combo
        if (ImGui::BeginCombo("Camera", cameras_[static_cast<size_t>(selectedCamera_)].name.c_str())) {
            for (int i = 0; i < static_cast<int>(cameras_.size()); ++i) {
                bool isSelected = (i == selectedCamera_);
                if (ImGui::Selectable(cameras_[static_cast<size_t>(i)].name.c_str(), isSelected)) {
                    if (i != selectedCamera_) {
                        openCamera(i);
                    }
                }
                if (isSelected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }

        ImGui::Separator();

        // Status
        if (camera_.isOpen()) {
            auto state = camera_.permissionState();
            switch (state) {
                case mgfx::Camera::PermissionState::Pending:
                    ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.3f, 1.0f), "Waiting for permission...");
                    break;
                case mgfx::Camera::PermissionState::Approved:
                    ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.3f, 1.0f), "Camera active");
                    if (hasFrame_) {
                        ImGui::Text("Resolution: %dx%d", camera_.width(), camera_.height());
                    }
                    break;
                case mgfx::Camera::PermissionState::Denied:
                    ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Permission denied");
                    break;
            }
        } else {
            ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "Camera not open");
        }

        // Refresh button
        ImGui::Separator();
        if (ImGui::Button("Refresh Cameras")) {
            cameras_ = mgfx::Camera::enumerate();
            if (!cameras_.empty() && selectedCamera_ >= static_cast<int>(cameras_.size())) {
                selectedCamera_ = 0;
            }
        }
    }

    ImGui::End();

    // Effects window
    if (firstRun) {
        ImGui::SetNextWindowPos(ImVec2(10, 220), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(300, 350), ImGuiCond_FirstUseEver);
        firstRun = false;
    }
    ImGui::Begin("Effects");

    ImGui::Text("Select a post-processing effect:");

    // Effect selection as radio buttons for better visibility
    for (int i = 0; i < static_cast<int>(Effect::Count); ++i) {
        Effect e = static_cast<Effect>(i);
        if (ImGui::RadioButton(effectName(e), currentEffect_ == e)) {
            if (e != currentEffect_) {
                currentEffect_ = e;
                createBindGroup();
            }
        }
    }

    // Effect-specific parameters
    if (currentEffect_ != Effect::None) {
        ImGui::Separator();
        ImGui::SliderFloat("Strength", &effectStrength_, 0.0f, 2.0f);

        if (currentEffect_ == Effect::Pixelate) {
            ImGui::SliderInt("Pixel Size", &pixelateSize_, 2, 32);
        }
    }

    ImGui::End();
#endif
}

bool CameraDemo::onEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::Quit:
        case mgfx::Event::Type::WindowCloseRequested:
            shouldClose_ = true;
            return true;
        default:
            break;
    }
    return false;
}
