#pragma once

#include "../example.h"
#include <imgui.h>
#include <cmath>
#include <vector>

// Lines rendering example - demonstrates line primitives
class LinesExample : public Example {
public:
    explicit LinesExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createPipeline();
        createBuffers();
    }

    ~LinesExample() override {
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Lines"; }

    const char* description() const override {
        return "Line primitive rendering:\n"
               "- Line list and line strip modes\n"
               "- Animated Lissajous curves\n"
               "- Per-vertex colors\n"
               "- Parametric curve visualization";
    }

    void onUpdate(float deltaTime) override {
        time_ += deltaTime * speed_;
        updateLines();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0,
                                              sizeof(LineVertex) * static_cast<size_t>(vertexCount_));
        wgpuRenderPassEncoderDraw(encoder, static_cast<uint32_t>(vertexCount_), 1, 0, 0);
    }

    void onImGui() override {
        const char* patterns[] = {"Lissajous", "Spiral", "Star", "Wave Grid"};
        if (ImGui::Combo("Pattern", &pattern_, patterns, 4)) {
            updateLines();
        }
        ImGui::SliderFloat("Speed", &speed_, 0.0f, 3.0f);
        ImGui::SliderInt("Segments", &segments_, 10, 500);
        ImGui::SliderFloat("Param A", &paramA_, 1.0f, 10.0f);
        ImGui::SliderFloat("Param B", &paramB_, 1.0f, 10.0f);
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;

    static constexpr int maxVertices_ = 2000;
    int vertexCount_ = 0;
    float time_ = 0.0f;
    float speed_ = 1.0f;
    int segments_ = 200;
    int pattern_ = 0;
    float paramA_ = 3.0f;
    float paramB_ = 4.0f;

    struct LineVertex {
        float position[2];
        float color[3];
    };

    void updateLines() {
        std::vector<LineVertex> vertices;
        vertices.reserve(maxVertices_);

        switch (pattern_) {
            case 0: generateLissajous(vertices); break;
            case 1: generateSpiral(vertices); break;
            case 2: generateStar(vertices); break;
            case 3: generateWaveGrid(vertices); break;
        }

        vertexCount_ = static_cast<int>(vertices.size());
        if (vertexCount_ > maxVertices_) vertexCount_ = maxVertices_;

        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices.data(),
                              sizeof(LineVertex) * static_cast<size_t>(vertexCount_));
    }

    void generateLissajous(std::vector<LineVertex>& vertices) {
        for (int i = 0; i < segments_; i++) {
            float t = static_cast<float>(i) / static_cast<float>(segments_) * 3.14159f * 2.0f;

            LineVertex v;
            v.position[0] = sinf(paramA_ * t + time_) * 0.8f;
            v.position[1] = sinf(paramB_ * t) * 0.8f;

            float hue = static_cast<float>(i) / static_cast<float>(segments_);
            hsvToRgb(hue, 1.0f, 1.0f, v.color);

            vertices.push_back(v);
        }
    }

    void generateSpiral(std::vector<LineVertex>& vertices) {
        for (int i = 0; i < segments_; i++) {
            float t = static_cast<float>(i) / static_cast<float>(segments_);
            float angle = t * 3.14159f * 2.0f * paramA_ + time_;
            float radius = t * 0.8f;

            LineVertex v;
            v.position[0] = cosf(angle) * radius;
            v.position[1] = sinf(angle) * radius;

            float hue = fmodf(t + time_ * 0.1f, 1.0f);
            hsvToRgb(hue, 1.0f, 1.0f, v.color);

            vertices.push_back(v);
        }
    }

    void generateStar(std::vector<LineVertex>& vertices) {
        int points = static_cast<int>(paramA_);
        if (points < 3) points = 3;

        for (int i = 0; i <= points; i++) {
            float angle = static_cast<float>(i) / static_cast<float>(points) *
                          3.14159f * 2.0f + time_;

            // Outer point
            LineVertex v1;
            v1.position[0] = cosf(angle) * 0.8f;
            v1.position[1] = sinf(angle) * 0.8f;
            v1.color[0] = 1.0f; v1.color[1] = 1.0f; v1.color[2] = 0.0f;
            vertices.push_back(v1);

            // Inner point
            float innerAngle = angle + 3.14159f / static_cast<float>(points);
            float innerRadius = 0.8f / paramB_;

            LineVertex v2;
            v2.position[0] = cosf(innerAngle) * innerRadius;
            v2.position[1] = sinf(innerAngle) * innerRadius;
            v2.color[0] = 1.0f; v2.color[1] = 0.5f; v2.color[2] = 0.0f;
            vertices.push_back(v2);
        }
    }

    void generateWaveGrid(std::vector<LineVertex>& vertices) {
        int gridSize = static_cast<int>(paramA_);
        if (gridSize < 2) gridSize = 2;

        // Horizontal lines
        for (int row = 0; row < gridSize; row++) {
            float y = -0.8f + 1.6f * static_cast<float>(row) / static_cast<float>(gridSize - 1);

            for (int i = 0; i < segments_ / gridSize; i++) {
                float t = static_cast<float>(i) / static_cast<float>(segments_ / gridSize - 1);
                float x = -0.8f + 1.6f * t;

                LineVertex v;
                v.position[0] = x;
                v.position[1] = y + sinf(x * paramB_ + time_) * 0.1f;

                float hue = static_cast<float>(row) / static_cast<float>(gridSize);
                hsvToRgb(hue, 0.8f, 1.0f, v.color);

                vertices.push_back(v);
            }
        }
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
        shaderDesc.label = toStringView("Lines Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Vertex attributes
        WGPUVertexAttribute attrs[2] = {};
        attrs[0].format = WGPUVertexFormat_Float32x2;
        attrs[0].offset = offsetof(LineVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = offsetof(LineVertex, color);
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(LineVertex);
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
        pipelineDesc.label = toStringView("Lines Pipeline");
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_LineStrip;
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
        vbDesc.size = sizeof(LineVertex) * maxVertices_;
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);

        updateLines();
    }
};
