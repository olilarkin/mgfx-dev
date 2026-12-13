// IOSurface Bridge Demo
//
// Renders a textured spinning cube with Metal into an IOSurface, then composites
// the result into an MGFX window via Skia (Graphite/Dawn) — zero-copy.
// ImGui controls are drawn on top.
//
// This demonstrates the IOSurfaceTexture bridge:
//   Metal renderer → IOSurface → Dawn SharedTextureMemory → SkImage → SkCanvas

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_graphite.h>
#include <mgfx/mgfx_iosurface_texture.h>
#include <mgfx/mgfx_resources.h>
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#include "include/core/SkData.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkSurface.h"
#include "include/effects/SkGradient.h"
#include "include/gpu/graphite/Surface.h"

#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#import <simd/simd.h>

static constexpr int kTextureWidth = 512;
static constexpr int kTextureHeight = 512;

static void drawSkiaLogo(SkCanvas* canvas, float scale = 1.0f) {
    canvas->save();
    canvas->scale(scale, scale);

    const SkColor rgb[] = {0xFFE94037, 0xFF70BF4F, 0xFF465BA6};
    const SkColor lettering = 0xFFFFFFFF;
    const SkColor4f lineColors[2] = {SkColor4f::FromColor(0x30FFFFFF),
                                     SkColor4f::FromColor(0xFFFFFFFF)};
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

    SkPathBuilder triBuilder;
    triBuilder.moveTo(362.64f, 257.32f);
    triBuilder.lineTo(335.292f, 293.392f);
    triBuilder.lineTo(307.8f, 257.48f);
    triBuilder.lineTo(362.64f, 257.32f);
    p.setColor(lettering);
    canvas->drawPath(triBuilder.detach(), p);

    const SkPoint pts[2] = {{160.0f, 290.0f}, {341.0f, 290.0f}};
    p.setShader(SkShaders::LinearGradient(pts, SkGradient({lineColors, SkTileMode::kClamp}, {})));
    SkRRect rrect;
    rrect.setRectXY({138.0f, 291.0f, 341.0f, 300.0f}, 25.0f, 5.0f);
    canvas->drawRRect(rrect, p);

    canvas->restore();
}

static sk_sp<SkImage> makeSkiaLogoGPUImage(skgpu::graphite::Recorder* recorder, float scale) {
    int w = static_cast<int>(200.0f * scale);
    int h = static_cast<int>(110.0f * scale);
    auto surface = SkSurfaces::RenderTarget(
        recorder,
        SkImageInfo::Make(w, h, kBGRA_8888_SkColorType, kPremul_SkAlphaType));
    if (!surface) return nullptr;
    SkCanvas* c = surface->getCanvas();
    c->clear(SK_ColorTRANSPARENT);
    drawSkiaLogo(c, scale);
    return SkSurfaces::AsImageCopy(surface);
}

// Minimal matrix helpers using simd
static simd_float4x4 makeMatrix(simd_float4 c0, simd_float4 c1, simd_float4 c2, simd_float4 c3) {
    simd_float4x4 m;
    m.columns[0] = c0;
    m.columns[1] = c1;
    m.columns[2] = c2;
    m.columns[3] = c3;
    return m;
}

static simd_float4x4 perspectiveMatrix(float fovY, float aspect, float near, float far) {
    float y = 1.0f / tanf(fovY * 0.5f);
    float x = y / aspect;
    float z = far / (near - far);
    return makeMatrix(
        simd_make_float4(x, 0, 0, 0),
        simd_make_float4(0, y, 0, 0),
        simd_make_float4(0, 0, z, -1),
        simd_make_float4(0, 0, z * near, 0));
}

static simd_float4x4 lookAtMatrix(simd_float3 eye, simd_float3 center, simd_float3 up) {
    simd_float3 f = simd_normalize(center - eye);
    simd_float3 s = simd_normalize(simd_cross(f, up));
    simd_float3 u = simd_cross(s, f);
    return makeMatrix(
        simd_make_float4(s.x, u.x, -f.x, 0),
        simd_make_float4(s.y, u.y, -f.y, 0),
        simd_make_float4(s.z, u.z, -f.z, 0),
        simd_make_float4(-simd_dot(s, eye), -simd_dot(u, eye), simd_dot(f, eye), 1));
}

static simd_float4x4 rotationY(float angle) {
    float c = cosf(angle), s = sinf(angle);
    return makeMatrix(
        simd_make_float4(c, 0, -s, 0),
        simd_make_float4(0, 1, 0, 0),
        simd_make_float4(s, 0, c, 0),
        simd_make_float4(0, 0, 0, 1));
}

static simd_float4x4 rotationX(float angle) {
    float c = cosf(angle), s = sinf(angle);
    return makeMatrix(
        simd_make_float4(1, 0, 0, 0),
        simd_make_float4(0, c, s, 0),
        simd_make_float4(0, -s, c, 0),
        simd_make_float4(0, 0, 0, 1));
}

