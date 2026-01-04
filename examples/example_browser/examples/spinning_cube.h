#pragma once

#include "../example.h"
#include <imgui.h>
#include <cmath>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

// Spinning 3D cube with per-face colors
class SpinningCubeExample : public Example {
public:
    explicit SpinningCubeExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createPipeline();
        createBuffers();
    }

    ~SpinningCubeExample() override {
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Spinning Cube"; }

    const char* description() const override {
        return "A 3D rotating cube demonstrating:\n"
               "- Vertex buffers with position and color\n"
               "- Uniform buffers for MVP matrix\n"
               "- Basic 3D transformations\n"
               "- Back-face culling";
    }

    void onUpdate(float deltaTime) override {
        angle_ += deltaTime * rotationSpeed_;
        updateUniforms();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0,
                                              sizeof(CubeVertex) * 36);
        wgpuRenderPassEncoderDraw(encoder, 36, 1, 0, 0);
    }

    void onImGui() override {
        ImGui::SliderFloat("Rotation Speed", &rotationSpeed_, 0.0f, 5.0f);
        if (ImGui::Button("Reset Rotation")) {
            angle_ = 0.0f;
        }
        ImGui::Text("Angle: %.1f degrees", angle_ * 180.0f / 3.14159f);
    }

    void onResize(int width, int height) override {
        width_ = width;
        height_ = height;
        updateUniforms();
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

    float angle_ = 0.0f;
    float rotationSpeed_ = 1.0f;
    int width_ = 640;
    int height_ = 480;

    struct CubeVertex {
        float position[3];
        float color[3];
    };

    void updateUniforms() {
        // Model: rotation around Y and X axes
        glm::mat4 model = glm::rotate(glm::mat4(1.0f), angle_ * 0.7f, glm::vec3(1.0f, 0.0f, 0.0f));
        model = glm::rotate(model, angle_, glm::vec3(0.0f, 1.0f, 0.0f));

        // View: translate back
        glm::mat4 view = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -5.0f));

        // Projection
        float aspect = static_cast<float>(width_) / static_cast<float>(height_);
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);

        // MVP
        glm::mat4 mvp = proj * view * model;

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, glm::value_ptr(mvp), 64);
    }

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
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
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = shaderModule_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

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
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        // Cube vertices - 36 vertices (6 faces x 2 triangles x 3 vertices)
        static const CubeVertex vertices[] = {
            // Front face - red
            {{-1, -1,  1}, {1.0f, 0.0f, 0.0f}},
            {{ 1, -1,  1}, {1.0f, 0.0f, 0.0f}},
            {{ 1,  1,  1}, {1.0f, 0.0f, 0.0f}},
            {{-1, -1,  1}, {1.0f, 0.0f, 0.0f}},
            {{ 1,  1,  1}, {1.0f, 0.0f, 0.0f}},
            {{-1,  1,  1}, {1.0f, 0.0f, 0.0f}},

            // Back face - green
            {{ 1, -1, -1}, {0.0f, 1.0f, 0.0f}},
            {{-1, -1, -1}, {0.0f, 1.0f, 0.0f}},
            {{-1,  1, -1}, {0.0f, 1.0f, 0.0f}},
            {{ 1, -1, -1}, {0.0f, 1.0f, 0.0f}},
            {{-1,  1, -1}, {0.0f, 1.0f, 0.0f}},
            {{ 1,  1, -1}, {0.0f, 1.0f, 0.0f}},

            // Top face - blue
            {{-1,  1,  1}, {0.0f, 0.0f, 1.0f}},
            {{ 1,  1,  1}, {0.0f, 0.0f, 1.0f}},
            {{ 1,  1, -1}, {0.0f, 0.0f, 1.0f}},
            {{-1,  1,  1}, {0.0f, 0.0f, 1.0f}},
            {{ 1,  1, -1}, {0.0f, 0.0f, 1.0f}},
            {{-1,  1, -1}, {0.0f, 0.0f, 1.0f}},

            // Bottom face - yellow
            {{-1, -1, -1}, {1.0f, 1.0f, 0.0f}},
            {{ 1, -1, -1}, {1.0f, 1.0f, 0.0f}},
            {{ 1, -1,  1}, {1.0f, 1.0f, 0.0f}},
            {{-1, -1, -1}, {1.0f, 1.0f, 0.0f}},
            {{ 1, -1,  1}, {1.0f, 1.0f, 0.0f}},
            {{-1, -1,  1}, {1.0f, 1.0f, 0.0f}},

            // Right face - magenta
            {{ 1, -1,  1}, {1.0f, 0.0f, 1.0f}},
            {{ 1, -1, -1}, {1.0f, 0.0f, 1.0f}},
            {{ 1,  1, -1}, {1.0f, 0.0f, 1.0f}},
            {{ 1, -1,  1}, {1.0f, 0.0f, 1.0f}},
            {{ 1,  1, -1}, {1.0f, 0.0f, 1.0f}},
            {{ 1,  1,  1}, {1.0f, 0.0f, 1.0f}},

            // Left face - cyan
            {{-1, -1, -1}, {0.0f, 1.0f, 1.0f}},
            {{-1, -1,  1}, {0.0f, 1.0f, 1.0f}},
            {{-1,  1,  1}, {0.0f, 1.0f, 1.0f}},
            {{-1, -1, -1}, {0.0f, 1.0f, 1.0f}},
            {{-1,  1,  1}, {0.0f, 1.0f, 1.0f}},
            {{-1,  1, -1}, {0.0f, 1.0f, 1.0f}},
        };

        // Vertex buffer
        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(vertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));

        // Uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 64;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Bind group
        WGPUBindGroupEntry bgEntry = {};
        bgEntry.binding = 0;
        bgEntry.buffer = uniformBuffer_;
        bgEntry.size = 64;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 1;
        bgDesc.entries = &bgEntry;
        bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

        // Initial uniform update
        updateUniforms();
    }
};
