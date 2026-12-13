#include "multiwindow_demo.h"
#include <mgfx/mgfx_log.h>
#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif
#ifdef MGFX_HAS_WEBVIEW
#include <mgfx/mgfx_webview.h>
#include <SDL3/SDL.h>
#endif
#include <cstring>
#include <cmath>

namespace {

WGPUStringView toStringView(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

const char* triangleShaderSource = R"(
struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var positions = array<vec2f, 3>(
        vec2f( 0.0,  0.5),
        vec2f(-0.5, -0.5),
        vec2f( 0.5, -0.5)
    );

    var colors = array<vec3f, 3>(
        vec3f(1.0, 0.0, 0.0),
        vec3f(0.0, 1.0, 0.0),
        vec3f(0.0, 0.0, 1.0)
    );

    var output: VertexOutput;
    output.position = vec4f(positions[vertexIndex], 0.0, 1.0);
    output.color = colors[vertexIndex];
    return output;
}

@fragment
fn fs_main(@location(0) color: vec3f) -> @location(0) vec4f {
    return vec4f(color, 1.0);
}
)";

const char* cubeShaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
}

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

struct CubeVertex {
    float position[3];
    float color[3];
};

// Cube vertices - 36 vertices (6 faces × 2 triangles × 3 vertices)
// Each face has CCW winding when viewed from outside
// Matching WebGPU samples approach
const CubeVertex cubeVertices[] = {
    // Front face (z = 1) - red - CCW from +Z
    {{-1, -1,  1}, {1.0f, 0.0f, 0.0f}},
    {{ 1, -1,  1}, {1.0f, 0.0f, 0.0f}},
    {{ 1,  1,  1}, {1.0f, 0.0f, 0.0f}},
    {{-1, -1,  1}, {1.0f, 0.0f, 0.0f}},
    {{ 1,  1,  1}, {1.0f, 0.0f, 0.0f}},
    {{-1,  1,  1}, {1.0f, 0.0f, 0.0f}},

    // Back face (z = -1) - green - CCW from -Z
    {{ 1, -1, -1}, {0.0f, 1.0f, 0.0f}},
    {{-1, -1, -1}, {0.0f, 1.0f, 0.0f}},
    {{-1,  1, -1}, {0.0f, 1.0f, 0.0f}},
    {{ 1, -1, -1}, {0.0f, 1.0f, 0.0f}},
    {{-1,  1, -1}, {0.0f, 1.0f, 0.0f}},
    {{ 1,  1, -1}, {0.0f, 1.0f, 0.0f}},

    // Top face (y = 1) - blue - CCW from +Y
    {{-1,  1,  1}, {0.0f, 0.0f, 1.0f}},
    {{ 1,  1,  1}, {0.0f, 0.0f, 1.0f}},
    {{ 1,  1, -1}, {0.0f, 0.0f, 1.0f}},
    {{-1,  1,  1}, {0.0f, 0.0f, 1.0f}},
    {{ 1,  1, -1}, {0.0f, 0.0f, 1.0f}},
    {{-1,  1, -1}, {0.0f, 0.0f, 1.0f}},

    // Bottom face (y = -1) - yellow - CCW from -Y
    {{-1, -1, -1}, {1.0f, 1.0f, 0.0f}},
    {{ 1, -1, -1}, {1.0f, 1.0f, 0.0f}},
    {{ 1, -1,  1}, {1.0f, 1.0f, 0.0f}},
    {{-1, -1, -1}, {1.0f, 1.0f, 0.0f}},
    {{ 1, -1,  1}, {1.0f, 1.0f, 0.0f}},
    {{-1, -1,  1}, {1.0f, 1.0f, 0.0f}},

    // Right face (x = 1) - magenta - CCW from +X
    {{ 1, -1,  1}, {1.0f, 0.0f, 1.0f}},
    {{ 1, -1, -1}, {1.0f, 0.0f, 1.0f}},
    {{ 1,  1, -1}, {1.0f, 0.0f, 1.0f}},
    {{ 1, -1,  1}, {1.0f, 0.0f, 1.0f}},
    {{ 1,  1, -1}, {1.0f, 0.0f, 1.0f}},
    {{ 1,  1,  1}, {1.0f, 0.0f, 1.0f}},

    // Left face (x = -1) - cyan - CCW from -X
    {{-1, -1, -1}, {0.0f, 1.0f, 1.0f}},
    {{-1, -1,  1}, {0.0f, 1.0f, 1.0f}},
    {{-1,  1,  1}, {0.0f, 1.0f, 1.0f}},
    {{-1, -1, -1}, {0.0f, 1.0f, 1.0f}},
    {{-1,  1,  1}, {0.0f, 1.0f, 1.0f}},
    {{-1,  1, -1}, {0.0f, 1.0f, 1.0f}},
};