// Metal renderer that draws a textured, spinning cube into an IOSurface-backed texture.
class MetalCubeRenderer {
public:
    MetalCubeRenderer(const void* pngData, size_t pngSize) {
        device_ = MTLCreateSystemDefaultDevice();
        queue_ = [device_ newCommandQueue];
        loadTexture(pngData, pngSize);
        buildResources();
        buildPipeline();
    }

    void render(IOSurfaceRef ioSurface, int width, int height, float angle) {
        // Color render target from IOSurface
        MTLTextureDescriptor* colorDesc =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                              width:(NSUInteger)width
                                                             height:(NSUInteger)height
                                                          mipmapped:NO];
        colorDesc.usage = MTLTextureUsageRenderTarget;
        colorDesc.storageMode = MTLStorageModeShared;

        id<MTLTexture> colorTex = [device_ newTextureWithDescriptor:colorDesc
                                                          iosurface:ioSurface plane:0];
        if (!colorTex) return;

        // Depth buffer (recreate if size changed)
        if (!depthTexture_ ||
            depthTexture_.width != (NSUInteger)width ||
            depthTexture_.height != (NSUInteger)height) {
            MTLTextureDescriptor* depthDesc =
                [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
                                                                  width:(NSUInteger)width
                                                                 height:(NSUInteger)height
                                                              mipmapped:NO];
            depthDesc.usage = MTLTextureUsageRenderTarget;
            depthDesc.storageMode = MTLStorageModePrivate;
            depthTexture_ = [device_ newTextureWithDescriptor:depthDesc];
        }

        MTLRenderPassDescriptor* passDesc = [MTLRenderPassDescriptor renderPassDescriptor];
        passDesc.colorAttachments[0].texture = colorTex;
        passDesc.colorAttachments[0].loadAction = MTLLoadActionClear;
        passDesc.colorAttachments[0].storeAction = MTLStoreActionStore;
        passDesc.colorAttachments[0].clearColor = MTLClearColorMake(
            clearColor_[0], clearColor_[1], clearColor_[2], clearColor_[3]);
        passDesc.depthAttachment.texture = depthTexture_;
        passDesc.depthAttachment.loadAction = MTLLoadActionClear;
        passDesc.depthAttachment.storeAction = MTLStoreActionDontCare;
        passDesc.depthAttachment.clearDepth = 1.0;

        // MVP
        float aspect = (float)width / (float)height;
        simd_float4x4 proj = perspectiveMatrix(M_PI / 4.0f, aspect, 0.1f, 100.0f);
        simd_float4x4 view = lookAtMatrix(
            simd_make_float3(0, 0, 5.0f),
            simd_make_float3(0, 0, 0),
            simd_make_float3(0, 1, 0));
        simd_float4x4 model = simd_mul(rotationY(angle), rotationX(angle * 0.7f));
        simd_float4x4 mvp = simd_mul(proj, simd_mul(view, model));

        id<MTLCommandBuffer> cmdBuf = [queue_ commandBuffer];
        id<MTLRenderCommandEncoder> enc = [cmdBuf renderCommandEncoderWithDescriptor:passDesc];
        [enc setRenderPipelineState:pipelineState_];
        [enc setDepthStencilState:depthState_];
        [enc setCullMode:MTLCullModeBack];
        [enc setFrontFacingWinding:MTLWindingCounterClockwise];
        [enc setVertexBuffer:vertexBuffer_ offset:0 atIndex:0];
        [enc setVertexBytes:&mvp length:sizeof(mvp) atIndex:1];
        [enc setFragmentTexture:logoTexture_ atIndex:0];
        [enc setFragmentSamplerState:sampler_ atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:36];
        [enc endEncoding];
        [cmdBuf commit];
        [cmdBuf waitUntilCompleted];
    }

    float* clearColor() { return clearColor_; }

