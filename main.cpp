#include "src/mgfx.h"
#include <SDL3/SDL.h>
#include <webgpu/webgpu.h>
#include <cstring>
#include <cmath>
#include <atomic>

// Helper to convert const char* to WGPUStringView
static WGPUStringView toStringView(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

const char* shaderSource = R"(
struct Uniforms {
    angle: f32,
    scale: f32,
    offset: vec2f,
}
@group(0) @binding(0) var<uniform> uniforms: Uniforms;

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> @builtin(position) vec4f {
    var pos = array<vec2f, 3>(
        vec2f( 0.0,  0.5),
        vec2f(-0.5, -0.5),
        vec2f( 0.5, -0.5)
    );
    let p = pos[vertexIndex];
    let c = cos(uniforms.angle);
    let s = sin(uniforms.angle);
    let rotated = vec2f(p.x * c - p.y * s, p.x * s + p.y * c);
    return vec4f(rotated * uniforms.scale + uniforms.offset, 0.0, 1.0);
}

@fragment
fn fs_main() -> @location(0) vec4f {
    return vec4f(1.0, 0.3, 0.0, 1.0);  // Orange
}
)";

struct Uniforms {
    float angle;
    float scale;
    float offsetX;
    float offsetY;
};

class TriangleDemo {
public:
    TriangleDemo(mgfx::Context& ctx) : ctx_(ctx) {
        createPipeline();
        startTime_ = SDL_GetTicks();
    }

    ~TriangleDemo() {
        wgpuRenderPipelineRelease(pipeline_);
        wgpuPipelineLayoutRelease(pipelineLayout_);
        wgpuBindGroupRelease(bindGroup_);
        wgpuBindGroupLayoutRelease(bindGroupLayout_);
        wgpuBufferRelease(uniformBuffer_);
        wgpuShaderModuleRelease(shaderModule_);
    }

    void onRender(WGPURenderPassEncoder encoder) {
        // Update uniforms
        float time = (SDL_GetTicks() - startTime_) / 1000.0f;
        Uniforms uniforms = {};
        uniforms.angle = time;
        uniforms.scale = scale_;
        uniforms.offsetX = offsetX_;
        uniforms.offsetY = offsetY_;
        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(Uniforms));

        // Draw
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 3, 1, 0, 0);
    }

    void onEvent(const mgfx::Event& event) {
        switch (event.type) {
            case mgfx::Event::Type::MouseButtonDown:
                if (event.button.button == 1) {
                    dragging_ = true;
                    lastMouseX_ = event.button.x;
                    lastMouseY_ = event.button.y;
                }
                break;

            case mgfx::Event::Type::MouseButtonUp:
                if (event.button.button == 1) {
                    dragging_ = false;
                }
                break;

            case mgfx::Event::Type::MouseMotion:
                if (dragging_) {
                    float dx = event.motion.x - lastMouseX_;
                    float dy = event.motion.y - lastMouseY_;
                    // Convert to NDC - use window logical size
                    offsetX_ += dx / (ctx_.width() / 4.0f);  // Approximate for HiDPI
                    offsetY_ -= dy / (ctx_.height() / 4.0f);
                    lastMouseX_ = event.motion.x;
                    lastMouseY_ = event.motion.y;
                }
                break;

            case mgfx::Event::Type::MouseWheel:
                scale_ *= (1.0f + event.wheel.y * 0.1f);
                if (scale_ < 0.1f) scale_ = 0.1f;
                if (scale_ > 10.0f) scale_ = 10.0f;
                break;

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
    mgfx::Context& ctx_;

    // WebGPU resources
    WGPUShaderModule shaderModule_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;
    WGPUPipelineLayout pipelineLayout_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;

    // State
    Uint64 startTime_ = 0;
    float offsetX_ = 0, offsetY_ = 0;
    float scale_ = 1.0f;
    bool dragging_ = false;
    float lastMouseX_ = 0, lastMouseY_ = 0;
    bool shouldClose_ = false;

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        // Create shader module
        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Triangle Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Create uniform buffer
        WGPUBufferDescriptor bufferDesc = {};
        bufferDesc.label = toStringView("Uniforms");
        bufferDesc.size = sizeof(Uniforms);
        bufferDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &bufferDesc);

        // Create bind group layout
        WGPUBindGroupLayoutEntry bindGroupLayoutEntry = {};
        bindGroupLayoutEntry.binding = 0;
        bindGroupLayoutEntry.visibility = WGPUShaderStage_Vertex;
        bindGroupLayoutEntry.buffer.type = WGPUBufferBindingType_Uniform;
        bindGroupLayoutEntry.buffer.minBindingSize = sizeof(Uniforms);

        WGPUBindGroupLayoutDescriptor bindGroupLayoutDesc = {};
        bindGroupLayoutDesc.label = toStringView("Bind Group Layout");
        bindGroupLayoutDesc.entryCount = 1;
        bindGroupLayoutDesc.entries = &bindGroupLayoutEntry;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bindGroupLayoutDesc);

        // Create bind group
        WGPUBindGroupEntry bindGroupEntry = {};
        bindGroupEntry.binding = 0;
        bindGroupEntry.buffer = uniformBuffer_;
        bindGroupEntry.offset = 0;
        bindGroupEntry.size = sizeof(Uniforms);

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.label = toStringView("Bind Group");
        bindGroupDesc.layout = bindGroupLayout_;
        bindGroupDesc.entryCount = 1;
        bindGroupDesc.entries = &bindGroupEntry;
        bindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        // Create pipeline layout
        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.label = toStringView("Pipeline Layout");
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
        pipelineDesc.label = toStringView("Triangle Pipeline");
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
    config.title = "MGFX Triangle Demo";
    config.width = 640;
    config.height = 480;

    mgfx::Context ctx(config);
    TriangleDemo demo(ctx);

    ctx.setRenderCallback([&](WGPURenderPassEncoder encoder) {
        demo.onRender(encoder);
    });

    ctx.setEventCallback([&](const mgfx::Event& event) {
        demo.onEvent(event);
    });

    ctx.run();  // Blocks until window closed (runs on main thread)

    return 0;
}
