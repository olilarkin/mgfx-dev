#pragma once

#include "../example.h"
#include <imgui.h>

// Simple example that renders a solid color background
class ClearScreenExample : public Example {
public:
    explicit ClearScreenExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createPipeline();
        createBuffers();
    }

    ~ClearScreenExample() override {
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Clear Screen"; }

    const char* description() const override {
        return "The simplest WebGPU example.\n"
               "Renders a solid color background.\n"
               "Adjust the color using the picker below.";
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0, sizeof(float) * 2 * 6);
        wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
    }

    void onImGui() override {
        if (ImGui::ColorEdit3("Background Color", clearColor_)) {
            updateUniforms();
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

    float clearColor_[3] = {0.2f, 0.3f, 0.4f};

    void updateUniforms() {
        float color[4] = {clearColor_[0], clearColor_[1], clearColor_[2], 1.0f};
        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, color, sizeof(color));
    }

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
@group(0) @binding(0) var<uniform> color: vec4f;

@vertex
fn vs_main(@location(0) position: vec2f) -> @builtin(position) vec4f {
    return vec4f(position, 0.0, 1.0);
}

@fragment
fn fs_main() -> @location(0) vec4f {
    return color;
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Clear Screen Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry bglEntry = {};
        bglEntry.binding = 0;
        bglEntry.visibility = WGPUShaderStage_Fragment;
        bglEntry.buffer.type = WGPUBufferBindingType_Uniform;
        bglEntry.buffer.minBindingSize = 16;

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
        pipelineDesc.label = toStringView("Clear Screen Pipeline");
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
        ubDesc.size = 16;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Bind group
        WGPUBindGroupEntry bgEntry = {};
        bgEntry.binding = 0;
        bgEntry.buffer = uniformBuffer_;
        bgEntry.size = 16;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 1;
        bgDesc.entries = &bgEntry;
        bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

        // Initialize color
        updateUniforms();
    }
};
