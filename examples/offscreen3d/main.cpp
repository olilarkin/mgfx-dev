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

#include "mgfx.h"
#include "mgfx_graphite.h"
#include "mgfx_offscreen3d.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkFont.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRRect.h"
#include "include/core/SkSamplingOptions.h"
#include "include/effects/SkGradientShader.h"

#include <cmath>
#include <cstring>

// Helper for WGPUStringView (Dawn API)
static inline WGPUStringView toStringView(const char* s) {
    return {s, s ? strlen(s) : 0};
}

// 3D Cube Renderer using WebGPU
class CubeRenderer {
public:
    explicit CubeRenderer(mgfx::Context& ctx) : ctx_(ctx) {
        createResources();
    }

    ~CubeRenderer() {
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    void render(WGPURenderPassEncoder encoder, int width, int height, float angle) {
        updateUniforms(width, height, angle);
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0, sizeof(Vertex) * 36);
        wgpuRenderPassEncoderDraw(encoder, 36, 1, 0, 0);
    }

private:
    struct Vertex {
        float position[3];
        float color[3];
    };

    mgfx::Context& ctx_;
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    // Matrix helpers
    void matIdentity(float* m) {
        memset(m, 0, 16 * sizeof(float));
        m[0] = m[5] = m[10] = m[15] = 1.0f;
    }

    void matRotateY(float* m, float a) {
        float c = cosf(a), s = sinf(a);
        matIdentity(m);
        m[0] = c; m[2] = -s; m[8] = s; m[10] = c;
    }

    void matRotateX(float* m, float a) {
        float c = cosf(a), s = sinf(a);
        matIdentity(m);
        m[5] = c; m[6] = s; m[9] = -s; m[10] = c;
    }

    void matMultiply(float* result, const float* a, const float* b) {
        float tmp[16];
        for (int col = 0; col < 4; col++) {
            for (int row = 0; row < 4; row++) {
                tmp[col * 4 + row] = 0;
                for (int k = 0; k < 4; k++) {
                    tmp[col * 4 + row] += a[k * 4 + row] * b[col * 4 + k];
                }
            }
        }
        memcpy(result, tmp, 16 * sizeof(float));
    }

    void matPerspective(float* m, float fovY, float aspect, float nearZ, float farZ) {
        float f = 1.0f / tanf(fovY / 2.0f);
        memset(m, 0, 16 * sizeof(float));
        m[0] = f / aspect;
        m[5] = f;
        m[10] = farZ / (nearZ - farZ);
        m[11] = -1.0f;
        m[14] = (nearZ * farZ) / (nearZ - farZ);
    }

    void matTranslate(float* m, float x, float y, float z) {
        matIdentity(m);
        m[12] = x; m[13] = y; m[14] = z;
    }

    void updateUniforms(int width, int height, float angle) {
        float rotY[16], rotX[16], model[16];
        matRotateY(rotY, angle);
        matRotateX(rotX, angle * 0.7f);
        matMultiply(model, rotX, rotY);

        float view[16];
        matTranslate(view, 0.0f, 0.0f, -4.0f);

        float proj[16];
        float aspect = static_cast<float>(width) / static_cast<float>(height);
        matPerspective(proj, 3.14159f / 4.0f, aspect, 0.1f, 100.0f);

        float mv[16], mvp[16];
        matMultiply(mv, view, model);
        matMultiply(mvp, proj, mv);

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, mvp, 64);
    }

    void createResources() {
        WGPUDevice device = ctx_.device();

        // Shader
        const char* shaderSource = R"(
struct Uniforms { mvp: mat4x4f }
@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) color: vec3f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    output.position = uniforms.mvp * vec4f(in.position, 1.0);
    output.color = in.color;
    return output;
}

