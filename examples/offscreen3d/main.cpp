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

    void render(WGPURenderPassEncoder encoder, int width, int height,
                 float angle, const glm::mat4& view) {
        updateUniforms(width, height, angle, view);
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

        // Draw colorful sweep gradient background
        SkPaint bgPaint;
        SkPoint center = {canvasWidth / 2.0f, canvasHeight / 2.0f};
        SkColor colors[] = {
            SkColorSetRGB(255, 100, 150),  // Pink
            SkColorSetRGB(255, 180, 80),   // Orange
            SkColorSetRGB(255, 240, 100),  // Yellow
            SkColorSetRGB(100, 255, 150),  // Green
            SkColorSetRGB(80, 200, 255),   // Cyan
            SkColorSetRGB(150, 100, 255),  // Purple
            SkColorSetRGB(255, 100, 150),  // Pink (wrap)
        };
        float positions[] = {0.0f, 0.17f, 0.33f, 0.5f, 0.67f, 0.83f, 1.0f};
        bgPaint.setShader(SkGradientShader::MakeSweep(
            center.x(), center.y(), colors, positions, 7));
        canvas->drawPaint(bgPaint);

        // Calculate 3D viewport size (fit nicely in window)
        int viewportSize = std::min(canvasWidth, canvasHeight) - 100;
        viewportSize = std::max(viewportSize, 100);

        // Store viewport bounds for click detection
        viewportX_ = (canvasWidth - viewportSize) / 2.0f;
        viewportY_ = (canvasHeight - viewportSize) / 2.0f;
        viewportSize_ = static_cast<float>(viewportSize);

        // Resize offscreen texture if needed
        if (offscreen_->width() != viewportSize || offscreen_->height() != viewportSize) {
            offscreen_->resize(viewportSize, viewportSize);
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

        // Title text
        SkFont font;
        font.setSize(18);
        SkPaint textPaint;
        textPaint.setColor(SK_ColorWHITE);
        textPaint.setAntiAlias(true);
        canvas->drawString("WebGPU 3D -> Skia Image", viewportX_, viewportY_ - 15, font, textPaint);

        // Info text
        font.setSize(14);
        textPaint.setColor(SkColorSetRGB(180, 180, 200));
        canvas->drawString("Space: spin | Drag/Arrows: orbit | W/S/Scroll: zoom",
                           viewportX_, canvasHeight - viewportY_ + 25, font, textPaint);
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
    ctx.windows()[0]->setImGuiCallback([&demo]() {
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
        ImGui::End();
    });
#endif

    ctx.run();
    return 0;
}
