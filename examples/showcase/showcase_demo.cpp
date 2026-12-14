#define _USE_MATH_DEFINES
#include "showcase_demo.h"
#include <mgfx/mgfx_postprocess_effects.h>
#include <mgfx/mgfx_graphite.h>
#include <mgfx/mgfx_canvas.h>
#include <mgfx/mgfx_paragraph.h>
#include <mgfx/mgfx_fonts.h>
#include <mgfx/mgfx_svg.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkSurface.h"
#include "include/effects/SkGradient.h"

#include <SDL3/SDL_keycode.h>
#include <cmath>
#include <cstring>
#include <algorithm>

// Helper for WGPUStringView (Dawn API)
static inline WGPUStringView toStringView(const char* s) {
    return {s, s ? strlen(s) : 0};
}

// =============================================================================
// CubeRenderer - WebGPU 3D cube with SVG texture
// =============================================================================

class ShowcaseDemo::CubeRenderer {
public:
    explicit CubeRenderer(mgfx::Context& ctx, mgfx::ResourceManager& resources,
                          std::string_view svgPath, int sampleCount = 1)
        : ctx_(ctx), resources_(resources), sampleCount_(sampleCount) {
        createTexture(svgPath);
        createResources();
    }

    ~CubeRenderer() {
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (sampler_) wgpuSamplerRelease(sampler_);
        if (textureView_) wgpuTextureViewRelease(textureView_);
        if (texture_) wgpuTextureRelease(texture_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
        if (linePipeline_) wgpuRenderPipelineRelease(linePipeline_);
        if (lineShaderModule_) wgpuShaderModuleRelease(lineShaderModule_);
        if (lineVertexBuffer_) wgpuBufferRelease(lineVertexBuffer_);
        if (lineBindGroup_) wgpuBindGroupRelease(lineBindGroup_);
    }

    void render(WGPURenderPassEncoder encoder, int width, int height,
                float angle, const glm::mat4& view) {
        updateUniforms(width, height, angle, view);

        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0, sizeof(Vertex) * 36);
        wgpuRenderPassEncoderDraw(encoder, 36, 1, 0, 0);

        wgpuRenderPassEncoderSetPipeline(encoder, linePipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, lineBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, lineVertexBuffer_, 0, sizeof(LineVertex) * 24);
        wgpuRenderPassEncoderDraw(encoder, 24, 1, 0, 0);
    }

private:
    struct Vertex {
        float position[3];
        float uv[2];
    };

    struct LineVertex {
        float position[3];
    };

    static constexpr int textureSize_ = 256;

    mgfx::Context& ctx_;
    mgfx::ResourceManager& resources_;
    int sampleCount_ = 1;
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUTexture texture_ = nullptr;
    WGPUTextureView textureView_ = nullptr;
    WGPUSampler sampler_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    WGPUShaderModule lineShaderModule_ = nullptr;
    WGPURenderPipeline linePipeline_ = nullptr;
    WGPUBuffer lineVertexBuffer_ = nullptr;
    WGPUBindGroup lineBindGroup_ = nullptr;

    void createTexture(std::string_view svgPath) {
        WGPUDevice device = ctx_.device();

        auto svgDoc = resources_.loadSVG(svgPath);

        SkImageInfo imageInfo = SkImageInfo::Make(
            textureSize_, textureSize_,
            kBGRA_8888_SkColorType, kPremul_SkAlphaType);
        auto surface = SkSurfaces::Raster(imageInfo);
        SkCanvas* canvas = surface->getCanvas();
        canvas->clear(SK_ColorTRANSPARENT);

        if (svgDoc) {
            float svgWidth = svgDoc.intrinsicWidth();
            float svgHeight = svgDoc.intrinsicHeight();
            if (svgWidth > 0 && svgHeight > 0) {
                float scale = std::min(static_cast<float>(textureSize_) / svgWidth,
                                       static_cast<float>(textureSize_) / svgHeight);
                float offsetX = (textureSize_ - svgWidth * scale) / 2.0f;
                float offsetY = (textureSize_ - svgHeight * scale) / 2.0f;
                canvas->save();
                canvas->translate(offsetX, offsetY);
                canvas->scale(scale, scale);
                svgDoc.render(canvas);
                canvas->restore();
            }
        }

        SkPixmap pixmap;
        surface->peekPixels(&pixmap);

        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {static_cast<uint32_t>(textureSize_),
                        static_cast<uint32_t>(textureSize_), 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_BGRA8Unorm;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        texture_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTexelCopyTextureInfo destInfo = {};
        destInfo.texture = texture_;
        destInfo.mipLevel = 0;
        destInfo.origin = {0, 0, 0};

        WGPUTexelCopyBufferLayout layout = {};
        layout.offset = 0;
        layout.bytesPerRow = textureSize_ * 4;
        layout.rowsPerImage = textureSize_;

        WGPUExtent3D size = {static_cast<uint32_t>(textureSize_),
                            static_cast<uint32_t>(textureSize_), 1};

        wgpuQueueWriteTexture(ctx_.queue(), &destInfo, pixmap.addr(),
                              textureSize_ * textureSize_ * 4, &layout, &size);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_BGRA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        textureView_ = wgpuTextureCreateView(texture_, &viewDesc);

        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Nearest;
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeW = WGPUAddressMode_ClampToEdge;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void updateUniforms(int width, int height, float angle, const glm::mat4& view) {
        glm::mat4 model = glm::mat4(1.0f);
        model = glm::rotate(model, angle * 0.7f, glm::vec3(1.0f, 0.0f, 0.0f));
        model = glm::rotate(model, angle, glm::vec3(0.0f, 1.0f, 0.0f));

        float aspect = static_cast<float>(width) / static_cast<float>(height);
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);
        glm::mat4 mvp = proj * view * model;

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, glm::value_ptr(mvp), 64);
    }