constexpr uint32_t cubeVertexCount = sizeof(cubeVertices) / sizeof(cubeVertices[0]);

// Column-major matrix math for WGSL
// Access: m[col * 4 + row] or m[col][row]

void matIdentity(float* m) {
    memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

void matRotateY(float* m, float angle) {
    float c = cosf(angle);
    float s = sinf(angle);
    matIdentity(m);
    // Column-major rotation around Y
    m[0] = c;    // col 0, row 0
    m[2] = -s;   // col 0, row 2
    m[8] = s;    // col 2, row 0
    m[10] = c;   // col 2, row 2
}

void matRotateX(float* m, float angle) {
    float c = cosf(angle);
    float s = sinf(angle);
    matIdentity(m);
    // Column-major rotation around X
    m[5] = c;    // col 1, row 1
    m[6] = s;    // col 1, row 2
    m[9] = -s;   // col 2, row 1
    m[10] = c;   // col 2, row 2
}

void matMultiply(float* result, const float* a, const float* b) {
    // Column-major: result = a * b
    // result[col][row] = sum over k of a[k][row] * b[col][k]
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
    // WebGPU uses Z clip range [0, 1]
    // Column-major perspective matrix
    float f = 1.0f / tanf(fovY / 2.0f);
    memset(m, 0, 16 * sizeof(float));
    m[0] = f / aspect;                         // col 0, row 0
    m[5] = f;                                  // col 1, row 1
    m[10] = farZ / (nearZ - farZ);             // col 2, row 2
    m[11] = -1.0f;                             // col 2, row 3
    m[14] = (nearZ * farZ) / (nearZ - farZ);   // col 3, row 2
}

void matTranslate(float* m, float x, float y, float z) {
    matIdentity(m);
    // Column-major: translation in column 3
    m[12] = x;   // col 3, row 0
    m[13] = y;   // col 3, row 1
    m[14] = z;   // col 3, row 2
}

} // anonymous namespace

MultiWindowDemo::MultiWindowDemo(mgfx::Context& ctx) : ctx_(ctx), mainWindow_(ctx.windows()[0]) {
    createTrianglePipeline();
}

MultiWindowDemo::~MultiWindowDemo() {
    closeCubeWindow();
#ifdef MGFX_HAS_WEBVIEW
    closeWebViewWindow();
#endif

    if (trianglePipeline_) wgpuRenderPipelineRelease(trianglePipeline_);
    if (triangleShader_) wgpuShaderModuleRelease(triangleShader_);
}

void MultiWindowDemo::onTriangleRender(WGPURenderPassEncoder encoder) {
    wgpuRenderPassEncoderSetPipeline(encoder, trianglePipeline_);
    wgpuRenderPassEncoderDraw(encoder, 3, 1, 0, 0);
}

void MultiWindowDemo::onCubeRender(WGPURenderPassEncoder encoder) {
    if (!cubePipeline_) {
        mgfx::log::error("Cube pipeline not created!");
        return;
    }
    if (!cubeBindGroup_) {
        mgfx::log::error("Cube bind group not created!");
        return;
    }

    wgpuRenderPassEncoderSetPipeline(encoder, cubePipeline_);
    wgpuRenderPassEncoderSetBindGroup(encoder, 0, cubeBindGroup_, 0, nullptr);
    wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, cubeVertexBuffer_, 0, sizeof(cubeVertices));
    wgpuRenderPassEncoderDraw(encoder, cubeVertexCount, 1, 0, 0);
}

void MultiWindowDemo::onImGui() {
#ifdef MGFX_HAS_IMGUI
    ImGui::Begin("Multi-Window Demo");
    ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
    ImGui::Separator();

    if (cubeWindow_ == nullptr) {
        if (ImGui::Button("Open Cube Window")) {
            openCubeWindow();
        }
    } else {
        if (ImGui::Button("Close Cube Window")) {
            closeCubeWindow();
        }
        ImGui::SliderFloat("Rotation Speed", &cubeRotation_, 0.0f, 10.0f);
    }

#ifdef MGFX_HAS_WEBVIEW
    ImGui::Separator();
    if (webViewWindow_ == nullptr) {
        if (ImGui::Button("Open WebView Window")) {
            openWebViewWindow();
        }
    } else {
        if (ImGui::Button("Close WebView Window")) {
            closeWebViewWindow();
        }
    }
#endif

    ImGui::End();
#endif
}

