// Offscreen 3D to Skia Example
//
// Demonstrates rendering 3D content with WebGPU to an offscreen texture,
// then compositing it into a Skia canvas as an image.
//
// This technique enables:
// - 3D views embedded in 2D UIs
// - Multiple 3D viewports in a single window
// - Post-processing 3D content with Skia effects
// - Mixing 3D and 2D content freely

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_graphite.h>
#include <mgfx/mgfx_offscreen3d.h>
#include <mgfx/mgfx_paragraph.h>
#include <mgfx/mgfx_resources.h>
#include <mgfx/mgfx_svg.h>
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkFont.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRRect.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkSurface.h"
#include "include/effects/SkGradient.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

// Helper for WGPUStringView (Dawn API)
static inline WGPUStringView toStringView(const char* s) {
    return {s, s ? strlen(s) : 0};
}

// Orbit camera using spherical coordinates
struct OrbitCamera {
    // Spherical coordinates
    float azimuth = 0.0f;      // Horizontal angle (radians)
    float elevation = 0.3f;    // Vertical angle (radians)
    float distance = 4.0f;     // Distance from target
    glm::vec3 target{0.0f};    // Look-at target

    // Mouse drag state
    bool isDragging = false;
    float lastMouseX = 0.0f;
    float lastMouseY = 0.0f;

    // Sensitivity and limits
    static constexpr float rotationSensitivity = 0.01f;
    static constexpr float zoomSensitivity = 0.3f;
    static constexpr float minDistance = 2.0f;
    static constexpr float maxDistance = 20.0f;
    static constexpr float minElevation = -1.4f;  // ~-80 degrees
    static constexpr float maxElevation = 1.4f;   // ~+80 degrees

    glm::vec3 getEyePosition() const {
        return target + glm::vec3(
            distance * cosf(elevation) * sinf(azimuth),
            distance * sinf(elevation),
            distance * cosf(elevation) * cosf(azimuth)
        );
    }

    glm::mat4 getViewMatrix() const {
        return glm::lookAt(getEyePosition(), target, glm::vec3(0.0f, 1.0f, 0.0f));
    }

    void onMouseDown(float x, float y, uint8_t button) {
        if (button == 1) {  // Left button
            isDragging = true;
            lastMouseX = x;
            lastMouseY = y;
        }
    }

    void onMouseUp(uint8_t button) {
        if (button == 1) {
            isDragging = false;
        }
    }

    void onMouseMotion(float x, float y) {
        if (isDragging) {
            float deltaX = x - lastMouseX;
            float deltaY = y - lastMouseY;

            azimuth -= deltaX * rotationSensitivity;
            elevation += deltaY * rotationSensitivity;

            // Clamp elevation to avoid gimbal lock
            elevation = std::clamp(elevation, minElevation, maxElevation);

            lastMouseX = x;
            lastMouseY = y;
        }
    }

    void onScroll(float deltaY) {
        distance -= deltaY * zoomSensitivity;
        distance = std::clamp(distance, minDistance, maxDistance);
    }
};