    void createResources() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms { mvp: mat4x4f }
@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var myTexture: texture_2d<f32>;
@group(0) @binding(2) var mySampler: sampler;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) uv: vec2f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    output.position = uniforms.mvp * vec4f(in.position, 1.0);
    output.uv = in.uv;
    return output;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    return textureSample(myTexture, mySampler, uv);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Textured Cube Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        WGPUBindGroupLayoutEntry bglEntries[3] = {};
        bglEntries[0].binding = 0;
        bglEntries[0].visibility = WGPUShaderStage_Vertex;
        bglEntries[0].buffer.type = WGPUBufferBindingType_Uniform;
        bglEntries[0].buffer.minBindingSize = 64;

        bglEntries[1].binding = 1;
        bglEntries[1].visibility = WGPUShaderStage_Fragment;
        bglEntries[1].texture.sampleType = WGPUTextureSampleType_Float;
        bglEntries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

        bglEntries[2].binding = 2;
        bglEntries[2].visibility = WGPUShaderStage_Fragment;
        bglEntries[2].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 3;
        bglDesc.entries = bglEntries;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        WGPUVertexAttribute attrs[2] = {};
        attrs[0].format = WGPUVertexFormat_Float32x3;
        attrs[0].offset = offsetof(Vertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x2;
        attrs[1].offset = offsetof(Vertex, uv);
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(Vertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 2;
        vertexLayout.attributes = attrs;

        WGPUBlendState blendState = {};
        blendState.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        blendState.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        blendState.color.operation = WGPUBlendOperation_Add;
        blendState.alpha.srcFactor = WGPUBlendFactor_One;
        blendState.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        blendState.alpha.operation = WGPUBlendOperation_Add;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
        colorTarget.blend = &blendState;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = shaderModule_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPUDepthStencilState depthState = {};
        depthState.format = WGPUTextureFormat_Depth24Plus;
        depthState.depthWriteEnabled = WGPUOptionalBool_True;
        depthState.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Textured Cube Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        static const Vertex vertices[] = {
            // Front face
            {{-1, -1,  1}, {0, 1}}, {{ 1, -1,  1}, {1, 1}}, {{ 1,  1,  1}, {1, 0}},
            {{-1, -1,  1}, {0, 1}}, {{ 1,  1,  1}, {1, 0}}, {{-1,  1,  1}, {0, 0}},
            // Back face
            {{ 1, -1, -1}, {0, 1}}, {{-1, -1, -1}, {1, 1}}, {{-1,  1, -1}, {1, 0}},
            {{ 1, -1, -1}, {0, 1}}, {{-1,  1, -1}, {1, 0}}, {{ 1,  1, -1}, {0, 0}},
            // Top face
            {{-1,  1,  1}, {0, 1}}, {{ 1,  1,  1}, {1, 1}}, {{ 1,  1, -1}, {1, 0}},
            {{-1,  1,  1}, {0, 1}}, {{ 1,  1, -1}, {1, 0}}, {{-1,  1, -1}, {0, 0}},
            // Bottom face
            {{-1, -1, -1}, {0, 1}}, {{ 1, -1, -1}, {1, 1}}, {{ 1, -1,  1}, {1, 0}},
            {{-1, -1, -1}, {0, 1}}, {{ 1, -1,  1}, {1, 0}}, {{-1, -1,  1}, {0, 0}},
            // Right face
            {{ 1, -1,  1}, {0, 1}}, {{ 1, -1, -1}, {1, 1}}, {{ 1,  1, -1}, {1, 0}},
            {{ 1, -1,  1}, {0, 1}}, {{ 1,  1, -1}, {1, 0}}, {{ 1,  1,  1}, {0, 0}},
            // Left face
            {{-1, -1, -1}, {0, 1}}, {{-1, -1,  1}, {1, 1}}, {{-1,  1,  1}, {1, 0}},
            {{-1, -1, -1}, {0, 1}}, {{-1,  1,  1}, {1, 0}}, {{-1,  1, -1}, {0, 0}},
        };

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(vertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));

        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 64;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        WGPUBindGroupEntry bgEntries[3] = {};
        bgEntries[0].binding = 0;
        bgEntries[0].buffer = uniformBuffer_;
        bgEntries[0].size = 64;

        bgEntries[1].binding = 1;
        bgEntries[1].textureView = textureView_;

        bgEntries[2].binding = 2;
        bgEntries[2].sampler = sampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 3;
        bgDesc.entries = bgEntries;
        bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

        createLineResources();
    }

    void createLineResources() {
        WGPUDevice device = ctx_.device();

        const char* lineShaderSource = R"(
struct Uniforms { mvp: mat4x4f }
@group(0) @binding(0) var<uniform> uniforms: Uniforms;

@vertex
fn vs_main(@location(0) position: vec3f) -> @builtin(position) vec4f {
    return uniforms.mvp * vec4f(position, 1.0);
}

@fragment
fn fs_main() -> @location(0) vec4f {
    return vec4f(1.0, 1.0, 1.0, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(lineShaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Line Shader");
        lineShaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        WGPUBindGroupLayoutEntry bglEntry = {};
        bglEntry.binding = 0;
        bglEntry.visibility = WGPUShaderStage_Vertex;
        bglEntry.buffer.type = WGPUBufferBindingType_Uniform;
        bglEntry.buffer.minBindingSize = 64;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 1;
        bglDesc.entries = &bglEntry;
        WGPUBindGroupLayout lineBindGroupLayout = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &lineBindGroupLayout;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        WGPUVertexAttribute attr = {};
        attr.format = WGPUVertexFormat_Float32x3;
        attr.offset = 0;
        attr.shaderLocation = 0;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(LineVertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 1;
        vertexLayout.attributes = &attr;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = lineShaderModule_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPUDepthStencilState depthState = {};
        depthState.format = WGPUTextureFormat_Depth24Plus;
        depthState.depthWriteEnabled = WGPUOptionalBool_True;
        depthState.depthCompare = WGPUCompareFunction_LessEqual;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Line Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = lineShaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_LineList;
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        linePipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        static const LineVertex lineVertices[] = {
            {{-1, -1, -1}}, {{ 1, -1, -1}},
            {{ 1, -1, -1}}, {{ 1, -1,  1}},
            {{ 1, -1,  1}}, {{-1, -1,  1}},
            {{-1, -1,  1}}, {{-1, -1, -1}},
            {{-1,  1, -1}}, {{ 1,  1, -1}},
            {{ 1,  1, -1}}, {{ 1,  1,  1}},
            {{ 1,  1,  1}}, {{-1,  1,  1}},
            {{-1,  1,  1}}, {{-1,  1, -1}},
            {{-1, -1, -1}}, {{-1,  1, -1}},
            {{ 1, -1, -1}}, {{ 1,  1, -1}},
            {{ 1, -1,  1}}, {{ 1,  1,  1}},
            {{-1, -1,  1}}, {{-1,  1,  1}},
        };

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(lineVertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        lineVertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), lineVertexBuffer_, 0, lineVertices, sizeof(lineVertices));

        WGPUBindGroupEntry bgEntry = {};
        bgEntry.binding = 0;
        bgEntry.buffer = uniformBuffer_;
        bgEntry.size = 64;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = lineBindGroupLayout;
        bgDesc.entryCount = 1;
        bgDesc.entries = &bgEntry;
        lineBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

        wgpuBindGroupLayoutRelease(lineBindGroupLayout);
    }
};

// =============================================================================
// ShowcaseDemo Implementation
// =============================================================================

ShowcaseDemo::ShowcaseDemo(mgfx::Context& ctx, mgfx::ResourceManager& resources)
    : ctx_(ctx), window_(ctx.windows()[0]), resources_(resources) {

    // Load all shaders (removed holographic)
    loadShader("neon_plasma", "res://neon_plasma.sksl");
    loadShader("star_nest", "res://star_nest.sksl");
    loadShader("metaballs", "res://metaballs.sksl");
    loadShader("mandelbrot", "res://mandelbrot.sksl");
    loadShader("plasma", "res://plasma.sksl");

    // Create post-process pipeline
    pipeline_ = mgfx::PostProcessPipeline::Create(
        window_->device(),
        window_->queue(),
        window_->pixelWidth(),
        window_->pixelHeight(),
        window_->surfaceFormat()
    );

    auto bloom = mgfx::createEffect("bloom");
    if (bloom) {
        bloom->setEnabled(false);
        auto* b = static_cast<mgfx::BloomPostEffect*>(bloom.get());
        b->threshold = 0.7f;
        b->intensity = 1.5f;
        b->blurPasses = 4;
        pipeline_->addEffect(std::move(bloom));
    }

    auto chromatic = mgfx::createEffect("chromatic");
    if (chromatic) {
        chromatic->setEnabled(false);
        auto* c = static_cast<mgfx::ChromaticAberrationEffect*>(chromatic.get());
        c->amount = 0.008f;
        pipeline_->addEffect(std::move(chromatic));
    }

    auto vignette = mgfx::createEffect("vignette");
    if (vignette) {
        vignette->setEnabled(false);
        auto* v = static_cast<mgfx::VignetteEffect*>(vignette.get());
        v->intensity = 0.6f;
        v->radius = 0.7f;
        v->softness = 0.5f;
        pipeline_->addEffect(std::move(vignette));
    }

    window_->setPostProcessPipeline(pipeline_.get());

    // Create 3D rendering resources
    cubeRenderer_ = std::make_unique<CubeRenderer>(ctx_, resources_, "res://webgpu.svg", 4);
    offscreen3D_ = mgfx::Offscreen3DTexture::Create(
        ctx_.device(), ctx_.queue(),
        512, 512,
        WGPUTextureFormat_BGRA8Unorm,
        true,  // with depth
        4      // 4x MSAA
    );

    // Set up scenes
    setupScenes();

    window_->setSkiaRenderCallback([this](SkCanvas* canvas) {
        onRender(canvas);
    });

    window_->setEventCallback([this](const mgfx::Event& event) {
        onEvent(event);
    });
}

ShowcaseDemo::~ShowcaseDemo() {
    // Detach pipeline before destruction (only if window is still valid)
    // Window may have been destroyed when user closed the window during ctx.run()
    const auto windows = ctx_.windows();
    if (std::find(windows.begin(), windows.end(), window_) != windows.end()) {
        window_->setPostProcessPipeline(nullptr);
    }
}

void ShowcaseDemo::loadShader(const std::string& name, const std::string& path) {
    auto result = resources_.loadShader(path);
    if (result.ok()) {
        shaders_[name] = std::move(*result);
        printf("Loaded shader: %s\n", name.c_str());
    } else {
        printf("Failed to load shader %s: %s\n", name.c_str(), result.error.c_str());
    }
}

void ShowcaseDemo::setupScenes() {
    scenes_.clear();

    // Scene 1: Neon Plasma (0-8s)
    scenes_.push_back({
        "Neon Plasma",
        "Runtime Shaders",
        "SkSL shader compilation at runtime",
        0.0f,
        8.0f,
        [this](SkCanvas* canvas, float localTime, float alpha) {
            if (shaders_.count("neon_plasma")) {
                renderShader(canvas, shaders_["neon_plasma"], localTime, alpha);
            }
        }
    });

    // Scene 2: Star Nest (8-16s)
    scenes_.push_back({
        "Star Nest",
        "SkSL Shaders",
        "GPU-accelerated procedural graphics",
        8.0f,
        8.0f,
        [this](SkCanvas* canvas, float localTime, float alpha) {
            if (shaders_.count("star_nest")) {
                renderShader(canvas, shaders_["star_nest"], localTime, alpha);
            }
        }
    });

    // Scene 3: Metaballs (16-24s)
    scenes_.push_back({
        "Metaballs",
        "Procedural Graphics",
        "Organic blob simulation",
        16.0f,
        8.0f,
        [this](SkCanvas* canvas, float localTime, float alpha) {
            if (shaders_.count("metaballs")) {
                renderShader(canvas, shaders_["metaballs"], localTime, alpha);
            }
        }
    });

    // Scene 4: 3D Rendering (24-32s)
    scenes_.push_back({
        "3D Cube",
        "WebGPU 3D",
        "Hardware-accelerated 3D rendering",
        24.0f,
        8.0f,
        [this](SkCanvas* canvas, float localTime, float alpha) {
            render3DScene(canvas, localTime, alpha);
        }
    });

    // Scene 5: Rich Text (32-42s)
    scenes_.push_back({
        "Rich Text",
        "Text & Typography",
        "Multi-font styled text rendering",
        32.0f,
        10.0f,
        [this](SkCanvas* canvas, float localTime, float alpha) {
            renderRichText(canvas, localTime, alpha);
        }
    });

    // Scene 6: Widget System (42-52s)
    scenes_.push_back({
        "Widgets",
        "Widget System",
        "Animated UI controls",
        42.0f,
        10.0f,
        [this](SkCanvas* canvas, float localTime, float alpha) {
            renderWidgets(canvas, localTime, alpha);
        }
    });

    // Scene 7: Canvas2D Graphics (52-62s)
    scenes_.push_back({
        "Canvas2D",
        "Canvas 2D API",
        "Vector graphics and gradients",
        52.0f,
        10.0f,
        [this](SkCanvas* canvas, float localTime, float alpha) {
            renderCanvas2D(canvas, localTime, alpha);
        }
    });

    // Scene 8: Mandelbrot (62-72s)
    scenes_.push_back({
        "Mandelbrot",
        "Fractal Mathematics",
        "Interactive fractal zoom",
        62.0f,
        10.0f,
        [this](SkCanvas* canvas, float localTime, float alpha) {
            if (shaders_.count("mandelbrot")) {
                renderShader(canvas, shaders_["mandelbrot"], localTime, alpha);
            }
        }
    });

    // Scene 9: Post-Processing Finale (72-82s)
    scenes_.push_back({
        "Post-Processing",
        "Post-Processing",
        "Bloom, vignette, and effects",
        72.0f,
        10.0f,
        [this](SkCanvas* canvas, float localTime, float alpha) {
            renderFinale(canvas, localTime, alpha);
        }
    });

    // Scene 10: Finale Montage (82-90s)
    scenes_.push_back({
        "Finale",
        "MGFX",
        "Multi-window WebGPU Graphics Framework",
        82.0f,
        8.0f,
        [this](SkCanvas* canvas, float localTime, float alpha) {
            // Quick montage cycling through highlights
            float cycle = fmodf(localTime, 3.0f);
            if (cycle < 1.0f) {
                if (shaders_.count("neon_plasma")) {
                    renderShader(canvas, shaders_["neon_plasma"], time_, alpha);
                }
            } else if (cycle < 2.0f) {
                render3DScene(canvas, time_, alpha);
            } else {
                if (shaders_.count("star_nest")) {
                    renderShader(canvas, shaders_["star_nest"], time_, alpha);
                }
            }
        }
    });
}

void ShowcaseDemo::renderShader(SkCanvas* canvas, mgfx::RuntimeShader& shader,
                                 float time, float alpha) {
    float width = static_cast<float>(window_->pixelWidth());
    float height = static_cast<float>(window_->pixelHeight());

    mgfx::UniformData uniforms;

    if (shader.findUniform("iResolution")) {
        auto* u = shader.findUniform("iResolution");
        if (u->type == mgfx::UniformType::Float2) {
            uniforms.set("iResolution", width, height);
        } else {
            uniforms.set("iResolution", width, height, 1.0f);
        }
    }

    if (shader.findUniform("iTime")) {
        uniforms.set("iTime", time);
    }
    if (shader.findUniform("uTime")) {
        uniforms.set("uTime", time);
    }

    float mouseX = width * 0.5f + width * 0.1f * sinf(time * 0.3f);
    float mouseY = height * 0.5f + height * 0.1f * cosf(time * 0.4f);
    if (shader.findUniform("iMouse")) {
        auto* u = shader.findUniform("iMouse");
        if (u->type == mgfx::UniformType::Float2) {
            uniforms.set("iMouse", mouseX, mouseY);
        } else {
            uniforms.set("iMouse", mouseX, mouseY, 0.0f, 0.0f);
        }
    }

    auto sk_shader = shader.makeShader(uniforms);
    if (sk_shader) {
        SkPaint paint;
        paint.setShader(sk_shader);
        paint.setAlpha(static_cast<U8CPU>(alpha * 255));
        canvas->drawRect(SkRect::MakeWH(width, height), paint);
    }
}

void ShowcaseDemo::render3DScene(SkCanvas* canvas, float time, float alpha) {
    float width = static_cast<float>(window_->pixelWidth());
    float height = static_cast<float>(window_->pixelHeight());

    // Draw dark gradient background
    SkPoint pts[2] = {{0, 0}, {0, height}};
    SkColor4f colors[] = {SkColor4f::FromColor(SkColorSetRGB(20, 30, 50)),
                          SkColor4f::FromColor(SkColorSetRGB(10, 15, 25))};
    SkPaint bgPaint;
    bgPaint.setShader(SkShaders::LinearGradient(pts, SkGradient({colors, SkTileMode::kClamp}, {})));
    bgPaint.setAlpha(static_cast<U8CPU>(alpha * 255));
    canvas->drawRect(SkRect::MakeWH(width, height), bgPaint);

    // Render 3D cube to offscreen texture
    int cubeSize = static_cast<int>(std::min(width, height) * 0.6f);
    if (offscreen3D_->width() != cubeSize || offscreen3D_->height() != cubeSize) {
        offscreen3D_->resize(cubeSize, cubeSize);
    }

    // Auto-rotating camera
    float angle = time * 0.5f;
    glm::vec3 eye = glm::vec3(
        4.0f * cosf(angle * 0.3f) * sinf(angle),
        2.0f + sinf(time * 0.5f),
        4.0f * cosf(angle * 0.3f) * cosf(angle)
    );
    glm::mat4 view = glm::lookAt(eye, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));

    offscreen3D_->render([&](WGPURenderPassEncoder encoder, int w, int h) {
        cubeRenderer_->render(encoder, w, h, time, view);
    }, 0.05f, 0.08f, 0.12f, 1.0f);

    // Composite 3D render to Skia canvas
    auto* recorder = window_->graphiteRecorder();
    if (recorder) {
        auto image = offscreen3D_->makeImage(recorder);
        if (image) {
            float x = (width - cubeSize) / 2.0f;
            float y = (height - cubeSize) / 2.0f;

            SkPaint imgPaint;
            imgPaint.setAlpha(static_cast<U8CPU>(alpha * 255));

            // Draw shadow
            SkPaint shadowPaint;
            shadowPaint.setColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 80), 0, 0, 0));
            float cubeSizeF = static_cast<float>(cubeSize);
            canvas->drawRRect(SkRRect::MakeRectXY(
                SkRect::MakeXYWH(x + 10, y + 10, cubeSizeF, cubeSizeF), 20, 20), shadowPaint);

            // Draw rounded rect background
            SkPaint framePaint;
            framePaint.setColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 255), 30, 40, 60));
            canvas->drawRRect(SkRRect::MakeRectXY(
                SkRect::MakeXYWH(x, y, cubeSizeF, cubeSizeF), 16, 16), framePaint);

            canvas->save();
            canvas->clipRRect(SkRRect::MakeRectXY(
                SkRect::MakeXYWH(x, y, cubeSizeF, cubeSizeF), 16, 16));
            canvas->drawImage(image, x, y, SkSamplingOptions(SkFilterMode::kLinear), &imgPaint);
            canvas->restore();
        }
    }
}

