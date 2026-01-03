#pragma once

#include "../example.h"
#include <imgui.h>
#include <cmath>
#include <cstring>

// Demonstrates wireframe rendering using line primitives
class WireframeExample : public Example {
public:
    explicit WireframeExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createPipeline();
        createBuffers();
    }

    ~WireframeExample() override {
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (indexBuffer_) wgpuBufferRelease(indexBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Wireframe"; }

    const char* description() const override {
        return "Wireframe rendering demonstration:\n"
               "- Line-list primitive topology\n"
               "- Index buffer for edge definitions\n"
               "- Adjustable line color\n"
               "- Rotating cube wireframe";
    }

    void onUpdate(float deltaTime) override {
        time_ += deltaTime * rotationSpeed_;
        updateUniforms();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0, sizeof(Vertex) * 8);
        wgpuRenderPassEncoderSetIndexBuffer(encoder, indexBuffer_, WGPUIndexFormat_Uint16, 0, sizeof(uint16_t) * 24);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDrawIndexed(encoder, 24, 1, 0, 0, 0);
    }

    void onImGui() override {
        ImGui::SliderFloat("Rotation Speed", &rotationSpeed_, 0.0f, 3.0f);
        ImGui::ColorEdit3("Line Color", lineColor_);
        ImGui::SliderFloat("Scale", &scale_, 0.5f, 2.0f);

        ImGui::Separator();
        ImGui::Text("Topology: Line List");
        ImGui::Text("Vertices: 8 (cube corners)");
        ImGui::Text("Indices: 24 (12 edges * 2)");
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer indexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    float time_ = 0.0f;
    float rotationSpeed_ = 1.0f;
    float scale_ = 1.0f;
    float lineColor_[3] = {0.0f, 1.0f, 0.4f};

    struct Vertex {
        float position[3];
    };

    struct Uniforms {
        float mvp[16];
        float color[4];
    };

    void matIdentity(float* m) {
        memset(m, 0, 16 * sizeof(float));
        m[0] = m[5] = m[10] = m[15] = 1.0f;
    }

    void matRotateY(float* m, float a) {
        float c = cosf(a), s = sinf(a);
        matIdentity(m);
        m[0] = c; m[2] = -s; m[8] = s; m[10] = c;
    }

    void matRotateX(float* m, float a) {
        float c = cosf(a), s = sinf(a);
        matIdentity(m);
        m[5] = c; m[6] = s; m[9] = -s; m[10] = c;
    }

    void matScale(float* m, float sx, float sy, float sz) {
        matIdentity(m);
        m[0] = sx; m[5] = sy; m[10] = sz;
    }

    void matMultiply(float* result, const float* a, const float* b) {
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
        float f = 1.0f / tanf(fovY / 2.0f);
        memset(m, 0, 16 * sizeof(float));
        m[0] = f / aspect;
        m[5] = f;
        m[10] = farZ / (nearZ - farZ);
        m[11] = -1.0f;
        m[14] = (nearZ * farZ) / (nearZ - farZ);
    }

    void matTranslate(float* m, float x, float y, float z) {
        matIdentity(m);
        m[12] = x; m[13] = y; m[14] = z;
    }

    void updateUniforms() {
        float rotY[16], rotX[16], scaleM[16], model[16], tmp[16];
        matRotateY(rotY, time_);
        matRotateX(rotX, time_ * 0.7f);
        matScale(scaleM, scale_, scale_, scale_);
        matMultiply(tmp, rotX, rotY);
        matMultiply(model, tmp, scaleM);

        float view[16];
        matTranslate(view, 0.0f, 0.0f, -5.0f);

        float proj[16];
        float aspect = static_cast<float>(window_->width()) / static_cast<float>(window_->height());
        matPerspective(proj, 3.14159f / 4.0f, aspect, 0.1f, 100.0f);

        float mv[16], mvp[16];
        matMultiply(mv, view, model);
        matMultiply(mvp, proj, mv);

        Uniforms uniforms;
        memcpy(uniforms.mvp, mvp, 64);
        uniforms.color[0] = lineColor_[0];
        uniforms.color[1] = lineColor_[1];
        uniforms.color[2] = lineColor_[2];
        uniforms.color[3] = 1.0f;

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(Uniforms));
    }

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
    color: vec4f,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexOutput {
    @builtin(position) position: vec4f,
}

@vertex
fn vs_main(@location(0) position: vec3f) -> VertexOutput {
    var output: VertexOutput;
    output.position = uniforms.mvp * vec4f(position, 1.0);
    return output;
}

@fragment
fn fs_main() -> @location(0) vec4f {
    return uniforms.color;
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Wireframe Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry bglEntry = {};
        bglEntry.binding = 0;
        bglEntry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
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
        attr.format = WGPUVertexFormat_Float32x3;
        attr.offset = 0;
        attr.shaderLocation = 0;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(Vertex);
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
        pipelineDesc.label = toStringView("Wireframe Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_LineList;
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

        // Cube corners (8 vertices)
        static const Vertex vertices[] = {
            {{-1, -1, -1}}, // 0
            {{ 1, -1, -1}}, // 1
            {{ 1,  1, -1}}, // 2
            {{-1,  1, -1}}, // 3
            {{-1, -1,  1}}, // 4
            {{ 1, -1,  1}}, // 5
            {{ 1,  1,  1}}, // 6
            {{-1,  1,  1}}, // 7
        };

        // 12 edges of a cube (24 indices for line list)
        static const uint16_t indices[] = {
            // Front face edges
            0, 1,  1, 2,  2, 3,  3, 0,
            // Back face edges
            4, 5,  5, 6,  6, 7,  7, 4,
            // Connecting edges
            0, 4,  1, 5,  2, 6,  3, 7,
        };

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(vertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));

        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = sizeof(indices);
        ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
        indexBuffer_ = wgpuDeviceCreateBuffer(device, &ibDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), indexBuffer_, 0, indices, sizeof(indices));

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

        updateUniforms();
    }
};
