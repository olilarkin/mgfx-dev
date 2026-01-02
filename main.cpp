#include "src/mgfx.h"
#include <SDL3/SDL.h>
#include <webgpu/webgpu.h>
#include <cstring>
#include <cmath>

// Skia headers
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkRRect.h"
#include "include/effects/SkGradientShader.h"

// Helper to convert const char* to WGPUStringView
static WGPUStringView toStringView(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

// Draw the Skia logo
void drawSkiaLogo(SkCanvas* canvas) {
    canvas->scale(4.0f, 4.0f);
    const SkColor background = SK_ColorWHITE;
    const SkColor rgb[] = {0xFFE94037, 0xFF70BF4F, 0xFF465BA6};
    const SkColor lettering = 0xFF292929;
    const SkColor lineColors[2] = {0x30565656, 0xFF565656};
    SkPath s, k, a, triangle;
    SkPaint p;
    p.setAntiAlias(true);

    canvas->clear(background);
    canvas->scale(0.363f, 0.363f);

    p.setColor(rgb[1]);
    canvas->drawRect({326.0f, 82.25f, 343.9f, 249.2f}, p);
    p.setColor(rgb[0]);
    canvas->drawRect({310.2f, 82.25f, 327.0f, 249.2f}, p);
    p.setColor(rgb[2]);
    canvas->drawRect({342.9f, 82.25f, 358.87f, 249.2f}, p);

    p.setColor(lettering);
    canvas->drawCircle(335.355f, 45.965f, 29.25f, p);

    s.moveTo(34.63f, 100.63f);
    s.cubicTo(44.38f, 88.57f, 59.87f, 82.86f, 74.88f, 81.2f);
    s.cubicTo(97.4f, 78.5f, 120.27f, 83.25f, 140.87f, 92.37f);
    s.lineTo(127.12f, 127.14f);
    s.cubicTo(113.55f, 121.16f, 99.04f, 115.9f, 83.98f, 116.56f);
    s.cubicTo(78.86f, 116.75f, 72.88f, 118.54f, 70.71f, 123.69f);
    s.cubicTo(68.62f, 128.43f, 71.52f, 133.68f, 75.58f, 136.27f);
    s.cubicTo(91.49f, 146.66f, 110.67f, 151.38f, 125.46f, 163.6f);
    s.cubicTo(132.35f, 169.11f, 137.33f, 176.9f, 139.36f, 185.49f);
    s.cubicTo(142.55f, 199.14f, 140.94f, 214.31f, 133.13f, 226.17f);
    s.cubicTo(126.23f, 236.96f, 114.82f, 244.16f, 102.75f, 247.89f);
    s.cubicTo(87.95f, 252.51f, 72.16f, 252.21f, 56.88f, 250.78f);
    s.cubicTo(45.54f, 249.72f, 34.64f, 246.05f, 24.32f, 241.36f);
    s.lineTo(24.25f, 201.1f);
    s.cubicTo(38.23f, 208.15f, 53.37f, 213.15f, 68.98f, 214.75f);
    s.cubicTo(75.42f, 215.25f, 82.17f, 215.63f, 88.31f, 213.27f);
    s.cubicTo(92.84f, 211.53f, 96.4f, 206.93f, 95.86f, 201.93f);
    s.cubicTo(95.64f, 196.77f, 91.1f, 193.38f, 87.03f, 190.99f);
    s.cubicTo(71.96f, 182.67f, 54.94f, 177.66f, 41.5f, 166.57f);
    s.cubicTo(33.19f, 159.73f, 27.51f, 149.8f, 26.1f, 139.11f);
    s.cubicTo(24.09f, 125.88f, 25.91f, 111.25f, 34.63f, 100.63f);
    canvas->drawPath(s, p);

    k.moveTo(160.82f, 82.85f);
    k.lineTo(206.05f, 82.85f);
    k.lineTo(206.05f, 155.15f);
    k.lineTo(254.83f, 82.84f);
    k.lineTo(304.01f, 82.85f);
    k.lineTo(251.52f, 157.27f);
    k.lineTo(303.09f, 249.42f);
    k.lineTo(252.28f, 249.4f);
    k.lineTo(219.18f, 185.75f);
    k.lineTo(206.23f, 193.45f);
    k.lineTo(206.05f, 249.42f);
    k.lineTo(160.82f, 249.42f);
    k.lineTo(160.82f, 82.85f);
    canvas->drawPath(k, p);

    a.moveTo(426.45f, 218.16f);
    a.lineTo(480.705f, 218.16f);
    a.lineTo(489.31f, 249.4f);
    a.lineTo(538.54f, 249.42f);
    a.lineTo(483.56f, 82.18f);
    a.lineTo(423.43f, 82.17f);
    a.lineTo(369.13f, 249.42f);
    a.lineTo(418.5f, 249.47f);
    a.lineTo(453.75f, 109.83f);
    a.lineTo(471.77f, 181.28f);
    a.lineTo(430.5f, 181.28f);
    canvas->drawPath(a, p);

    triangle.reset();
    triangle.moveTo(362.64f, 257.32f);
    triangle.lineTo(335.292f, 293.392f);
    triangle.lineTo(307.8f, 257.48f);
    triangle.lineTo(362.64f, 257.32f);
    p.setColor(lettering);
    canvas->drawPath(triangle, p);

    // line with gradient
    const SkPoint pts[2] = {{160.0f, 290.0f}, {341.0f, 290.0f}};
    p.setShader(SkGradientShader::MakeLinear(pts, lineColors, nullptr, 2, SkTileMode::kClamp));
    SkRRect rrect;
    rrect.setRectXY({138.0f, 291.0f, 341.0f, 300.0f}, 25.0f, 5.0f);
    canvas->drawRRect(rrect, p);
}

// Shader for blitting a texture to the screen
const char* blitShaderSource = R"(
struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    // Full-screen triangle
    var pos = array<vec2f, 3>(
        vec2f(-1.0, -1.0),
        vec2f( 3.0, -1.0),
        vec2f(-1.0,  3.0)
    );
    var uv = array<vec2f, 3>(
        vec2f(0.0, 1.0),
        vec2f(2.0, 1.0),
        vec2f(0.0, -1.0)
    );
    var output: VertexOutput;
    output.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    output.uv = uv[vertexIndex];
    return output;
}