void ShowcaseDemo::renderRichText(SkCanvas* canvas, float time, float alpha) {
#ifdef MGFX_HAS_SKPARAGRAPH
    float width = static_cast<float>(window_->pixelWidth());
    float height = static_cast<float>(window_->pixelHeight());

    // Text is sized in pixel space; scale it by effectiveScale() so physical
    // text size stays consistent across DPI (matches the rest of the demos).
    const float scale = window_->effectiveScale();

    // Animated gradient background
    float gradAngle = time * 0.1f;
    SkPoint pts[2] = {
        {width * 0.5f + cosf(gradAngle) * width * 0.5f, 0},
        {width * 0.5f - cosf(gradAngle) * width * 0.5f, height}
    };
    SkColor4f colors[] = {
        SkColor4f::FromColor(SkColorSetRGB(20, 25, 40)),
        SkColor4f::FromColor(SkColorSetRGB(40, 30, 50)),
        SkColor4f::FromColor(SkColorSetRGB(25, 35, 45))
    };
    float pos[] = {0.0f, 0.5f, 1.0f};
    SkPaint bgPaint;
    bgPaint.setShader(SkShaders::LinearGradient(pts, SkGradient({colors, pos, SkTileMode::kClamp}, {})));
    bgPaint.setAlpha(static_cast<U8CPU>(alpha * 255));
    canvas->drawRect(SkRect::MakeWH(width, height), bgPaint);

    float contentWidth = width * 0.8f;
    float x = (width - contentWidth) / 2.0f;
    float y = height * 0.15f;

    // Animated fade-in for text blocks
    float fadeIn = std::clamp(time * 0.5f, 0.0f, 1.0f);
    float textAlpha = alpha * fadeIn;

    // Large title with gradient effect (simulated with multiple colors)
    {
        mgfx::ParagraphStyleConfig config;
        config.textAlign = mgfx::ParagraphAlign::Center;
        mgfx::ParagraphBuilder builder(config);

        mgfx::TextStyleSpan title;
        title.fontSize = 72.0f * scale;
        title.bold = true;
        title.color = SkColorSetARGB(static_cast<U8CPU>(textAlpha * 255), 255, 255, 255);
        builder.pushStyle(title);
        builder.addText("Rich Typography");
        builder.pop();

        auto para = builder.build();
        para->layout(contentWidth);
        para->paint(canvas, x, y);
        y += para->height() + 40 * scale;
    }

    // Multi-colored subtitle
    {
        mgfx::ParagraphStyleConfig config;
        config.textAlign = mgfx::ParagraphAlign::Center;
        mgfx::ParagraphBuilder builder(config);

        struct ColoredWord {
            const char* text;
            uint32_t color;
        };

        ColoredWord words[] = {
            {"Beautiful ", 0xFF64B5F6},  // Blue
            {"Multi-Style ", 0xFFFFB74D},  // Orange
            {"Text ", 0xFF81C784},  // Green
            {"Rendering", 0xFFE57373},  // Red
        };

        for (const auto& word : words) {
            mgfx::TextStyleSpan style;
            style.fontSize = 36.0f * scale;
            style.bold = true;
            style.color = (word.color & 0x00FFFFFF) | (static_cast<uint32_t>(textAlpha * 255) << 24);
            builder.pushStyle(style);
            builder.addText(word.text);
            builder.pop();
        }

        auto para = builder.build();
        para->layout(contentWidth);
        para->paint(canvas, x, y);
        y += para->height() + 60 * scale;
    }

    // Feature list with different styles
    float listFade = std::clamp((time - 1.0f) * 0.5f, 0.0f, 1.0f);
    float listAlpha = alpha * listFade;

    struct Feature {
        const char* icon;
        const char* title;
        const char* desc;
    };

    Feature features[] = {
        {"\xE2\x9C\x93", "Multiple Fonts", "System and custom typefaces"},
        {"\xE2\x9C\x93", "Rich Styling", "Bold, italic, colors, decorations"},
        {"\xE2\x9C\x93", "Unicode Support", "Full emoji and international text"},
        {"\xE2\x9C\x93", "Text Layout", "Alignment, wrapping, truncation"},
    };

    for (size_t i = 0; i < 4; i++) {
        float itemFade = std::clamp((time - 1.5f - i * 0.3f) * 2.0f, 0.0f, 1.0f);
        float itemAlpha = listAlpha * itemFade;

        mgfx::ParagraphBuilder builder;

        mgfx::TextStyleSpan checkStyle;
        checkStyle.fontSize = 28.0f * scale;
        checkStyle.color = SkColorSetARGB(static_cast<U8CPU>(itemAlpha * 255), 129, 199, 132);
        builder.pushStyle(checkStyle);
        builder.addText(features[i].icon);
        builder.addText("  ");
        builder.pop();

        mgfx::TextStyleSpan titleStyle;
        titleStyle.fontSize = 28.0f * scale;
        titleStyle.bold = true;
        titleStyle.color = SkColorSetARGB(static_cast<U8CPU>(itemAlpha * 255), 255, 255, 255);
        builder.pushStyle(titleStyle);
        builder.addText(features[i].title);
        builder.addText(" - ");
        builder.pop();

        mgfx::TextStyleSpan descStyle;
        descStyle.fontSize = 24.0f * scale;
        descStyle.color = SkColorSetARGB(static_cast<U8CPU>(itemAlpha * 200), 200, 200, 200);
        builder.pushStyle(descStyle);
        builder.addText(features[i].desc);
        builder.pop();

        auto para = builder.build();
        para->layout(contentWidth);
        para->paint(canvas, x, y);
        y += para->height() + 20 * scale;
    }
#else
    (void)canvas;
    (void)time;
    (void)alpha;
#endif
}