void MultiWindowDemo::update() {
    if (cubeWindow_ && !cubeWindow_->shouldClose()) {
        updateCubeUniforms();
    } else if (cubeWindow_ && cubeWindow_->shouldClose()) {
        closeCubeWindow();
    }

#ifdef MGFX_HAS_WEBVIEW
    if (webViewWindow_ && webViewWindow_->shouldClose()) {
        closeWebViewWindow();
    }
#endif
}

void MultiWindowDemo::createTrianglePipeline() {
    WGPUDevice device = ctx_.device();

    WGPUShaderSourceWGSL wgslSource = {};
    wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgslSource.code = toStringView(triangleShaderSource);

    WGPUShaderModuleDescriptor shaderDesc = {};
    shaderDesc.nextInChain = &wgslSource.chain;
    shaderDesc.label = toStringView("Triangle Shader");
    triangleShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

    WGPUColorTargetState colorTarget = {};
    colorTarget.format = mainWindow_->surfaceFormat();
    colorTarget.writeMask = WGPUColorWriteMask_All;

    WGPUFragmentState fragmentState = {};
    fragmentState.module = triangleShader_;
    fragmentState.entryPoint = toStringView("fs_main");
    fragmentState.targetCount = 1;
    fragmentState.targets = &colorTarget;

    WGPURenderPipelineDescriptor pipelineDesc = {};
    pipelineDesc.label = toStringView("Triangle Pipeline");
    pipelineDesc.vertex.module = triangleShader_;
    pipelineDesc.vertex.entryPoint = toStringView("vs_main");
    pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
    pipelineDesc.primitive.cullMode = WGPUCullMode_None;
    pipelineDesc.multisample.count = 1;
    pipelineDesc.multisample.mask = ~0u;
    pipelineDesc.fragment = &fragmentState;

    trianglePipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
}

void MultiWindowDemo::createCubePipeline() {
    WGPUDevice device = ctx_.device();

    // Create shader
    WGPUShaderSourceWGSL wgslSource = {};
    wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgslSource.code = toStringView(cubeShaderSource);

    WGPUShaderModuleDescriptor shaderDesc = {};
    shaderDesc.nextInChain = &wgslSource.chain;
    shaderDesc.label = toStringView("Cube Shader");
    cubeShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

    // Create bind group layout
    WGPUBindGroupLayoutEntry bglEntry = {};
    bglEntry.binding = 0;
    bglEntry.visibility = WGPUShaderStage_Vertex;
    bglEntry.buffer.type = WGPUBufferBindingType_Uniform;
    bglEntry.buffer.minBindingSize = 64; // mat4x4f

    WGPUBindGroupLayoutDescriptor bglDesc = {};
    bglDesc.entryCount = 1;
    bglDesc.entries = &bglEntry;
    cubeBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

    // Create pipeline layout
    WGPUPipelineLayoutDescriptor plDesc = {};
    plDesc.bindGroupLayoutCount = 1;
    plDesc.bindGroupLayouts = &cubeBindGroupLayout_;
    WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

    // Vertex attributes
    WGPUVertexAttribute attrs[2] = {};
    attrs[0].format = WGPUVertexFormat_Float32x3;
    attrs[0].offset = offsetof(CubeVertex, position);
    attrs[0].shaderLocation = 0;
    attrs[1].format = WGPUVertexFormat_Float32x3;
    attrs[1].offset = offsetof(CubeVertex, color);
    attrs[1].shaderLocation = 1;

    WGPUVertexBufferLayout vertexLayout = {};
    vertexLayout.arrayStride = sizeof(CubeVertex);
    vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
    vertexLayout.attributeCount = 2;
    vertexLayout.attributes = attrs;

    WGPUColorTargetState colorTarget = {};
    colorTarget.format = cubeWindow_->surfaceFormat();
    colorTarget.writeMask = WGPUColorWriteMask_All;

    WGPUFragmentState fragmentState = {};
    fragmentState.module = cubeShader_;
    fragmentState.entryPoint = toStringView("fs_main");
    fragmentState.targetCount = 1;
    fragmentState.targets = &colorTarget;

    // No depth buffer for simplicity

    WGPURenderPipelineDescriptor pipelineDesc = {};
    pipelineDesc.label = toStringView("Cube Pipeline");
    pipelineDesc.layout = pipelineLayout;
    pipelineDesc.vertex.module = cubeShader_;
    pipelineDesc.vertex.entryPoint = toStringView("vs_main");
    pipelineDesc.vertex.bufferCount = 1;
    pipelineDesc.vertex.buffers = &vertexLayout;
    pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
    pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
    pipelineDesc.multisample.count = 1;
    pipelineDesc.multisample.mask = ~0u;
    pipelineDesc.fragment = &fragmentState;

    cubePipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

    wgpuPipelineLayoutRelease(pipelineLayout);
}

