#pragma once

#include "../example.h"
#include <imgui.h>
#include <cmath>
#include <vector>

// Instanced rendering example - many objects with one draw call
class InstancingExample : public Example {
public:
    explicit InstancingExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createPipeline();
        createBuffers();
    }

    ~InstancingExample() override {
        if (instanceBuffer_) wgpuBufferRelease(instanceBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Instancing"; }

    const char* description() const override {
        return "GPU instancing demonstration:\n"
               "- Renders many objects with a single draw call\n"
               "- Per-instance data (position, color, scale)\n"
               "- Efficient for particle systems, crowds, etc.\n"
               "- Uses vertex step mode 'instance'";
    }

    void onUpdate(float deltaTime) override {
        time_ += deltaTime;
        updateInstances();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0,
                                              sizeof(Vertex) * 3);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 1, instanceBuffer_, 0,
                                              sizeof(InstanceData) * static_cast<size_t>(instanceCount_));
        wgpuRenderPassEncoderDraw(encoder, 3, static_cast<uint32_t>(instanceCount_), 0, 0);
    }

    void onImGui() override {
        ImGui::Text("Instance Count: %d", instanceCount_);
        if (ImGui::SliderInt("Instances", &instanceCount_, 1, maxInstances_)) {
            updateInstances();
        }
        ImGui::SliderFloat("Animation Speed", &animSpeed_, 0.0f, 3.0f);
        ImGui::SliderFloat("Spread", &spread_, 0.1f, 1.0f);
        ImGui::Checkbox("Rainbow Colors", &rainbowColors_);
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer instanceBuffer_ = nullptr;

    static constexpr int maxInstances_ = 1000;
    int instanceCount_ = 100;
    float time_ = 0.0f;
    float animSpeed_ = 1.0f;
    float spread_ = 0.8f;
    bool rainbowColors_ = true;

    struct Vertex {
        float position[2];
    };

    struct InstanceData {
        float offset[2];
        float color[3];
        float scale;
    };

    void updateInstances() {
        std::vector<InstanceData> instances(static_cast<size_t>(instanceCount_));

        int gridSize = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(instanceCount_))));
        float cellSize = (spread_ * 2.0f) / static_cast<float>(gridSize);

        for (int i = 0; i < instanceCount_; i++) {
            int row = i / gridSize;
            int col = i % gridSize;

            float x = -spread_ + cellSize * (static_cast<float>(col) + 0.5f);
            float y = -spread_ + cellSize * (static_cast<float>(row) + 0.5f);

            // Add animated offset
            float phase = static_cast<float>(i) * 0.1f;
            float wave = sinf(time_ * animSpeed_ + phase) * 0.02f;

            instances[static_cast<size_t>(i)].offset[0] = x + wave;
            instances[static_cast<size_t>(i)].offset[1] = y + wave;

            // Color
            if (rainbowColors_) {
                float hue = fmodf(static_cast<float>(i) / static_cast<float>(instanceCount_) +
                                  time_ * 0.1f, 1.0f);
                hsvToRgb(hue, 0.8f, 1.0f, instances[static_cast<size_t>(i)].color);
            } else {
                instances[static_cast<size_t>(i)].color[0] = 0.2f;
                instances[static_cast<size_t>(i)].color[1] = 0.6f;
                instances[static_cast<size_t>(i)].color[2] = 1.0f;
            }

            // Scale with pulsing animation
            float pulse = 1.0f + 0.2f * sinf(time_ * 2.0f * animSpeed_ + phase * 2.0f);
            instances[static_cast<size_t>(i)].scale = (cellSize * 0.4f) * pulse;
        }

        wgpuQueueWriteBuffer(ctx_.queue(), instanceBuffer_, 0, instances.data(),
                              sizeof(InstanceData) * static_cast<size_t>(instanceCount_));
    }

    void hsvToRgb(float h, float s, float v, float* rgb) {
        int i = static_cast<int>(h * 6.0f);
        float f = h * 6.0f - static_cast<float>(i);
        float p = v * (1.0f - s);
        float q = v * (1.0f - f * s);
        float t = v * (1.0f - (1.0f - f) * s);

        switch (i % 6) {
            case 0: rgb[0] = v; rgb[1] = t; rgb[2] = p; break;
            case 1: rgb[0] = q; rgb[1] = v; rgb[2] = p; break;
            case 2: rgb[0] = p; rgb[1] = v; rgb[2] = t; break;
            case 3: rgb[0] = p; rgb[1] = q; rgb[2] = v; break;
            case 4: rgb[0] = t; rgb[1] = p; rgb[2] = v; break;
            case 5: rgb[0] = v; rgb[1] = p; rgb[2] = q; break;
        }
    }

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct VertexInput {
    @location(0) position: vec2f,
    @location(1) offset: vec2f,
    @location(2) color: vec3f,
    @location(3) scale: f32,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    output.position = vec4f(in.position * in.scale + in.offset, 0.0, 1.0);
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
        shaderDesc.label = toStringView("Instancing Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Vertex attributes - per-vertex data
        WGPUVertexAttribute vertexAttrs[1] = {};
        vertexAttrs[0].format = WGPUVertexFormat_Float32x2;
        vertexAttrs[0].offset = 0;
        vertexAttrs[0].shaderLocation = 0;

        // Instance attributes - per-instance data
        WGPUVertexAttribute instanceAttrs[3] = {};
        instanceAttrs[0].format = WGPUVertexFormat_Float32x2;
        instanceAttrs[0].offset = offsetof(InstanceData, offset);
        instanceAttrs[0].shaderLocation = 1;
        instanceAttrs[1].format = WGPUVertexFormat_Float32x3;
        instanceAttrs[1].offset = offsetof(InstanceData, color);
        instanceAttrs[1].shaderLocation = 2;
        instanceAttrs[2].format = WGPUVertexFormat_Float32;
        instanceAttrs[2].offset = offsetof(InstanceData, scale);
        instanceAttrs[2].shaderLocation = 3;

        WGPUVertexBufferLayout bufferLayouts[2] = {};
        // Vertex buffer
        bufferLayouts[0].arrayStride = sizeof(Vertex);
        bufferLayouts[0].stepMode = WGPUVertexStepMode_Vertex;
        bufferLayouts[0].attributeCount = 1;
        bufferLayouts[0].attributes = vertexAttrs;
        // Instance buffer
        bufferLayouts[1].arrayStride = sizeof(InstanceData);
        bufferLayouts[1].stepMode = WGPUVertexStepMode_Instance;
        bufferLayouts[1].attributeCount = 3;
        bufferLayouts[1].attributes = instanceAttrs;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = shaderModule_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Instancing Pipeline");
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 2;
        pipelineDesc.vertex.buffers = bufferLayouts;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
    }

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        // Triangle vertices (unit triangle)
        static const Vertex vertices[] = {
            {{ 0.0f,  0.5f}},
            {{-0.5f, -0.5f}},
            {{ 0.5f, -0.5f}},
        };

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(vertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));

        // Instance buffer (allocate for max instances)
        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = sizeof(InstanceData) * maxInstances_;
        ibDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        instanceBuffer_ = wgpuDeviceCreateBuffer(device, &ibDesc);

        // Initialize instances
        updateInstances();
    }
};