void ShowcaseDemo::renderWidgets(SkCanvas* canvas, float time, float alpha) {
    float width = static_cast<float>(window_->pixelWidth());
    float height = static_cast<float>(window_->pixelHeight());

    // Dark gradient background
    SkPoint pts[2] = {{0, 0}, {width, height}};
    SkColor4f colors[] = {SkColor4f::FromColor(SkColorSetRGB(25, 30, 40)),
                          SkColor4f::FromColor(SkColorSetRGB(35, 25, 45))};
    SkPaint bgPaint;
    bgPaint.setShader(SkShaders::LinearGradient(pts, SkGradient({colors, SkTileMode::kClamp}, {})));
    bgPaint.setAlpha(static_cast<U8CPU>(alpha * 255));
    canvas->drawRect(SkRect::MakeWH(width, height), bgPaint);

    // Draw animated knobs
    float knobRadius = 60.0f;
    float knobSpacing = 180.0f;
    float knobY = height * 0.35f;
    float startX = (width - knobSpacing * 3) / 2.0f + knobRadius;

    SkPaint knobPaint;
    knobPaint.setAntiAlias(true);

    for (int i = 0; i < 4; i++) {
        float x = startX + i * knobSpacing;
        float knobValue = 0.5f + 0.5f * sinf(time * (0.8f + i * 0.2f) + i * 0.5f);

        // Outer ring
        knobPaint.setStyle(SkPaint::kStroke_Style);
        knobPaint.setStrokeWidth(4);
        knobPaint.setColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 100), 100, 100, 100));
        canvas->drawCircle(x, knobY, knobRadius, knobPaint);

        // Value arc
        float startAngle = 135.0f;
        float sweepAngle = 270.0f * knobValue;

        SkColor4f arcColors[] = {
            SkColor4f::FromColor(SkColorSetRGB(100, 200, 255)),
            SkColor4f::FromColor(SkColorSetRGB(255, 150, 100))
        };
        SkPoint arcPts[2] = {{x - knobRadius, knobY}, {x + knobRadius, knobY}};
        knobPaint.setShader(SkShaders::LinearGradient(arcPts, SkGradient({arcColors, SkTileMode::kClamp}, {})));
        knobPaint.setAlpha(static_cast<U8CPU>(alpha * 255));
        knobPaint.setStrokeWidth(8);
        knobPaint.setStrokeCap(SkPaint::kRound_Cap);
        canvas->drawArc(SkRect::MakeXYWH(x - knobRadius, knobY - knobRadius,
                        knobRadius * 2, knobRadius * 2),
                        startAngle, sweepAngle, false, knobPaint);
        knobPaint.setShader(nullptr);

        // Indicator dot
        float indicatorAngle = (startAngle + sweepAngle) * static_cast<float>(M_PI) / 180.0f;
        float dotX = x + cosf(indicatorAngle) * (knobRadius - 15);
        float dotY = knobY + sinf(indicatorAngle) * (knobRadius - 15);
        knobPaint.setStyle(SkPaint::kFill_Style);
        knobPaint.setColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 255), 255, 255, 255));
        canvas->drawCircle(dotX, dotY, 6, knobPaint);

        // Center circle
        knobPaint.setColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 255), 50, 55, 65));
        canvas->drawCircle(x, knobY, knobRadius * 0.5f, knobPaint);
    }

    // Draw animated sliders
    float sliderY = height * 0.6f;
    float sliderWidth = 150.0f;
    float sliderHeight = 8.0f;
    float sliderSpacing = 200.0f;
    float sliderStartX = (width - sliderSpacing * 3) / 2.0f;

    for (int i = 0; i < 4; i++) {
        float x = sliderStartX + i * sliderSpacing;
        float sliderValue = 0.5f + 0.5f * sinf(time * 1.2f + i * 0.7f);

        // Track
        SkRRect track = SkRRect::MakeRectXY(
            SkRect::MakeXYWH(x, sliderY - sliderHeight/2, sliderWidth, sliderHeight),
            4, 4);
        knobPaint.setColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 150), 60, 60, 70));
        canvas->drawRRect(track, knobPaint);

        // Fill
        SkRRect fill = SkRRect::MakeRectXY(
            SkRect::MakeXYWH(x, sliderY - sliderHeight/2, sliderWidth * sliderValue, sliderHeight),
            4, 4);
        SkColor4f fillColors[] = {SkColor4f::FromColor(SkColorSetRGB(80, 180, 220)),
                                  SkColor4f::FromColor(SkColorSetRGB(180, 120, 220))};
        SkPoint fillPts[2] = {{x, sliderY}, {x + sliderWidth, sliderY}};
        knobPaint.setShader(SkShaders::LinearGradient(fillPts, SkGradient({fillColors, SkTileMode::kClamp}, {})));
        knobPaint.setAlpha(static_cast<U8CPU>(alpha * 255));
        canvas->drawRRect(fill, knobPaint);
        knobPaint.setShader(nullptr);

        // Thumb
        float thumbX = x + sliderWidth * sliderValue;
        knobPaint.setColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 255), 255, 255, 255));
        canvas->drawCircle(thumbX, sliderY, 12, knobPaint);
    }

    // Draw toggle switches
    float switchY = height * 0.8f;
    float switchWidth = 50.0f;
    float switchHeight = 28.0f;
    float switchSpacing = 120.0f;
    float switchStartX = (width - switchSpacing * 5) / 2.0f;

    for (int i = 0; i < 6; i++) {
        float x = switchStartX + i * switchSpacing;
        bool isOn = sinf(time * 0.5f + i * 1.0f) > 0;
        float toggleProgress = isOn ? 1.0f : 0.0f;

        // Smooth animation
        float animPhase = fmodf(time * 0.5f + i * 1.0f, static_cast<float>(M_PI) * 2.0f);
        if (animPhase > static_cast<float>(M_PI)) {
            toggleProgress = 1.0f - (animPhase - static_cast<float>(M_PI)) / static_cast<float>(M_PI);
        } else {
            toggleProgress = animPhase / static_cast<float>(M_PI);
        }
        toggleProgress = std::clamp(toggleProgress * 2.0f - 0.5f, 0.0f, 1.0f);

        // Track
        SkRRect switchTrack = SkRRect::MakeRectXY(
            SkRect::MakeXYWH(x, switchY - switchHeight/2, switchWidth, switchHeight),
            switchHeight/2, switchHeight/2);

        uint8_t r = static_cast<uint8_t>(60 + (80 - 60) * toggleProgress);
        uint8_t g = static_cast<uint8_t>(60 + (180 - 60) * toggleProgress);
        uint8_t b = static_cast<uint8_t>(70 + (130 - 70) * toggleProgress);
        knobPaint.setColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 255), r, g, b));
        canvas->drawRRect(switchTrack, knobPaint);

        // Thumb
        float thumbOffset = (switchWidth - switchHeight) * toggleProgress;
        knobPaint.setColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 255), 255, 255, 255));
        canvas->drawCircle(x + switchHeight/2 + thumbOffset, switchY, switchHeight/2 - 3, knobPaint);
    }
}