void MultiWindowDemo::createCubeBuffers() {
    WGPUDevice device = ctx_.device();

    // Vertex buffer
    WGPUBufferDescriptor vbDesc = {};
    vbDesc.size = sizeof(cubeVertices);
    vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
    cubeVertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
    wgpuQueueWriteBuffer(ctx_.queue(), cubeVertexBuffer_, 0, cubeVertices, sizeof(cubeVertices));

    // Uniform buffer
    WGPUBufferDescriptor ubDesc = {};
    ubDesc.size = 64; // mat4x4f
    ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    cubeUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

    // Bind group
    WGPUBindGroupEntry bgEntry = {};
    bgEntry.binding = 0;
    bgEntry.buffer = cubeUniformBuffer_;
    bgEntry.size = 64;

    WGPUBindGroupDescriptor bgDesc = {};
    bgDesc.layout = cubeBindGroupLayout_;
    bgDesc.entryCount = 1;
    bgDesc.entries = &bgEntry;
    cubeBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
}

void MultiWindowDemo::updateCubeUniforms() {
    static float angle = 0.0f;
    angle += 0.016f * cubeRotation_; // ~60fps

    float rotY[16], rotX[16], model[16];
    matRotateY(rotY, angle);
    matRotateX(rotX, angle * 0.7f);
    matMultiply(model, rotX, rotY);

    float view[16];
    matTranslate(view, 0.0f, 0.0f, -5.0f);

    float proj[16];
    float aspect = static_cast<float>(cubeWindow_->width()) / static_cast<float>(cubeWindow_->height());
    matPerspective(proj, 3.14159f / 4.0f, aspect, 0.1f, 100.0f);

    float mv[16], mvp[16];
    matMultiply(mv, view, model);
    matMultiply(mvp, proj, mv);

    wgpuQueueWriteBuffer(ctx_.queue(), cubeUniformBuffer_, 0, mvp, 64);
}

void MultiWindowDemo::openCubeWindow() {
    if (cubeWindow_) return;

    mgfx::Config config;
    config.title = "Cube Window";
    config.width = 400;
    config.height = 400;

    cubeWindow_ = ctx_.createWindow(config);
    if (!cubeWindow_) return;

    // Set up cube rendering
    createCubePipeline();
    createCubeBuffers();
    cubeRotation_ = 1.0f;

    // Initialize uniforms before first render
    updateCubeUniforms();

    cubeWindow_->setRenderCallback([this](WGPURenderPassEncoder encoder) {
        onCubeRender(encoder);
    });
}

void MultiWindowDemo::closeCubeWindow() {
    // Clean up cube resources even if the native window was closed first.
    if (cubeBindGroup_) { wgpuBindGroupRelease(cubeBindGroup_); cubeBindGroup_ = nullptr; }
    if (cubeBindGroupLayout_) { wgpuBindGroupLayoutRelease(cubeBindGroupLayout_); cubeBindGroupLayout_ = nullptr; }
    if (cubeUniformBuffer_) { wgpuBufferRelease(cubeUniformBuffer_); cubeUniformBuffer_ = nullptr; }
    if (cubeVertexBuffer_) { wgpuBufferRelease(cubeVertexBuffer_); cubeVertexBuffer_ = nullptr; }
    if (cubePipeline_) { wgpuRenderPipelineRelease(cubePipeline_); cubePipeline_ = nullptr; }
    if (cubeShader_) { wgpuShaderModuleRelease(cubeShader_); cubeShader_ = nullptr; }

    ctx_.destroyWindow(cubeWindow_);
    cubeWindow_ = nullptr;
}

#ifdef MGFX_HAS_WEBVIEW

