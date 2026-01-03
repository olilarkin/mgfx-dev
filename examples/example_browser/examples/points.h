#pragma once

#include "../example.h"
#include <imgui.h>
#include <cmath>
#include <vector>

// Points rendering example - demonstrates point primitives
class PointsExample : public Example {
public:
    explicit PointsExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createPipeline();
        createBuffers();
    }

    ~PointsExample() override {
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Points"; }

    const char* description() const override {
        return "Point primitive rendering:\n"
               "- Renders point primitives\n"
               "- Animated particle-like effect\n"
               "- Per-point colors\n"
               "- Simple physics simulation";
    }

    void onUpdate(float deltaTime) override {
        time_ += deltaTime;
        updatePoints();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0,
                                              sizeof(PointVertex) * static_cast<size_t>(pointCount_));
        wgpuRenderPassEncoderDraw(encoder, static_cast<uint32_t>(pointCount_), 1, 0, 0);
    }

    void onImGui() override {
        if (ImGui::SliderInt("Point Count", &pointCount_, 10, maxPoints_)) {
            updatePoints();
        }
        ImGui::SliderFloat("Animation Speed", &animSpeed_, 0.0f, 3.0f);
        ImGui::SliderFloat("Spiral Tightness", &spiralTightness_, 0.5f, 5.0f);
        ImGui::Checkbox("Rainbow Mode", &rainbowMode_);
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;

    static constexpr int maxPoints_ = 500;
    int pointCount_ = 200;
    float time_ = 0.0f;
    float animSpeed_ = 1.0f;
    float spiralTightness_ = 2.0f;
    bool rainbowMode_ = true;

    struct PointVertex {
        float position[2];
        float color[3];
    };

    void updatePoints() {
        std::vector<PointVertex> points(static_cast<size_t>(pointCount_));

        for (int i = 0; i < pointCount_; i++) {
            float t = static_cast<float>(i) / static_cast<float>(pointCount_);

            // Spiral pattern with animation
            float angle = t * 3.14159f * 2.0f * spiralTightness_ + time_ * animSpeed_;
            float radius = t * 0.8f;

            points[static_cast<size_t>(i)].position[0] = cosf(angle) * radius;
            points[static_cast<size_t>(i)].position[1] = sinf(angle) * radius;

            // Color
            if (rainbowMode_) {
                float hue = fmodf(t + time_ * 0.2f, 1.0f);
                hsvToRgb(hue, 1.0f, 1.0f, points[static_cast<size_t>(i)].color);
            } else {
                // Fade from white to blue
                points[static_cast<size_t>(i)].color[0] = 1.0f - t * 0.8f;
                points[static_cast<size_t>(i)].color[1] = 1.0f - t * 0.6f;
                points[static_cast<size_t>(i)].color[2] = 1.0f;
            }
        }

        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, points.data(),
                              sizeof(PointVertex) * static_cast<size_t>(pointCount_));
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
    @location(1) color: vec3f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    output.position = vec4f(in.position, 0.0, 1.0);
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
        shaderDesc.label = toStringView("Points Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Vertex attributes
        WGPUVertexAttribute attrs[2] = {};
        attrs[0].format = WGPUVertexFormat_Float32x2;
        attrs[0].offset = offsetof(PointVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = offsetof(PointVertex, color);
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(PointVertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 2;
        vertexLayout.attributes = attrs;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = shaderModule_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Points Pipeline");
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_PointList;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
    }

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(PointVertex) * maxPoints_;
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);

        updatePoints();
    }
};