void ShowcaseDemo::renderCanvas2D(SkCanvas* canvas, float time, float alpha) {
    float width = static_cast<float>(window_->pixelWidth());
    float height = static_cast<float>(window_->pixelHeight());

    // Animated gradient background
    float gradAngle = time * 0.2f;
    SkPoint pts[2] = {
        {width * 0.5f + cosf(gradAngle) * width * 0.5f,
         height * 0.5f + sinf(gradAngle) * height * 0.5f},
        {width * 0.5f - cosf(gradAngle) * width * 0.5f,
         height * 0.5f - sinf(gradAngle) * height * 0.5f}
    };
    SkColor4f colors[] = {
        SkColor4f::FromColor(SkColorSetRGB(20, 40, 80)),
        SkColor4f::FromColor(SkColorSetRGB(80, 20, 60)),
        SkColor4f::FromColor(SkColorSetRGB(20, 60, 40)),
    };
    float pos[] = {0.0f, 0.5f, 1.0f};

    SkPaint bgPaint;
    bgPaint.setShader(SkShaders::LinearGradient(pts, SkGradient({colors, pos, SkTileMode::kClamp}, {})));
    bgPaint.setAlpha(static_cast<U8CPU>(alpha * 255));
    canvas->drawRect(SkRect::MakeWH(width, height), bgPaint);

    SkPaint shapePaint;
    shapePaint.setAntiAlias(true);

    canvas->save();
    canvas->translate(width * 0.5f, height * 0.5f);

    // Outer ring of circles
    for (int i = 0; i < 8; i++) {
        float angle = static_cast<float>(i) * static_cast<float>(M_PI) * 0.25f + time * 0.5f;
        float radius = height * 0.3f;
        float x = cosf(angle) * radius;
        float y = sinf(angle) * radius;
        float size = 40.0f + 20.0f * sinf(time * 2.0f + static_cast<float>(i));

        SkPoint center = {x, y};
        SkColor4f circleColors[] = {
            SkColor4f::FromColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 200), 255, 200, 100)),
            SkColor4f::FromColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 100), 255, 100, 50)),
            SkColor4f::FromColor(SkColorSetARGB(0, 200, 50, 0))
        };
        float circlePos[] = {0.0f, 0.5f, 1.0f};
        shapePaint.setShader(SkShaders::RadialGradient(
            center, size, SkGradient({circleColors, circlePos, SkTileMode::kClamp}, {})));
        canvas->drawCircle(x, y, size, shapePaint);
    }

    // Inner rotating squares
    for (int i = 0; i < 5; i++) {
        float angle = time + static_cast<float>(i) * static_cast<float>(M_PI) * 0.4f;
        float dist = height * 0.15f;
        float x = cosf(angle) * dist;
        float y = sinf(angle) * dist;
        float size = 30.0f + 15.0f * sinf(time * 3.0f + static_cast<float>(i));

        canvas->save();
        canvas->translate(x, y);
        canvas->rotate(angle * 180.0f / static_cast<float>(M_PI) * 2.0f);

        SkColor4f sqColors[] = {
            SkColor4f::FromColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 255), 100, 200, 255)),
            SkColor4f::FromColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 255), 255, 100, 200)),
            SkColor4f::FromColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 255), 100, 255, 150)),
            SkColor4f::FromColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 255), 100, 200, 255)),
        };
        shapePaint.setShader(SkShaders::SweepGradient({0, 0}, SkGradient({sqColors, SkTileMode::kClamp}, {})));

        SkRRect rrect;
        rrect.setRectXY(SkRect::MakeXYWH(-size/2, -size/2, size, size), 8, 8);
        canvas->drawRRect(rrect, shapePaint);

        canvas->restore();
    }

    // Central pulsing star
    float starSize = 80.0f + 30.0f * sinf(time * 2.0f);
    SkPathBuilder starBuilder;
    for (int i = 0; i < 6; i++) {
        float angle = static_cast<float>(i) * static_cast<float>(M_PI) / 3.0f - static_cast<float>(M_PI) / 2.0f;
        float r = (i % 2 == 0) ? starSize : starSize * 0.5f;
        float px = cosf(angle) * r;
        float py = sinf(angle) * r;
        if (i == 0) {
            starBuilder.moveTo(px, py);
        } else {
            starBuilder.lineTo(px, py);
        }
    }
    starBuilder.close();
    SkPath starPath = starBuilder.detach();

    canvas->save();
    canvas->rotate(time * 30.0f);

    SkColor4f starColors[] = {
        SkColor4f::FromColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 255), 255, 255, 255)),
        SkColor4f::FromColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 200), 255, 220, 150)),
        SkColor4f::FromColor(SkColorSetARGB(static_cast<U8CPU>(alpha * 100), 255, 150, 50))
    };
    float starPos[] = {0.0f, 0.3f, 1.0f};
    shapePaint.setShader(SkShaders::RadialGradient(
        {0, 0}, starSize, SkGradient({starColors, starPos, SkTileMode::kClamp}, {})));
    canvas->drawPath(starPath, shapePaint);

    canvas->restore();
    canvas->restore();
}