// Draw the Skia logo (from skia_demo.cpp)
static void drawSkiaLogo(SkCanvas* canvas, float scale = 1.0f) {
    canvas->save();
    canvas->scale(scale, scale);

    const SkColor rgb[] = {0xFFE94037, 0xFF70BF4F, 0xFF465BA6};
    const SkColor lettering = 0xFF292929;
    const SkColor4f lineColors[2] = {SkColor4f::FromColor(0x30565656),
                                     SkColor4f::FromColor(0xFF565656)};
    SkPaint p;
    p.setAntiAlias(true);

    canvas->scale(0.363f, 0.363f);

    p.setColor(rgb[1]);
    canvas->drawRect({326.0f, 82.25f, 343.9f, 249.2f}, p);
    p.setColor(rgb[0]);
    canvas->drawRect({310.2f, 82.25f, 327.0f, 249.2f}, p);
    p.setColor(rgb[2]);
    canvas->drawRect({342.9f, 82.25f, 358.87f, 249.2f}, p);

    p.setColor(lettering);
    canvas->drawCircle(335.355f, 45.965f, 29.25f, p);

    // Build 'S' path
    SkPathBuilder sBuilder;
    sBuilder.moveTo(34.63f, 100.63f);
    sBuilder.cubicTo(44.38f, 88.57f, 59.87f, 82.86f, 74.88f, 81.2f);
    sBuilder.cubicTo(97.4f, 78.5f, 120.27f, 83.25f, 140.87f, 92.37f);
    sBuilder.lineTo(127.12f, 127.14f);
    sBuilder.cubicTo(113.55f, 121.16f, 99.04f, 115.9f, 83.98f, 116.56f);
    sBuilder.cubicTo(78.86f, 116.75f, 72.88f, 118.54f, 70.71f, 123.69f);
    sBuilder.cubicTo(68.62f, 128.43f, 71.52f, 133.68f, 75.58f, 136.27f);
    sBuilder.cubicTo(91.49f, 146.66f, 110.67f, 151.38f, 125.46f, 163.6f);
    sBuilder.cubicTo(132.35f, 169.11f, 137.33f, 176.9f, 139.36f, 185.49f);
    sBuilder.cubicTo(142.55f, 199.14f, 140.94f, 214.31f, 133.13f, 226.17f);
    sBuilder.cubicTo(126.23f, 236.96f, 114.82f, 244.16f, 102.75f, 247.89f);
    sBuilder.cubicTo(87.95f, 252.51f, 72.16f, 252.21f, 56.88f, 250.78f);
    sBuilder.cubicTo(45.54f, 249.72f, 34.64f, 246.05f, 24.32f, 241.36f);
    sBuilder.lineTo(24.25f, 201.1f);
    sBuilder.cubicTo(38.23f, 208.15f, 53.37f, 213.15f, 68.98f, 214.75f);
    sBuilder.cubicTo(75.42f, 215.25f, 82.17f, 215.63f, 88.31f, 213.27f);
    sBuilder.cubicTo(92.84f, 211.53f, 96.4f, 206.93f, 95.86f, 201.93f);
    sBuilder.cubicTo(95.64f, 196.77f, 91.1f, 193.38f, 87.03f, 190.99f);
    sBuilder.cubicTo(71.96f, 182.67f, 54.94f, 177.66f, 41.5f, 166.57f);
    sBuilder.cubicTo(33.19f, 159.73f, 27.51f, 149.8f, 26.1f, 139.11f);
    sBuilder.cubicTo(24.09f, 125.88f, 25.91f, 111.25f, 34.63f, 100.63f);
    canvas->drawPath(sBuilder.detach(), p);

    // Build 'K' path
    SkPathBuilder kBuilder;
    kBuilder.moveTo(160.82f, 82.85f);
    kBuilder.lineTo(206.05f, 82.85f);
    kBuilder.lineTo(206.05f, 155.15f);
    kBuilder.lineTo(254.83f, 82.84f);
    kBuilder.lineTo(304.01f, 82.85f);
    kBuilder.lineTo(251.52f, 157.27f);
    kBuilder.lineTo(303.09f, 249.42f);
    kBuilder.lineTo(252.28f, 249.4f);
    kBuilder.lineTo(219.18f, 185.75f);
    kBuilder.lineTo(206.23f, 193.45f);
    kBuilder.lineTo(206.05f, 249.42f);
    kBuilder.lineTo(160.82f, 249.42f);
    kBuilder.lineTo(160.82f, 82.85f);
    canvas->drawPath(kBuilder.detach(), p);

    // Build 'A' path
    SkPathBuilder aBuilder;
    aBuilder.moveTo(426.45f, 218.16f);
    aBuilder.lineTo(480.705f, 218.16f);
    aBuilder.lineTo(489.31f, 249.4f);
    aBuilder.lineTo(538.54f, 249.42f);
    aBuilder.lineTo(483.56f, 82.18f);
    aBuilder.lineTo(423.43f, 82.17f);
    aBuilder.lineTo(369.13f, 249.42f);
    aBuilder.lineTo(418.5f, 249.47f);
    aBuilder.lineTo(453.75f, 109.83f);
    aBuilder.lineTo(471.77f, 181.28f);
    aBuilder.lineTo(430.5f, 181.28f);
    canvas->drawPath(aBuilder.detach(), p);

    // Build triangle path
    SkPathBuilder triBuilder;
    triBuilder.moveTo(362.64f, 257.32f);
    triBuilder.lineTo(335.292f, 293.392f);
    triBuilder.lineTo(307.8f, 257.48f);
    triBuilder.lineTo(362.64f, 257.32f);
    p.setColor(lettering);
    canvas->drawPath(triBuilder.detach(), p);

    // line with gradient
    const SkPoint pts[2] = {{160.0f, 290.0f}, {341.0f, 290.0f}};
    p.setShader(SkShaders::LinearGradient(pts, SkGradient({lineColors, SkTileMode::kClamp}, {})));
    SkRRect rrect;
    rrect.setRectXY({138.0f, 291.0f, 341.0f, 300.0f}, 25.0f, 5.0f);
    canvas->drawRRect(rrect, p);

    canvas->restore();
}