@group(0) @binding(0) var texSampler: sampler;
@group(0) @binding(1) var tex: texture_2d<f32>;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    return textureSample(tex, texSampler, uv);
}
)";

class SkiaDemo {
public:
    SkiaDemo(mgfx::Context& ctx) : ctx_(ctx) {
        // Create Skia bitmap
        bitmap_.allocN32Pixels(kWidth, kHeight);

        // Draw the Skia logo
        SkCanvas canvas(bitmap_);
        drawSkiaLogo(&canvas);

        // Create WebGPU resources
        createTexture();
        createPipeline();
    }

    ~SkiaDemo() {
        wgpuRenderPipelineRelease(pipeline_);
        wgpuPipelineLayoutRelease(pipelineLayout_);
        wgpuBindGroupRelease(bindGroup_);
        wgpuBindGroupLayoutRelease(bindGroupLayout_);
        wgpuSamplerRelease(sampler_);
        wgpuTextureViewRelease(textureView_);
        wgpuTextureRelease(texture_);
        wgpuShaderModuleRelease(shaderModule_);
    }

    void onRender(WGPURenderPassEncoder encoder) {
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 3, 1, 0, 0);
    }

    void onEvent(const mgfx::Event& event) {
        switch (event.type) {
            case mgfx::Event::Type::Quit:
            case mgfx::Event::Type::WindowCloseRequested:
                shouldClose_ = true;
                break;
            default:
                break;
        }
    }

    bool shouldClose() const { return shouldClose_; }