void ShowcaseDemo::renderFinale(SkCanvas* canvas, float time, float alpha) {
    // Progressive effect activation
    if (time > 2.0f) {
        if (auto* vignette = pipeline_->getEffect("vignette")) {
            vignette->setEnabled(true);
        }
    }
    if (time > 4.0f) {
        if (auto* bloom = pipeline_->getEffect("bloom")) {
            bloom->setEnabled(true);
        }
    }
    if (time > 6.0f) {
        if (auto* chromatic = pipeline_->getEffect("chromatic")) {
            chromatic->setEnabled(true);
        }
    }

    // Render plasma with effects
    if (shaders_.count("plasma")) {
        renderShader(canvas, shaders_["plasma"], time_, alpha);
    }
}

void ShowcaseDemo::drawSceneTitle(SkCanvas* canvas, const std::string& title,
                                   const std::string& subtitle, float alpha, float localTime) {
    if (alpha <= 0.0f) return;

    float width = static_cast<float>(window_->pixelWidth());
    float height = static_cast<float>(window_->pixelHeight());

    // The scene is drawn in pixel space, so scale text and layout metrics by
    // effectiveScale() to keep physical text size consistent across DPI.
    const float scale = window_->effectiveScale();

    // Title animation: fade in for 0.5s, hold 2s, fade out 0.5s
    float titleAlpha = 0.0f;
    if (localTime < 0.5f) {
        titleAlpha = localTime / 0.5f;
    } else if (localTime < 2.5f) {
        titleAlpha = 1.0f;
    } else if (localTime < 3.0f) {
        titleAlpha = 1.0f - (localTime - 2.5f) / 0.5f;
    }
    titleAlpha = std::clamp(titleAlpha * alpha, 0.0f, 1.0f);

    if (titleAlpha <= 0.0f) return;

    // Get font manager for text rendering
    auto fontMgr = mgfx::getFontManager();
    if (!fontMgr) return;

    // Measure text
    SkFont titleFont(fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Bold()), 48 * scale);
    SkFont subtitleFont(fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal()), 24 * scale);

    SkRect titleBounds, subtitleBounds;
    titleFont.measureText(title.c_str(), title.size(), SkTextEncoding::kUTF8, &titleBounds);
    subtitleFont.measureText(subtitle.c_str(), subtitle.size(), SkTextEncoding::kUTF8, &subtitleBounds);

    // Position at bottom center
    float padding = 30.0f * scale;
    float pillWidth = std::max(titleBounds.width(), subtitleBounds.width()) + padding * 2;
    float pillHeight = titleBounds.height() + subtitleBounds.height() + padding * 2 + 10 * scale;
    float pillX = (width - pillWidth) / 2.0f;
    float pillY = height - pillHeight - 60.0f * scale;

    // Draw semi-transparent background pill
    SkPaint pillPaint;
    pillPaint.setAntiAlias(true);
    pillPaint.setColor(SkColorSetARGB(static_cast<U8CPU>(titleAlpha * 180), 0, 0, 0));
    canvas->drawRRect(SkRRect::MakeRectXY(
        SkRect::MakeXYWH(pillX, pillY, pillWidth, pillHeight), 16 * scale, 16 * scale), pillPaint);

    // Draw title
    SkPaint textPaint;
    textPaint.setAntiAlias(true);
    textPaint.setColor(SkColorSetARGB(static_cast<U8CPU>(titleAlpha * 255), 255, 255, 255));

    float textX = pillX + (pillWidth - titleBounds.width()) / 2.0f;
    float textY = pillY + padding - titleBounds.top();
    canvas->drawString(title.c_str(), textX, textY, titleFont, textPaint);

    // Draw subtitle
    textPaint.setColor(SkColorSetARGB(static_cast<U8CPU>(titleAlpha * 200), 180, 180, 180));
    textX = pillX + (pillWidth - subtitleBounds.width()) / 2.0f;
    textY = pillY + padding + titleBounds.height() + 10 * scale - subtitleBounds.top();
    canvas->drawString(subtitle.c_str(), textX, textY, subtitleFont, textPaint);
}