// 3D Cube Renderer using WebGPU with SVG texture
class CubeRenderer {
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
        // Line rendering resources
        if (linePipeline_) wgpuRenderPipelineRelease(linePipeline_);
        if (lineShaderModule_) wgpuShaderModuleRelease(lineShaderModule_);
        if (lineVertexBuffer_) wgpuBufferRelease(lineVertexBuffer_);
        if (lineBindGroup_) wgpuBindGroupRelease(lineBindGroup_);
    }

    void render(WGPURenderPassEncoder encoder, int width, int height,
                 float angle, const glm::mat4& view) {
        updateUniforms(width, height, angle, view);

        // Draw textured cube faces
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0, sizeof(Vertex) * 36);
        wgpuRenderPassEncoderDraw(encoder, 36, 1, 0, 0);

        // Draw wireframe edges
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

    // Line rendering resources
    WGPUShaderModule lineShaderModule_ = nullptr;
    WGPURenderPipeline linePipeline_ = nullptr;
    WGPUBuffer lineVertexBuffer_ = nullptr;
    WGPUBindGroup lineBindGroup_ = nullptr;

    void createTexture(std::string_view svgPath) {
        WGPUDevice device = ctx_.device();

        // Load SVG using ResourceManager
        auto svgDoc = resources_.loadSVG(svgPath);


        // Create a Skia raster surface to render the SVG
        // Use BGRA which is Skia's native format on most platforms
        SkImageInfo imageInfo = SkImageInfo::Make(
            textureSize_, textureSize_,
            kBGRA_8888_SkColorType, kPremul_SkAlphaType);
        auto surface = SkSurfaces::Raster(imageInfo);
        SkCanvas* canvas = surface->getCanvas();

        // Clear with transparent background
        canvas->clear(SK_ColorTRANSPARENT);

        // Render SVG scaled to fit the texture
        if (svgDoc) {
            float svgWidth = svgDoc.intrinsicWidth();
            float svgHeight = svgDoc.intrinsicHeight();
            if (svgWidth > 0 && svgHeight > 0) {
                // Scale to fit while maintaining aspect ratio
                float scale = std::min(static_cast<float>(textureSize_) / svgWidth,
                                       static_cast<float>(textureSize_) / svgHeight);
                // Center the SVG
                float offsetX = (textureSize_ - svgWidth * scale) / 2.0f;
                float offsetY = (textureSize_ - svgHeight * scale) / 2.0f;
                canvas->save();
                canvas->translate(offsetX, offsetY);
                canvas->scale(scale, scale);
                svgDoc.render(canvas);
                canvas->restore();
            }
        }

        // Get pixel data
        SkPixmap pixmap;
        surface->peekPixels(&pixmap);

        // Create WebGPU texture
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {static_cast<uint32_t>(textureSize_),
                        static_cast<uint32_t>(textureSize_), 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_BGRA8Unorm;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        texture_ = wgpuDeviceCreateTexture(device, &texDesc);

        // Upload pixel data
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

        // Create texture view
        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_BGRA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        textureView_ = wgpuTextureCreateView(texture_, &viewDesc);

        // Create sampler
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
        // Model matrix: rotate the cube
        glm::mat4 model = glm::mat4(1.0f);
        model = glm::rotate(model, angle * 0.7f, glm::vec3(1.0f, 0.0f, 0.0f));
        model = glm::rotate(model, angle, glm::vec3(0.0f, 1.0f, 0.0f));

        // Projection matrix
        float aspect = static_cast<float>(width) / static_cast<float>(height);
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);

        // MVP matrix
        glm::mat4 mvp = proj * view * model;

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, glm::value_ptr(mvp), 64);
    }

    void createResources() {
        WGPUDevice device = ctx_.device();

        // Shader with texture sampling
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

        // Bind group layout with uniform, texture, and sampler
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

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex attributes: position + uv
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

        // Use BGRA8Unorm to match the offscreen texture format
        // Enable alpha blending for transparent texture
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

        // Depth stencil state for 3D rendering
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

        // Cube vertices with UV coordinates (same texture on each face)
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

        // Bind group with uniform buffer, texture, and sampler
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

        // Create line rendering resources
        createLineResources();
    }

    void createLineResources() {
        WGPUDevice device = ctx_.device();

        // Simple line shader (solid color)
        const char* lineShaderSource = R"(
struct Uniforms { mvp: mat4x4f }
@group(0) @binding(0) var<uniform> uniforms: Uniforms;

@vertex
fn vs_main(@location(0) position: vec3f) -> @builtin(position) vec4f {
    return uniforms.mvp * vec4f(position, 1.0);
}

@fragment
fn fs_main() -> @location(0) vec4f {
    return vec4f(1.0, 1.0, 1.0, 1.0);  // White wireframe
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(lineShaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Line Shader");
        lineShaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout for lines (just uniform buffer)
        WGPUBindGroupLayoutEntry bglEntry = {};
        bglEntry.binding = 0;
        bglEntry.visibility = WGPUShaderStage_Vertex;
        bglEntry.buffer.type = WGPUBufferBindingType_Uniform;
        bglEntry.buffer.minBindingSize = 64;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 1;
        bglDesc.entries = &bglEntry;
        WGPUBindGroupLayout lineBindGroupLayout = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &lineBindGroupLayout;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex attribute (just position)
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
        depthState.depthCompare = WGPUCompareFunction_LessEqual;  // LessEqual to draw on top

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

        // 12 edges of the cube (24 vertices for LineList)
        // Cube vertices: 0=(-1,-1,-1), 1=(1,-1,-1), 2=(1,1,-1), 3=(-1,1,-1)
        //                4=(-1,-1,1),  5=(1,-1,1),  6=(1,1,1),  7=(-1,1,1)
        static const LineVertex lineVertices[] = {
            // Bottom face edges
            {{-1, -1, -1}}, {{ 1, -1, -1}},  // 0-1
            {{ 1, -1, -1}}, {{ 1, -1,  1}},  // 1-5
            {{ 1, -1,  1}}, {{-1, -1,  1}},  // 5-4
            {{-1, -1,  1}}, {{-1, -1, -1}},  // 4-0
            // Top face edges
            {{-1,  1, -1}}, {{ 1,  1, -1}},  // 3-2
            {{ 1,  1, -1}}, {{ 1,  1,  1}},  // 2-6
            {{ 1,  1,  1}}, {{-1,  1,  1}},  // 6-7
            {{-1,  1,  1}}, {{-1,  1, -1}},  // 7-3
            // Vertical edges
            {{-1, -1, -1}}, {{-1,  1, -1}},  // 0-3
            {{ 1, -1, -1}}, {{ 1,  1, -1}},  // 1-2
            {{ 1, -1,  1}}, {{ 1,  1,  1}},  // 5-6
            {{-1, -1,  1}}, {{-1,  1,  1}},  // 4-7
        };

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(lineVertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        lineVertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), lineVertexBuffer_, 0, lineVertices, sizeof(lineVertices));

        // Bind group (reuse uniform buffer)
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

// Main application
class Offscreen3DDemo {
public:
    Offscreen3DDemo(mgfx::Context& ctx, mgfx::ResourceManager& resources)
        : window_(ctx.windows()[0])
        , cubeRenderer_(ctx, resources, "res://webgpu.svg", 4) {  // 4x MSAA

        // Create offscreen 3D texture with 4x MSAA (will be resized on first render)
        offscreen_ = mgfx::Offscreen3DTexture::Create(
            ctx.device(), ctx.queue(),
            256, 256,  // Initial size, will resize
            WGPUTextureFormat_BGRA8Unorm,
            true,  // with depth buffer
            4      // 4x MSAA for anti-aliased lines
        );

        // Setup Skia render callback
        window_->setSkiaRenderCallback([this](SkCanvas* canvas) {
            onSkiaRender(canvas);
        });

        // Setup event callback for camera controls
        window_->setEventCallback([this](const mgfx::Event& event) {
            onEvent(event);
        });
    }

    const OrbitCamera& camera() const { return camera_; }

private:
    mgfx::Window* window_;
    CubeRenderer cubeRenderer_;
    std::unique_ptr<mgfx::Offscreen3DTexture> offscreen_;
    float angle_ = 0.0f;
    OrbitCamera camera_;

    // Spin animation state
    bool spinning_ = false;
    float spinStartAngle_ = 0.0f;
    float spinProgress_ = 0.0f;
    static constexpr float spinDuration_ = 0.5f;  // seconds
    static constexpr float spinSpeed_ = 0.016f;   // ~60fps frame time
    static constexpr float spinAngle_ = 3.14159f / 2.0f;  // 90 degrees (one face)

    // Viewport bounds for click detection
    float viewportX_ = 0.0f;
    float viewportY_ = 0.0f;
    float viewportSize_ = 0.0f;

    bool isClickInViewport(float x, float y) const {
        return x >= viewportX_ && x < viewportX_ + viewportSize_ &&
               y >= viewportY_ && y < viewportY_ + viewportSize_;
    }

    // Ease-out cubic for smooth deceleration
    static float easeOutCubic(float t) {
        return 1.0f - powf(1.0f - t, 3.0f);
    }

    void onEvent(const mgfx::Event& event) {
        switch (event.type) {
            case mgfx::Event::Type::MouseButtonDown:
                camera_.onMouseDown(event.button.x, event.button.y, event.button.button);
                break;
            case mgfx::Event::Type::MouseButtonUp:
                camera_.onMouseUp(event.button.button);
                break;
            case mgfx::Event::Type::MouseMotion:
                camera_.onMouseMotion(event.motion.x, event.motion.y);
                break;
            case mgfx::Event::Type::MouseWheel:
                camera_.onScroll(event.wheel.y);
                break;
            case mgfx::Event::Type::KeyDown:
                onKeyDown(event.key.scancode);
                break;
            default:
                break;
        }
    }

    void onKeyDown(uint32_t scancode) {
        constexpr float keyRotateSpeed = 0.1f;
        constexpr float keyZoomSpeed = 0.5f;

        // SDL scancodes: Space=44, Left=80, Right=79, Up=82, Down=81, W=26, S=22
        switch (scancode) {
            case 44:  // Space - spin cube
                if (!spinning_) {
                    spinning_ = true;
                    spinStartAngle_ = angle_;
                    spinProgress_ = 0.0f;
                }
                break;
            case 80:  // Left arrow
                camera_.azimuth += keyRotateSpeed;
                break;
            case 79:  // Right arrow
                camera_.azimuth -= keyRotateSpeed;
                break;
            case 82:  // Up arrow
                camera_.elevation = std::clamp(
                    camera_.elevation + keyRotateSpeed,
                    OrbitCamera::minElevation, OrbitCamera::maxElevation);
                break;
            case 81:  // Down arrow
                camera_.elevation = std::clamp(
                    camera_.elevation - keyRotateSpeed,
                    OrbitCamera::minElevation, OrbitCamera::maxElevation);
                break;
            case 26:  // W - zoom in
                camera_.distance = std::clamp(
                    camera_.distance - keyZoomSpeed,
                    OrbitCamera::minDistance, OrbitCamera::maxDistance);
                break;
            case 22:  // S - zoom out
                camera_.distance = std::clamp(
                    camera_.distance + keyZoomSpeed,
                    OrbitCamera::minDistance, OrbitCamera::maxDistance);
                break;
            default:
                break;
        }
    }

    void onSkiaRender(SkCanvas* canvas) {
        // Update spin animation
        if (spinning_) {
            spinProgress_ += spinSpeed_ / spinDuration_;
            if (spinProgress_ >= 1.0f) {
                spinProgress_ = 1.0f;
                spinning_ = false;
                angle_ = spinStartAngle_ + spinAngle_;  // Complete rotation
            } else {
                float easedProgress = easeOutCubic(spinProgress_);
                angle_ = spinStartAngle_ + easedProgress * spinAngle_;
            }
        }

        int canvasWidth = canvas->imageInfo().width();
        int canvasHeight = canvas->imageInfo().height();

        // Draw white-to-black vertical gradient background
        SkPaint bgPaint;
        SkPoint pts[] = {{0, 0}, {0, static_cast<float>(canvasHeight)}};
        SkColor4f colors[] = {SkColors::kWhite, SkColors::kBlack};
        bgPaint.setShader(SkShaders::LinearGradient(
            pts, SkGradient({colors, SkTileMode::kClamp}, {})));
        canvas->drawPaint(bgPaint);

        // Draw Skia logo in top right corner
        canvas->save();
        float logoScale = 1.5f;
        float logoWidth = 200.0f * logoScale;
        float logoX = canvasWidth - logoWidth - 20.0f;  // 20px padding from right
        float logoY = 20.0f;  // 20px padding from top
        canvas->translate(logoX, logoY);
        drawSkiaLogo(canvas, logoScale);
        canvas->restore();

        // Use full canvas for 3D viewport
        viewportX_ = 0.0f;
        viewportY_ = 0.0f;
        viewportSize_ = static_cast<float>(std::max(canvasWidth, canvasHeight));

        // Resize offscreen texture if needed
        if (offscreen_->width() != canvasWidth || offscreen_->height() != canvasHeight) {
            offscreen_->resize(canvasWidth, canvasHeight);
        }

        // Render 3D cube to offscreen texture
        glm::mat4 view = camera_.getViewMatrix();
        offscreen_->render(
            [this, view](WGPURenderPassEncoder encoder, int w, int h) {
                cubeRenderer_.render(encoder, w, h, angle_, view);
            },
            0.0f, 0.0f, 0.0f, 0.0f  // Transparent background
        );

        // Get the 3D render as a Skia image
        auto* graphiteRecorder = window_->graphiteRecorder();
        if (!graphiteRecorder) return;

        sk_sp<SkImage> cubeImage = offscreen_->makeImage(graphiteRecorder);
        if (!cubeImage) return;

        // Draw the 3D rendered image
        canvas->drawImage(cubeImage, viewportX_, viewportY_, SkSamplingOptions(SkFilterMode::kLinear));

        // The Skia canvas is sized in pixels, so scale text for HiDPI displays
        const float scale = window_->effectiveScale();

        // Title text using ParagraphBuilder
        {
            mgfx::TextStyleSpan style;
            style.fontSize = 18 * scale;
            style.color = 0xFFFFFFFF;  // White

            mgfx::ParagraphBuilder builder;
            builder.pushStyle(style);
            builder.addText("WebGPU 3D -> Skia Image");
            auto para = builder.build();
            para->layout(10000.0f);
            para->paint(canvas, 20 * scale, 10 * scale);
        }

        // Info text
        {
            mgfx::TextStyleSpan style;
            style.fontSize = 14 * scale;
            style.color = 0xFFB4B4C8;  // Light gray-blue

            mgfx::ParagraphBuilder builder;
            builder.pushStyle(style);
            builder.addText("Space: spin | Drag/Arrows: orbit | W/S/Scroll: zoom");
            auto para = builder.build();
            para->layout(10000.0f);
            para->paint(canvas, 20.0f * scale, static_cast<float>(canvasHeight) - 35.0f * scale);
        }
    }
};

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("offscreen3d_demo", "3D rendering to Skia texture");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "Offscreen 3D to Skia Demo";
    config.width = 800;
    config.height = 600;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    // ResourceManager checks embedded resources first, then falls back to file system
    mgfx::ResourceManager resources("examples/offscreen3d/resources");
    Offscreen3DDemo demo(*ctx, resources);

#ifdef MGFX_HAS_IMGUI
    ctx->windows()[0]->setImGuiCallback([&demo]() {
        ImGui::Begin("Offscreen 3D Demo");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Separator();
        ImGui::Text("Controls:");
        ImGui::BulletText("Space: Spin cube");
        ImGui::BulletText("Drag / Arrows: Orbit camera");
        ImGui::BulletText("Scroll / W/S: Zoom");
        ImGui::Separator();
        const auto& cam = demo.camera();
        ImGui::Text("Distance: %.2f", cam.distance);
        ImGui::Text("Azimuth: %.2f rad", cam.azimuth);
        ImGui::Text("Elevation: %.2f rad", cam.elevation);
        ImGui::Separator();
        ImGui::Text("Rendering Pipeline:");
        ImGui::TextWrapped(
            "1. SVG file loaded and parsed\n"
            "2. Skia renders SVG to raster surface\n"
            "3. Pixels uploaded to WebGPU texture\n"
            "4. WebGPU renders textured 3D cube\n"
            "   to offscreen MSAA texture\n"
            "5. Skia wraps WebGPU texture as SkImage\n"
            "6. Skia composites onto final surface\n"
            "7. Dawn/WebGPU presents to window"
        );
        ImGui::End();
    });
#endif

    ctx->run(args.toRunOptions());
    return 0;
}
