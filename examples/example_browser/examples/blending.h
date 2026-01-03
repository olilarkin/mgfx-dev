#pragma once

#include "../example.h"
#include <imgui.h>
#include <cmath>
#include <cstring>

// Demonstrates alpha blending with multiple overlapping quads
class BlendingExample : public Example {
public:
    explicit BlendingExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createPipeline();
        createBuffers();
    }

    ~BlendingExample() override {
        for (int i = 0; i < kMaxQuads; i++) {
            if (bindGroups_[i]) wgpuBindGroupRelease(bindGroups_[i]);
        }
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Blending"; }

    const char* description() const override {
        return "Alpha blending demonstration:\n"
               "- Multiple overlapping colored quads\n"
               "- Adjustable alpha transparency\n"
               "- Source-over blend mode\n"
               "- Animated rotation";
    }

    void onUpdate(float deltaTime) override {
        time_ += deltaTime * rotationSpeed_;
        updateAllUniforms();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0, sizeof(Vertex) * 6);

        // Draw multiple quads with different colors/positions
        for (int i = 0; i < quadCount_; i++) {
            wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroups_[i], 0, nullptr);
            wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
        }
    }

    void onImGui() override {
        ImGui::SliderFloat("Alpha", &alpha_, 0.0f, 1.0f);
        ImGui::SliderFloat("Rotation Speed", &rotationSpeed_, 0.0f, 3.0f);
        ImGui::SliderInt("Quad Count", &quadCount_, 2, kMaxQuads);
        ImGui::SliderFloat("Spread", &spread_, 0.1f, 0.5f);
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;

    static constexpr int kMaxQuads = 8;
    static constexpr uint32_t kUniformStride = 256;  // 256-byte alignment for bind group offsets
    WGPUBindGroup bindGroups_[kMaxQuads] = {};

    float time_ = 0.0f;
    float alpha_ = 0.5f;
    float rotationSpeed_ = 0.5f;
    float spread_ = 0.3f;
    int quadCount_ = 4;

    struct Vertex {
        float position[2];
    };

    struct Uniforms {
        float color[4];
        float offset[2];
        float scale;
        float rotation;
    };

    void updateAllUniforms() {
        for (int i = 0; i < quadCount_; i++) {
            float angle = time_ + static_cast<float>(i) * (3.14159f * 2.0f / static_cast<float>(quadCount_));

            // Colors cycle through hue
            float hue = static_cast<float>(i) / static_cast<float>(quadCount_);
            float rgb[3];
            hsvToRgb(hue, 0.8f, 1.0f, rgb);

            Uniforms uniforms;
            uniforms.color[0] = rgb[0];
            uniforms.color[1] = rgb[1];
            uniforms.color[2] = rgb[2];
            uniforms.color[3] = alpha_;
            uniforms.offset[0] = cosf(angle) * spread_;
            uniforms.offset[1] = sinf(angle) * spread_;
            uniforms.scale = 0.4f;
            uniforms.rotation = angle * 0.5f;

            wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_,
                                 static_cast<uint64_t>(i) * kUniformStride,
                                 &uniforms, sizeof(Uniforms));
        }
    }

    void hsvToRgb(float h, float s, float v, float* rgb) {
        int idx = static_cast<int>(h * 6.0f);
        float f = h * 6.0f - static_cast<float>(idx);
        float p = v * (1.0f - s);
        float q = v * (1.0f - f * s);
        float t = v * (1.0f - (1.0f - f) * s);

        switch (idx % 6) {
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
struct Uniforms {
    color: vec4f,
    offset: vec2f,
    scale: f32,
    rotation: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexOutput {
    @builtin(position) position: vec4f,
}

@vertex
fn vs_main(@location(0) position: vec2f) -> VertexOutput {
    // Apply rotation
    let c = cos(uniforms.rotation);
    let s = sin(uniforms.rotation);
    let rotated = vec2f(
        position.x * c - position.y * s,
        position.x * s + position.y * c
    );

    // Apply scale and offset
    let transformed = rotated * uniforms.scale + uniforms.offset;

    var output: VertexOutput;
    output.position = vec4f(transformed, 0.0, 1.0);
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
        shaderDesc.label = toStringView("Blending Shader");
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
        attr.format = WGPUVertexFormat_Float32x2;
        attr.offset = 0;
        attr.shaderLocation = 0;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(Vertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 1;
        vertexLayout.attributes = &attr;

        // Blend state for alpha blending (source-over)
        WGPUBlendComponent colorBlend = {};
        colorBlend.operation = WGPUBlendOperation_Add;
        colorBlend.srcFactor = WGPUBlendFactor_SrcAlpha;
        colorBlend.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;

        WGPUBlendComponent alphaBlend = {};
        alphaBlend.operation = WGPUBlendOperation_Add;
        alphaBlend.srcFactor = WGPUBlendFactor_One;
        alphaBlend.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;

        WGPUBlendState blendState = {};
        blendState.color = colorBlend;
        blendState.alpha = alphaBlend;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.blend = &blendState;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = shaderModule_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Blending Pipeline");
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

        // Quad vertices
        static const Vertex vertices[] = {
            {{-1.0f, -1.0f}},
            {{ 1.0f, -1.0f}},
            {{ 1.0f,  1.0f}},
            {{-1.0f, -1.0f}},
            {{ 1.0f,  1.0f}},
            {{-1.0f,  1.0f}},
        };

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(vertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));

        // Uniform buffer - sized for all quads at 256-byte alignment
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = kMaxQuads * kUniformStride;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Create bind groups for each quad slot
        for (int i = 0; i < kMaxQuads; i++) {
            WGPUBindGroupEntry bgEntry = {};
            bgEntry.binding = 0;
            bgEntry.buffer = uniformBuffer_;
            bgEntry.offset = static_cast<uint64_t>(i) * kUniformStride;
            bgEntry.size = sizeof(Uniforms);

            WGPUBindGroupDescriptor bgDesc = {};
            bgDesc.layout = bindGroupLayout_;
            bgDesc.entryCount = 1;
            bgDesc.entries = &bgEntry;
            bindGroups_[i] = wgpuDeviceCreateBindGroup(device, &bgDesc);
        }

        updateAllUniforms();
    }
};