private:
    static constexpr int kWidth = 816;
    static constexpr int kHeight = 464;

    mgfx::Context& ctx_;
    SkBitmap bitmap_;

    // WebGPU resources
    WGPUShaderModule shaderModule_ = nullptr;
    WGPUTexture texture_ = nullptr;
    WGPUTextureView textureView_ = nullptr;
    WGPUSampler sampler_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;
    WGPUPipelineLayout pipelineLayout_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    bool shouldClose_ = false;

    void createTexture() {
        WGPUDevice device = ctx_.device();

        // Create texture
        WGPUTextureDescriptor texDesc = {};
        texDesc.label = toStringView("Skia Texture");
        texDesc.size = {static_cast<uint32_t>(kWidth), static_cast<uint32_t>(kHeight), 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA8UnormSrgb;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        texture_ = wgpuDeviceCreateTexture(device, &texDesc);

        // Create texture view
        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA8UnormSrgb;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        textureView_ = wgpuTextureCreateView(texture_, &viewDesc);

        // Upload pixel data
        // Skia uses BGRA, but we allocated N32 which is platform-dependent
        // On most platforms N32 is BGRA, we need to convert to RGBA
        const uint8_t* srcPixels = static_cast<const uint8_t*>(bitmap_.getPixels());
        std::vector<uint8_t> rgbaPixels(kWidth * kHeight * 4);

        for (int i = 0; i < kWidth * kHeight; i++) {
            // BGRA -> RGBA
            rgbaPixels[i * 4 + 0] = srcPixels[i * 4 + 2]; // R
            rgbaPixels[i * 4 + 1] = srcPixels[i * 4 + 1]; // G
            rgbaPixels[i * 4 + 2] = srcPixels[i * 4 + 0]; // B
            rgbaPixels[i * 4 + 3] = srcPixels[i * 4 + 3]; // A
        }

        WGPUTexelCopyTextureInfo destInfo = {};
        destInfo.texture = texture_;
        destInfo.mipLevel = 0;
        destInfo.origin = {0, 0, 0};
        destInfo.aspect = WGPUTextureAspect_All;

        WGPUTexelCopyBufferLayout dataLayout = {};
        dataLayout.offset = 0;
        dataLayout.bytesPerRow = kWidth * 4;
        dataLayout.rowsPerImage = kHeight;

        WGPUExtent3D writeSize = {static_cast<uint32_t>(kWidth), static_cast<uint32_t>(kHeight), 1};
        wgpuQueueWriteTexture(ctx_.queue(), &destInfo, rgbaPixels.data(), rgbaPixels.size(), &dataLayout, &writeSize);

        // Create sampler
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.label = toStringView("Blit Sampler");
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeW = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Nearest;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        // Create shader module
        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(blitShaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Blit Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Create bind group layout
        WGPUBindGroupLayoutEntry bindGroupLayoutEntries[2] = {};

        // Sampler
        bindGroupLayoutEntries[0].binding = 0;
        bindGroupLayoutEntries[0].visibility = WGPUShaderStage_Fragment;
        bindGroupLayoutEntries[0].sampler.type = WGPUSamplerBindingType_Filtering;

        // Texture
        bindGroupLayoutEntries[1].binding = 1;
        bindGroupLayoutEntries[1].visibility = WGPUShaderStage_Fragment;
        bindGroupLayoutEntries[1].texture.sampleType = WGPUTextureSampleType_Float;
        bindGroupLayoutEntries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

        WGPUBindGroupLayoutDescriptor bindGroupLayoutDesc = {};
        bindGroupLayoutDesc.label = toStringView("Blit Bind Group Layout");
        bindGroupLayoutDesc.entryCount = 2;
        bindGroupLayoutDesc.entries = bindGroupLayoutEntries;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bindGroupLayoutDesc);

        // Create bind group
        WGPUBindGroupEntry bindGroupEntries[2] = {};
        bindGroupEntries[0].binding = 0;
        bindGroupEntries[0].sampler = sampler_;
        bindGroupEntries[1].binding = 1;
        bindGroupEntries[1].textureView = textureView_;

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.label = toStringView("Blit Bind Group");
        bindGroupDesc.layout = bindGroupLayout_;
        bindGroupDesc.entryCount = 2;
        bindGroupDesc.entries = bindGroupEntries;
        bindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        // Create pipeline layout
        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.label = toStringView("Blit Pipeline Layout");
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &bindGroupLayout_;
        pipelineLayout_ = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        // Create render pipeline
        WGPUColorTargetState colorTarget = {};
        colorTarget.format = ctx_.surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = shaderModule_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Blit Pipeline");
        pipelineDesc.layout = pipelineLayout_;
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
    }
};

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    mgfx::Config config;
    config.title = "MGFX Skia Demo";
    config.width = 816;
    config.height = 464;

    mgfx::Context ctx(config);
    SkiaDemo demo(ctx);

    ctx.setRenderCallback([&](WGPURenderPassEncoder encoder) {
        demo.onRender(encoder);
    });

    ctx.setEventCallback([&](const mgfx::Event& event) {
        demo.onEvent(event);
    });

    ctx.run();

    return 0;
}