@fragment
fn fs_main(@location(0) color: vec3f) -> @location(0) vec4f {
    return vec4f(color, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Cube Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry bglEntry = {};
        bglEntry.binding = 0;
        bglEntry.visibility = WGPUShaderStage_Vertex;
        bglEntry.buffer.type = WGPUBufferBindingType_Uniform;
        bglEntry.buffer.minBindingSize = 64;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 1;
        bglDesc.entries = &bglEntry;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex attributes
        WGPUVertexAttribute attrs[2] = {};
        attrs[0].format = WGPUVertexFormat_Float32x3;
        attrs[0].offset = offsetof(Vertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = offsetof(Vertex, color);
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(Vertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 2;
        vertexLayout.attributes = attrs;

        // Use BGRA8Unorm to match the offscreen texture format
        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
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
        pipelineDesc.label = toStringView("Cube Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        // Cube vertices
        static const Vertex vertices[] = {
            // Front face - red
            {{-1, -1,  1}, {1.0f, 0.3f, 0.3f}},
            {{ 1, -1,  1}, {1.0f, 0.3f, 0.3f}},
            {{ 1,  1,  1}, {1.0f, 0.3f, 0.3f}},
            {{-1, -1,  1}, {1.0f, 0.3f, 0.3f}},
            {{ 1,  1,  1}, {1.0f, 0.3f, 0.3f}},
            {{-1,  1,  1}, {1.0f, 0.3f, 0.3f}},
            // Back face - green
            {{ 1, -1, -1}, {0.3f, 1.0f, 0.3f}},
            {{-1, -1, -1}, {0.3f, 1.0f, 0.3f}},
            {{-1,  1, -1}, {0.3f, 1.0f, 0.3f}},
            {{ 1, -1, -1}, {0.3f, 1.0f, 0.3f}},
            {{-1,  1, -1}, {0.3f, 1.0f, 0.3f}},
            {{ 1,  1, -1}, {0.3f, 1.0f, 0.3f}},
            // Top face - blue
            {{-1,  1,  1}, {0.3f, 0.3f, 1.0f}},
            {{ 1,  1,  1}, {0.3f, 0.3f, 1.0f}},
            {{ 1,  1, -1}, {0.3f, 0.3f, 1.0f}},
            {{-1,  1,  1}, {0.3f, 0.3f, 1.0f}},
            {{ 1,  1, -1}, {0.3f, 0.3f, 1.0f}},
            {{-1,  1, -1}, {0.3f, 0.3f, 1.0f}},
            // Bottom face - yellow
            {{-1, -1, -1}, {1.0f, 1.0f, 0.3f}},
            {{ 1, -1, -1}, {1.0f, 1.0f, 0.3f}},
            {{ 1, -1,  1}, {1.0f, 1.0f, 0.3f}},
            {{-1, -1, -1}, {1.0f, 1.0f, 0.3f}},
            {{ 1, -1,  1}, {1.0f, 1.0f, 0.3f}},
            {{-1, -1,  1}, {1.0f, 1.0f, 0.3f}},
            // Right face - magenta
            {{ 1, -1,  1}, {1.0f, 0.3f, 1.0f}},
            {{ 1, -1, -1}, {1.0f, 0.3f, 1.0f}},
            {{ 1,  1, -1}, {1.0f, 0.3f, 1.0f}},
            {{ 1, -1,  1}, {1.0f, 0.3f, 1.0f}},
            {{ 1,  1, -1}, {1.0f, 0.3f, 1.0f}},
            {{ 1,  1,  1}, {1.0f, 0.3f, 1.0f}},
            // Left face - cyan
            {{-1, -1, -1}, {0.3f, 1.0f, 1.0f}},
            {{-1, -1,  1}, {0.3f, 1.0f, 1.0f}},
            {{-1,  1,  1}, {0.3f, 1.0f, 1.0f}},
            {{-1, -1, -1}, {0.3f, 1.0f, 1.0f}},
            {{-1,  1,  1}, {0.3f, 1.0f, 1.0f}},
            {{-1,  1, -1}, {0.3f, 1.0f, 1.0f}},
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

        WGPUBindGroupEntry bgEntry = {};
        bgEntry.binding = 0;
        bgEntry.buffer = uniformBuffer_;
        bgEntry.size = 64;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 1;
        bgDesc.entries = &bgEntry;
        bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }
};

// Main application
class Offscreen3DDemo {
public:
    Offscreen3DDemo(mgfx::Context& ctx)
        : window_(ctx.windows()[0])
        , cubeRenderer_(ctx) {

        // Create offscreen 3D texture (will be resized on first render)
        offscreen_ = mgfx::Offscreen3DTexture::Create(
            ctx.device(), ctx.queue(),
            256, 256,  // Initial size, will resize
            WGPUTextureFormat_BGRA8Unorm,
            true  // with depth buffer
        );

        // Setup Skia render callback
        window_->setSkiaRenderCallback([this](SkCanvas* canvas) {
            onSkiaRender(canvas);
        });
    }

private:
    mgfx::Window* window_;
    CubeRenderer cubeRenderer_;
    std::unique_ptr<mgfx::Offscreen3DTexture> offscreen_;
    float angle_ = 0.0f;

    void onSkiaRender(SkCanvas* canvas) {
        // Update animation
        angle_ += 0.02f;

        int canvasWidth = canvas->imageInfo().width();
        int canvasHeight = canvas->imageInfo().height();

        // Draw gradient background
        SkPaint bgPaint;
        SkPoint pts[] = {{0, 0}, {0, static_cast<float>(canvasHeight)}};
        SkColor colors[] = {SkColorSetRGB(30, 30, 50), SkColorSetRGB(60, 60, 100)};
        bgPaint.setShader(SkGradientShader::MakeLinear(pts, colors, nullptr, 2, SkTileMode::kClamp));
        canvas->drawPaint(bgPaint);

        // Calculate 3D viewport size (fit nicely in window)
        int viewportSize = std::min(canvasWidth, canvasHeight) - 100;
        viewportSize = std::max(viewportSize, 100);

        // Resize offscreen texture if needed
        if (offscreen_->width() != viewportSize || offscreen_->height() != viewportSize) {
            offscreen_->resize(viewportSize, viewportSize);
        }

        // Render 3D cube to offscreen texture
        offscreen_->render(
            [this](WGPURenderPassEncoder encoder, int w, int h) {
                cubeRenderer_.render(encoder, w, h, angle_);
            },
            0.1f, 0.1f, 0.15f, 1.0f  // Dark blue-gray clear color
        );

        // Get the 3D render as a Skia image
        auto* graphiteRecorder = window_->graphiteRecorder();
        if (!graphiteRecorder) return;

        sk_sp<SkImage> cubeImage = offscreen_->makeImage(graphiteRecorder);
        if (!cubeImage) return;

        // Draw the 3D viewport with a nice frame
        float x = (canvasWidth - viewportSize) / 2.0f;
        float y = (canvasHeight - viewportSize) / 2.0f;

        // Shadow
        SkPaint shadowPaint;
        shadowPaint.setColor(SkColorSetARGB(80, 0, 0, 0));
        SkRect shadowRect = SkRect::MakeXYWH(x + 8, y + 8, viewportSize, viewportSize);
        canvas->drawRRect(SkRRect::MakeRectXY(shadowRect, 12, 12), shadowPaint);

        // Frame background
        SkPaint framePaint;
        framePaint.setColor(SkColorSetRGB(40, 40, 60));
        SkRect frameRect = SkRect::MakeXYWH(x - 4, y - 4, viewportSize + 8, viewportSize + 8);
        canvas->drawRRect(SkRRect::MakeRectXY(frameRect, 12, 12), framePaint);

        // Draw the 3D rendered image
        SkRect destRect = SkRect::MakeXYWH(x, y, viewportSize, viewportSize);
        canvas->save();
        canvas->clipRRect(SkRRect::MakeRectXY(destRect, 8, 8));
        canvas->drawImage(cubeImage, x, y, SkSamplingOptions(SkFilterMode::kLinear));
        canvas->restore();

        // Frame border
        SkPaint borderPaint;
        borderPaint.setStyle(SkPaint::kStroke_Style);
        borderPaint.setStrokeWidth(2);
        borderPaint.setColor(SkColorSetRGB(100, 100, 140));
        canvas->drawRRect(SkRRect::MakeRectXY(destRect, 8, 8), borderPaint);

        // Title text
        SkFont font;
        font.setSize(18);
        SkPaint textPaint;
        textPaint.setColor(SK_ColorWHITE);
        textPaint.setAntiAlias(true);
        canvas->drawString("WebGPU 3D -> Skia Image", x, y - 15, font, textPaint);

        // Info text
        font.setSize(14);
        textPaint.setColor(SkColorSetRGB(180, 180, 200));
        canvas->drawString("3D rendered to offscreen texture, composited as Skia image",
                           x, canvasHeight - y + 25, font, textPaint);
    }
};

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;

    mgfx::Config config;
    config.title = "Offscreen 3D to Skia Demo";
    config.width = 800;
    config.height = 600;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif

    mgfx::Context ctx(config);
    Offscreen3DDemo demo(ctx);

#ifdef MGFX_HAS_IMGUI
    ctx.windows()[0]->setImGuiCallback([]() {
        ImGui::Begin("Offscreen 3D Demo");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Separator();
        ImGui::TextWrapped(
            "This demo renders a 3D spinning cube to an offscreen "
            "WebGPU texture, then wraps it as a Skia image and "
            "draws it to the canvas.\n\n"
            "This technique enables embedding 3D views in Skia-based "
            "2D UIs, such as audio plugin interfaces."
        );
        ImGui::End();
    });
#endif

    ctx.run();
    return 0;
}
