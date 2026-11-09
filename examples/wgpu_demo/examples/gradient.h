#pragma once

#include "../example.h"
#include <imgui.h>
#include <cmath>

// Animated gradient example - demonstrates uniforms and animation
class GradientExample : public Example {
public:
    explicit GradientExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createPipeline();
        createBuffers();
    }

    ~GradientExample() override {
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Animated Gradient"; }

    const char* description() const override {
        return "Animated full-screen gradient:\n"
               "- Fragment shader color computation\n"
               "- Time-based animation via uniforms\n"
               "- Smooth color interpolation\n"
               "- Customizable colors and speed";
    }

    void onUpdate(float deltaTime) override {
        time_ += deltaTime * speed_;
        updateUniforms();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0,
                                              sizeof(float) * 2 * 6);
        wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
    }

    void onImGui() override {
        ImGui::SliderFloat("Speed", &speed_, 0.0f, 3.0f);
        ImGui::ColorEdit3("Color 1", color1_);
        ImGui::ColorEdit3("Color 2", color2_);

        const char* patterns[] = {"Linear", "Radial", "Diagonal", "Wave"};
        ImGui::Combo("Pattern", &pattern_, patterns, 4);

        if (ImGui::Button("Reset")) {
            time_ = 0.0f;
            color1_[0] = 0.2f; color1_[1] = 0.0f; color1_[2] = 0.5f;
            color2_[0] = 1.0f; color2_[1] = 0.5f; color2_[2] = 0.0f;
        }
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    float time_ = 0.0f;
    float speed_ = 1.0f;
    float color1_[3] = {0.2f, 0.0f, 0.5f};  // Purple
    float color2_[3] = {1.0f, 0.5f, 0.0f};  // Orange
    int pattern_ = 0;

    // Uniforms struct - must match shader
    struct Uniforms {
        float time;
        float pattern;
        float padding[2];  // Align to 16 bytes
        float color1[4];   // Use vec4 for alignment
        float color2[4];
    };

    void updateUniforms() {
        Uniforms uniforms;
        uniforms.time = time_;
        uniforms.pattern = static_cast<float>(pattern_);
        uniforms.padding[0] = 0.0f;
        uniforms.padding[1] = 0.0f;
        uniforms.color1[0] = color1_[0];
        uniforms.color1[1] = color1_[1];
        uniforms.color1[2] = color1_[2];
        uniforms.color1[3] = 1.0f;
        uniforms.color2[0] = color2_[0];
        uniforms.color2[1] = color2_[1];
        uniforms.color2[2] = color2_[2];
        uniforms.color2[3] = 1.0f;

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(Uniforms));
    }

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    time: f32,
    pattern: f32,
    padding: vec2f,
    color1: vec4f,
    color2: vec4f,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@location(0) position: vec2f) -> VertexOutput {
    var output: VertexOutput;
    output.position = vec4f(position, 0.0, 1.0);
    output.uv = position * 0.5 + 0.5;  // Convert to 0-1 range
    return output;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    var t: f32;

    // Different gradient patterns
    if (uniforms.pattern < 0.5) {
        // Linear vertical gradient with animation
        t = uv.y + sin(uniforms.time) * 0.3;
    } else if (uniforms.pattern < 1.5) {
        // Radial gradient
        let center = vec2f(0.5 + sin(uniforms.time) * 0.2, 0.5 + cos(uniforms.time) * 0.2);
        t = length(uv - center) * 1.5;
    } else if (uniforms.pattern < 2.5) {
        // Diagonal gradient
        t = (uv.x + uv.y) * 0.5 + sin(uniforms.time) * 0.3;
    } else {
        // Wave pattern
        t = uv.y + sin(uv.x * 10.0 + uniforms.time * 2.0) * 0.1;
    }

    // Mirror-wrap t (triangle wave) so values outside [0,1] fold back smoothly
    // instead of jumping from color2 to color1 with a hard seam
    t = 1.0 - abs(fract(t * 0.5) * 2.0 - 1.0);

    // Smooth interpolation
    let smooth_t = t * t * (3.0 - 2.0 * t);

    // Mix colors
    let color = mix(uniforms.color1.rgb, uniforms.color2.rgb, smooth_t);
    return vec4f(color, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Gradient Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry bglEntry = {};
        bglEntry.binding = 0;
        bglEntry.visibility = WGPUShaderStage_Fragment;
        bglEntry.buffer.type = WGPUBufferBindingType_Uniform;
        bglEntry.buffer.minBindingSize = sizeof(Uniforms);

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 1;
        bglDesc.entries = &bglEntry;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex attribute
        WGPUVertexAttribute attr = {};
        attr.format = WGPUVertexFormat_Float32x2;
        attr.offset = 0;
        attr.shaderLocation = 0;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(float) * 2;
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 1;
        vertexLayout.attributes = &attr;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = shaderModule_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Gradient Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        // Full-screen quad vertices
        static const float vertices[] = {
            -1.0f, -1.0f,
             1.0f, -1.0f,
             1.0f,  1.0f,
            -1.0f, -1.0f,
             1.0f,  1.0f,
            -1.0f,  1.0f,
        };

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(vertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));

        // Uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = sizeof(Uniforms);
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Bind group
        WGPUBindGroupEntry bgEntry = {};
        bgEntry.binding = 0;
        bgEntry.buffer = uniformBuffer_;
        bgEntry.size = sizeof(Uniforms);

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 1;
        bgDesc.entries = &bgEntry;
        bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

        // Initialize uniforms
        updateUniforms();
    }
};