namespace {
void* getNativeWindowHandle(SDL_Window* sdlWindow) {
    if (!sdlWindow) return nullptr;
#ifdef __APPLE__
    return SDL_GetPointerProperty(
        SDL_GetWindowProperties(sdlWindow),
        SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,
        nullptr
    );
#elif defined(_WIN32)
    return SDL_GetPointerProperty(
        SDL_GetWindowProperties(sdlWindow),
        SDL_PROP_WINDOW_WIN32_HWND_POINTER,
        nullptr
    );
#elif defined(__linux__)
    // Linux WebViews draw through the window that owns the SDL window
    return sdlWindow;
#else
    return nullptr;
#endif
}
} // namespace

void MultiWindowDemo::openWebViewWindow() {
    if (webViewWindow_) return;

    // Create a window for the WebView
    mgfx::Config config;
    config.title = "WebView Window";
    config.width = 500;
    config.height = 400;

    webViewWindow_ = ctx_.createWindow(config);
    if (!webViewWindow_) return;

    // Create WebView (no custom scheme needed for inline HTML)
    mgfx::WebViewConfig wvConfig;
    wvConfig.opaque = true;
    wvConfig.enableDevTools = true;

    webView_ = std::make_unique<mgfx::WebView>(wvConfig);

    // Set up message callback
    webView_->setMessageCallback([](const std::string& json) {
        mgfx::log::info("WebView message: {}", json);
    });

    // Load inline HTML when ready
    webView_->setReadyCallback([this]() {
        webView_->loadHTML(R"HTML(
<!DOCTYPE html>
<html>
<head>
    <title>WebView in Multi-Window Demo</title>
    <style>
        body {
            font-family: -apple-system, system-ui, sans-serif;
            display: flex;
            flex-direction: column;
            justify-content: center;
            align-items: center;
            min-height: 100vh;
            margin: 0;
            background: linear-gradient(135deg, #74ebd5 0%, #acb6e5 100%);
            color: #333;
        }
        .container { text-align: center; padding: 20px; }
        h1 { font-size: 1.5em; margin-bottom: 0.5em; color: #2c3e50; }
        p { font-size: 0.9em; color: #555; margin: 10px 0; }
        button {
            padding: 10px 20px;
            font-size: 14px;
            border: none;
            border-radius: 6px;
            background: #3498db;
            color: white;
            cursor: pointer;
            margin: 5px;
            transition: background 0.2s;
        }
        button:hover { background: #2980b9; }
        #counter { font-size: 2em; color: #2c3e50; margin: 20px 0; }
    </style>
</head>
<body>
    <div class="container">
        <h1>WebView Window</h1>
        <p>This is inline HTML loaded in a separate MGFX window</p>
        <div id="counter">0</div>
        <button onclick="increment()">Increment</button>
        <button onclick="decrement()">Decrement</button>
        <button onclick="sendToApp()">Send to C++</button>
    </div>
    <script>
        let count = 0;
        function increment() {
            count++;
            document.getElementById('counter').textContent = count;
        }
        function decrement() {
            count--;
            document.getElementById('counter').textContent = count;
        }
        function sendToApp() {
            mgfx.send({ type: 'counter', value: count });
        }
    </script>
</body>
</html>
)HTML");
    });

    // Get native handle and open WebView
    void* nativeHandle = getNativeWindowHandle(webViewWindow_->sdlWindow());
    if (nativeHandle) {
        webView_->open(nativeHandle, 0, 0,
                      static_cast<float>(webViewWindow_->width()),
                      static_cast<float>(webViewWindow_->height()),
                      webViewWindow_->displayScale());
    }

    // WebView covers the whole window, but we need a render callback for MGFX
    webViewWindow_->setRenderCallback([](WGPURenderPassEncoder) {
        // WebView handles its own rendering
    });

    // Handle window resize
    webViewWindow_->setEventCallback([this](const mgfx::Event& event) {
        if (event.type == mgfx::Event::Type::WindowResized && webView_) {
            webView_->setBounds(0, 0,
                               static_cast<float>(webViewWindow_->width()),
                               static_cast<float>(webViewWindow_->height()),
                               webViewWindow_->displayScale());
        }
    });
}

void MultiWindowDemo::closeWebViewWindow() {
    if (!webViewWindow_) return;

    // Just destroy the window - don't touch WebView yet
    ctx_.destroyWindow(webViewWindow_);
    webViewWindow_ = nullptr;

    // Don't reset webView_ for now to test if that's the issue
    // webView_.reset();
}

#endif // MGFX_HAS_WEBVIEW