void ShowcaseDemo::onRender(SkCanvas* canvas) {
    time_ += 1.0f / 60.0f;
    window_->setPostProcessTime(time_);

    canvas->clear(SK_ColorBLACK);

    // Disable post-processing by default
    if (auto* bloom = pipeline_->getEffect("bloom")) {
        bloom->setEnabled(false);
    }
    if (auto* chromatic = pipeline_->getEffect("chromatic")) {
        chromatic->setEnabled(false);
    }
    if (auto* vignette = pipeline_->getEffect("vignette")) {
        vignette->setEnabled(false);
    }

    // Track active scene for title overlay
    Scene* activeScene = nullptr;
    float activeLocalTime = 0.0f;
    float activeAlpha = 0.0f;

    // Find active scenes and render with crossfade
    for (size_t i = 0; i < scenes_.size(); i++) {
        auto& scene = scenes_[i];
        float sceneEnd = scene.startTime + scene.duration;

        if (time_ < scene.startTime - fadeTime_) continue;
        if (time_ > sceneEnd + fadeTime_) continue;

        float sceneAlpha = 1.0f;
        if (time_ < scene.startTime) {
            sceneAlpha = (time_ - (scene.startTime - fadeTime_)) / fadeTime_;
        } else if (time_ > sceneEnd - fadeTime_) {
            sceneAlpha = 1.0f - (time_ - (sceneEnd - fadeTime_)) / fadeTime_;
        }
        sceneAlpha = std::clamp(sceneAlpha, 0.0f, 1.0f);

        float localTime = time_ - scene.startTime;

        canvas->save();
        scene.render(canvas, localTime, sceneAlpha);
        canvas->restore();

        // Track the most visible scene for title
        if (sceneAlpha > activeAlpha) {
            activeScene = &scene;
            activeLocalTime = localTime;
            activeAlpha = sceneAlpha;
        }
    }

    // Draw title overlay for active scene
    if (activeScene && !activeScene->title.empty()) {
        drawSceneTitle(canvas, activeScene->title, activeScene->subtitle,
                       activeAlpha, activeLocalTime);
    }
}

void ShowcaseDemo::onEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::Quit:
        case mgfx::Event::Type::WindowCloseRequested:
            shouldClose_ = true;
            break;

        case mgfx::Event::Type::KeyDown:
            if (event.key.keycode == SDLK_ESCAPE) {
                shouldClose_ = true;
            }
            break;

        default:
            break;
    }
}
