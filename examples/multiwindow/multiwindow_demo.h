#pragma once

#include <mgfx/mgfx.h>
#include <webgpu/webgpu.h>
#include <memory>

#ifdef MGFX_HAS_WEBVIEW
namespace mgfx { class WebView; }
#endif

class MultiWindowDemo {
public:
    explicit MultiWindowDemo(mgfx::Context& ctx);
    ~MultiWindowDemo();

    // Non-copyable
    MultiWindowDemo(const MultiWindowDemo&) = delete;
    MultiWindowDemo& operator=(const MultiWindowDemo&) = delete;

    void onTriangleRender(WGPURenderPassEncoder encoder);
    void onCubeRender(WGPURenderPassEncoder encoder);
    void onImGui();
    void update();

private:
    mgfx::Context& ctx_;
    mgfx::WindowRef mainWindow_ = nullptr;
    mgfx::WindowRef cubeWindow_ = nullptr;

#ifdef MGFX_HAS_WEBVIEW
    mgfx::WindowRef webViewWindow_ = nullptr;
    std::unique_ptr<mgfx::WebView> webView_;
    void openWebViewWindow();
    void closeWebViewWindow();
#endif

    // Triangle resources
    WGPUShaderModule triangleShader_ = nullptr;
    WGPURenderPipeline trianglePipeline_ = nullptr;

    // Cube resources
    WGPUShaderModule cubeShader_ = nullptr;
    WGPURenderPipeline cubePipeline_ = nullptr;
    WGPUBuffer cubeVertexBuffer_ = nullptr;
    WGPUBuffer cubeUniformBuffer_ = nullptr;
    WGPUBindGroup cubeBindGroup_ = nullptr;
    WGPUBindGroupLayout cubeBindGroupLayout_ = nullptr;

    float cubeRotation_ = 0.0f;

    void createTrianglePipeline();
    void createCubePipeline();
    void createCubeBuffers();
    void updateCubeUniforms();
    void openCubeWindow();
    void closeCubeWindow();
};