private:
    id<MTLDevice> device_;
    id<MTLCommandQueue> queue_;
    id<MTLRenderPipelineState> pipelineState_;
    id<MTLDepthStencilState> depthState_;
    id<MTLBuffer> vertexBuffer_;
    id<MTLTexture> logoTexture_;
    id<MTLTexture> depthTexture_;
    id<MTLSamplerState> sampler_;

    float clearColor_[4] = {0.1f, 0.1f, 0.15f, 1.0f};

    struct Vertex {
        simd_float3 position;
        simd_float2 uv;
    };

    void loadTexture(const void* pngData, size_t pngSize) {
        NSData* data = [NSData dataWithBytesNoCopy:(void*)pngData length:pngSize freeWhenDone:NO];
        CGDataProviderRef provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
        CGImageRef cgImage = CGImageCreateWithPNGDataProvider(provider, nullptr, true,
                                                              kCGRenderingIntentDefault);
        CGDataProviderRelease(provider);
        assert(cgImage && "Failed to decode PNG");

        size_t imgW = CGImageGetWidth(cgImage);
        size_t imgH = CGImageGetHeight(cgImage);

        std::vector<uint8_t> pixels(imgW * imgH * 4);
        CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
        CGContextRef cgCtx = CGBitmapContextCreate(
            pixels.data(), imgW, imgH, 8, imgW * 4, colorSpace,
            (CGBitmapInfo)(kCGImageAlphaPremultipliedFirst) | kCGBitmapByteOrder32Little);
        CGContextDrawImage(cgCtx, CGRectMake(0, 0, imgW, imgH), cgImage);
        CGContextRelease(cgCtx);
        CGColorSpaceRelease(colorSpace);
        CGImageRelease(cgImage);

        MTLTextureDescriptor* desc =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                              width:imgW
                                                             height:imgH
                                                          mipmapped:NO];
        desc.usage = MTLTextureUsageShaderRead;
        logoTexture_ = [device_ newTextureWithDescriptor:desc];
        [logoTexture_ replaceRegion:MTLRegionMake2D(0, 0, imgW, imgH)
                        mipmapLevel:0
                          withBytes:pixels.data()
                        bytesPerRow:imgW * 4];

        MTLSamplerDescriptor* samplerDesc = [[MTLSamplerDescriptor alloc] init];
        samplerDesc.magFilter = MTLSamplerMinMagFilterLinear;
        samplerDesc.minFilter = MTLSamplerMinMagFilterLinear;
        samplerDesc.sAddressMode = MTLSamplerAddressModeClampToEdge;
        samplerDesc.tAddressMode = MTLSamplerAddressModeClampToEdge;
        sampler_ = [device_ newSamplerStateWithDescriptor:samplerDesc];
    }

    void buildResources() {
        // 6 faces × 2 triangles × 3 vertices = 36
        const Vertex vertices[] = {
            // Front face (+Z)
            {{-1, -1,  1}, {0, 1}}, {{ 1, -1,  1}, {1, 1}}, {{ 1,  1,  1}, {1, 0}},
            {{-1, -1,  1}, {0, 1}}, {{ 1,  1,  1}, {1, 0}}, {{-1,  1,  1}, {0, 0}},
            // Back face (-Z)
            {{ 1, -1, -1}, {0, 1}}, {{-1, -1, -1}, {1, 1}}, {{-1,  1, -1}, {1, 0}},
            {{ 1, -1, -1}, {0, 1}}, {{-1,  1, -1}, {1, 0}}, {{ 1,  1, -1}, {0, 0}},
            // Top face (+Y)
            {{-1,  1,  1}, {0, 1}}, {{ 1,  1,  1}, {1, 1}}, {{ 1,  1, -1}, {1, 0}},
            {{-1,  1,  1}, {0, 1}}, {{ 1,  1, -1}, {1, 0}}, {{-1,  1, -1}, {0, 0}},
            // Bottom face (-Y)
            {{-1, -1, -1}, {0, 1}}, {{ 1, -1, -1}, {1, 1}}, {{ 1, -1,  1}, {1, 0}},
            {{-1, -1, -1}, {0, 1}}, {{ 1, -1,  1}, {1, 0}}, {{-1, -1,  1}, {0, 0}},
            // Right face (+X)
            {{ 1, -1,  1}, {0, 1}}, {{ 1, -1, -1}, {1, 1}}, {{ 1,  1, -1}, {1, 0}},
            {{ 1, -1,  1}, {0, 1}}, {{ 1,  1, -1}, {1, 0}}, {{ 1,  1,  1}, {0, 0}},
            // Left face (-X)
            {{-1, -1, -1}, {0, 1}}, {{-1, -1,  1}, {1, 1}}, {{-1,  1,  1}, {1, 0}},
            {{-1, -1, -1}, {0, 1}}, {{-1,  1,  1}, {1, 0}}, {{-1,  1, -1}, {0, 0}},
        };

        vertexBuffer_ = [device_ newBufferWithBytes:vertices
                                             length:sizeof(vertices)
                                            options:MTLResourceStorageModeShared];

        MTLDepthStencilDescriptor* dsDesc = [[MTLDepthStencilDescriptor alloc] init];
        dsDesc.depthCompareFunction = MTLCompareFunctionLess;
        dsDesc.depthWriteEnabled = YES;
        depthState_ = [device_ newDepthStencilStateWithDescriptor:dsDesc];
    }

    void buildPipeline() {
        NSString* shaderSrc = @R"(
            #include <metal_stdlib>
            using namespace metal;

            struct Vertex {
                float3 position;
                float2 uv;
            };

            struct VertexOut {
                float4 position [[position]];
                float2 uv;
            };

            vertex VertexOut vs_main(uint vid [[vertex_id]],
                                     const device Vertex* verts [[buffer(0)]],
                                     constant float4x4& mvp [[buffer(1)]]) {
                VertexOut out;
                out.position = mvp * float4(verts[vid].position, 1.0);
                out.uv = verts[vid].uv;
                return out;
            }

            fragment float4 fs_main(VertexOut in [[stage_in]],
                                    texture2d<float> tex [[texture(0)]],
                                    sampler smp [[sampler(0)]]) {
                return tex.sample(smp, in.uv);
            }
        )";

        NSError* error = nil;
        id<MTLLibrary> library = [device_ newLibraryWithSource:shaderSrc options:nil error:&error];
        assert(library && "Metal shader compilation failed");

        MTLRenderPipelineDescriptor* desc = [[MTLRenderPipelineDescriptor alloc] init];
        desc.vertexFunction = [library newFunctionWithName:@"vs_main"];
        desc.fragmentFunction = [library newFunctionWithName:@"fs_main"];
        desc.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
        desc.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;

        pipelineState_ = [device_ newRenderPipelineStateWithDescriptor:desc error:&error];
        assert(pipelineState_ && "Metal pipeline creation failed");
    }
};

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("iosurface_demo", "Metal → IOSurface → Skia bridge demo");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "IOSurface Bridge Demo";
    config.width = 640;
    config.height = 640;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];

    auto ioTex = mgfx::IOSurfaceTexture::Create(ctx->device(), kTextureWidth, kTextureHeight);
    if (!ioTex) {
        fprintf(stderr, "Failed to create IOSurfaceTexture\n");
        return 1;
    }

    mgfx::ResourceManager resources("examples/iosurface/resources");
    auto logoData = resources.loadData("res://Metal_3_Logo.png");
    if (!logoData) {
        fprintf(stderr, "Failed to load Metal_3_Logo.png\n");
        return 1;
    }
    MetalCubeRenderer metalRenderer(logoData->data(), logoData->size());
    float angle = 0.0f;
    float speed = 1.0f;
    bool spinning = true;

    constexpr float logoScale = 1.5f;
    sk_sp<SkImage> skiaLogoImage;

    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        int w = canvas->imageInfo().width();
        int h = canvas->imageInfo().height();

        // Resize IOSurface to match window (pixel dimensions)
        if (ioTex->width() != w || ioTex->height() != h) {
            ioTex->resize(w, h);
        }

        // 1. Metal renders into the IOSurface
        metalRenderer.render((IOSurfaceRef)ioTex->ioSurface(), ioTex->width(), ioTex->height(), angle);

        // 2. Begin WGPU access — Metal is done (waitUntilCompleted above)
        ioTex->beginAccess();

        // 3. Wrap as SkImage and draw
        auto* recorder = window->graphiteRecorder();
        sk_sp<SkImage> image = ioTex->makeImage(recorder);
        if (image) {
            canvas->drawImage(image, 0, 0, SkSamplingOptions(SkFilterMode::kLinear));
        }

        // 4. Draw Skia logo (rendered to GPU texture once, then just blitted)
        if (!skiaLogoImage) {
            skiaLogoImage = makeSkiaLogoGPUImage(recorder->recorder(), logoScale);
        }
        if (skiaLogoImage) {
            float logoX = (w - skiaLogoImage->width()) / 2.0f;
            float logoY = (h - skiaLogoImage->height()) / 2.0f;
            canvas->drawImage(skiaLogoImage, logoX, logoY,
                              SkSamplingOptions(SkFilterMode::kLinear));
        }

        if (spinning) {
            angle += 0.016f * speed;
        }
    });

    // endAccess() must run AFTER the WGPU commands that read the texture
    // have been submitted (i.e. after Skia/Graphite's snapAndSubmit).
    // The raw WGPU callback fires after Skia's submit but before ImGui,
    // which is exactly the right timing.
    window->setRawWgpuRenderCallback([&](WGPUTextureView, WGPUCommandEncoder) {
        ioTex->endAccess();
    });

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        ImGui::Begin("IOSurface Bridge");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Separator();
        ImGui::Text("Metal renders a cube into an IOSurface.");
        ImGui::Text("Dawn/Skia samples it as a texture — zero copy.");
        ImGui::Separator();
        ImGui::Checkbox("Spinning", &spinning);
        ImGui::SliderFloat("Speed", &speed, 0.1f, 5.0f);
        ImGui::Separator();
        ImGui::ColorEdit4("Clear Color", metalRenderer.clearColor());
        ImGui::Separator();
        ImGui::Text("IOSurface: %dx%d", ioTex->width(), ioTex->height());
        ImGui::End();
    });
#endif

    ctx->run(args.toRunOptions());
    return 0;
}
