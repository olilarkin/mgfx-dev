#pragma once

#include "../example.h"
#include <imgui.h>
#include <vector>
#include <random>

// Conway's Game of Life using compute shaders
class GameOfLifeExample : public Example {
public:
    explicit GameOfLifeExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        initializeGrid();
        createComputePipeline();
        createRenderPipeline();
        createBuffers();
    }

    ~GameOfLifeExample() override {
        if (renderBindGroup_) wgpuBindGroupRelease(renderBindGroup_);
        if (computeBindGroups_[0]) wgpuBindGroupRelease(computeBindGroups_[0]);
        if (computeBindGroups_[1]) wgpuBindGroupRelease(computeBindGroups_[1]);
        if (renderBindGroupLayout_) wgpuBindGroupLayoutRelease(renderBindGroupLayout_);
        if (computeBindGroupLayout_) wgpuBindGroupLayoutRelease(computeBindGroupLayout_);
        if (sizeBuffer_) wgpuBufferRelease(sizeBuffer_);
        if (cellBuffers_[0]) wgpuBufferRelease(cellBuffers_[0]);
        if (cellBuffers_[1]) wgpuBufferRelease(cellBuffers_[1]);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (renderPipeline_) wgpuRenderPipelineRelease(renderPipeline_);
        if (computePipeline_) wgpuComputePipelineRelease(computePipeline_);
        if (renderShader_) wgpuShaderModuleRelease(renderShader_);
        if (computeShader_) wgpuShaderModuleRelease(computeShader_);
    }

    const char* name() const override { return "Game of Life"; }

    const char* description() const override {
        return "Conway's Game of Life:\n"
               "- Compute shader simulation\n"
               "- Storage buffers (ping-pong)\n"
               "- GPU-accelerated cellular automaton\n"
               "- Instanced rendering of cells";
    }

    void onUpdate(float deltaTime) override {
        // Fixed-rate stepping that keeps the remainder, so the actual rate
        // matches the slider. Cap catch-up steps to avoid a spiral after stalls.
        const float step = 1.0f / static_cast<float>(stepsPerSecond_);
        frameAccum_ += deltaTime;
        int steps = 0;
        while (frameAccum_ >= step && steps < 4) {
            frameAccum_ -= step;
            stepSimulation();
            steps++;
        }
        if (steps == 4) frameAccum_ = 0.0f;
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        // Square, centered viewport so cells stay square in non-square windows
        const auto pw = static_cast<uint32_t>(window_->pixelWidth());
        const auto ph = static_cast<uint32_t>(window_->pixelHeight());
        setSquareViewport(encoder, pw, ph);

        wgpuRenderPassEncoderSetPipeline(encoder, renderPipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, renderBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, cellBuffers_[currentBuffer_], 0,
                                              gridWidth_ * gridHeight_ * sizeof(uint32_t));
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 1, vertexBuffer_, 0,
                                              4 * 2 * sizeof(uint32_t));
        wgpuRenderPassEncoderDraw(encoder, 4, gridWidth_ * gridHeight_, 0, 0);

        // Restore the full viewport for anything drawn after us in this pass
        wgpuRenderPassEncoderSetViewport(encoder, 0.0f, 0.0f, static_cast<float>(pw),
                                         static_cast<float>(ph), 0.0f, 1.0f);
    }

    void onImGui() override {
        ImGui::SliderInt("Steps/sec", &stepsPerSecond_, 1, 60);
        ImGui::Text("Grid: %d x %d", gridWidth_, gridHeight_);
        ImGui::Text("Generation: %d", generation_);

        if (ImGui::Button("Randomize")) {
            initializeGrid();
            uploadInitialState();
            generation_ = 0;
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear")) {
            std::fill(cells_.begin(), cells_.end(), 0);
            uploadInitialState();
            generation_ = 0;
        }

        ImGui::Separator();
        ImGui::Text("Rules: B3/S23 (standard)");
        ImGui::TextWrapped("Birth: 3 neighbors\nSurvive: 2-3 neighbors");
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    WGPUShaderModule computeShader_ = nullptr;
    WGPUShaderModule renderShader_ = nullptr;
    WGPUComputePipeline computePipeline_ = nullptr;
    WGPURenderPipeline renderPipeline_ = nullptr;
    WGPUBuffer cellBuffers_[2] = {nullptr, nullptr};
    WGPUBuffer sizeBuffer_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBindGroupLayout computeBindGroupLayout_ = nullptr;
    WGPUBindGroupLayout renderBindGroupLayout_ = nullptr;
    WGPUBindGroup computeBindGroups_[2] = {nullptr, nullptr};
    WGPUBindGroup renderBindGroup_ = nullptr;

    int gridWidth_ = 128;
    int gridHeight_ = 128;
    int stepsPerSecond_ = 10;
    int generation_ = 0;
    int currentBuffer_ = 0;
    float frameAccum_ = 0.0f;
    std::vector<uint32_t> cells_;

    void initializeGrid() {
        cells_.resize(static_cast<size_t>(gridWidth_ * gridHeight_));
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_real_distribution<> dis(0.0, 1.0);

        for (auto& cell : cells_) {
            cell = dis(gen) < 0.25 ? 1 : 0;
        }
    }

    void uploadInitialState() {
        wgpuQueueWriteBuffer(ctx_.queue(), cellBuffers_[0], 0,
                              cells_.data(), cells_.size() * sizeof(uint32_t));
        currentBuffer_ = 0;
    }

    void stepSimulation() {
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);

        WGPUComputePassEncoder computePass = wgpuCommandEncoderBeginComputePass(encoder, nullptr);
        wgpuComputePassEncoderSetPipeline(computePass, computePipeline_);
        wgpuComputePassEncoderSetBindGroup(computePass, 0, computeBindGroups_[currentBuffer_], 0, nullptr);

        uint32_t workgroupsX = (gridWidth_ + 7) / 8;
        uint32_t workgroupsY = (gridHeight_ + 7) / 8;
        wgpuComputePassEncoderDispatchWorkgroups(computePass, workgroupsX, workgroupsY, 1);

        wgpuComputePassEncoderEnd(computePass);
        wgpuComputePassEncoderRelease(computePass);

        WGPUCommandBuffer commandBuffer = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);
        wgpuQueueSubmit(ctx_.queue(), 1, &commandBuffer);
        wgpuCommandBufferRelease(commandBuffer);

        currentBuffer_ = 1 - currentBuffer_;
        generation_++;
    }

    void createComputePipeline() {
        WGPUDevice device = ctx_.device();

        const char* computeSource = R"(
@group(0) @binding(0) var<storage, read> size: vec2u;
@group(0) @binding(1) var<storage, read> cellsIn: array<u32>;
@group(0) @binding(2) var<storage, read_write> cellsOut: array<u32>;

fn getCell(x: i32, y: i32) -> u32 {
    let w = i32(size.x);
    let h = i32(size.y);
    let wx = ((x % w) + w) % w;
    let wy = ((y % h) + h) % h;
    return cellsIn[u32(wy * w + wx)];
}

@compute @workgroup_size(8, 8)
fn main(@builtin(global_invocation_id) id: vec3u) {
    let x = i32(id.x);
    let y = i32(id.y);
    let w = i32(size.x);
    let h = i32(size.y);

    if (id.x >= size.x || id.y >= size.y) {
        return;
    }

    // Count live neighbors
    var neighbors: u32 = 0u;
    neighbors += getCell(x - 1, y - 1);
    neighbors += getCell(x,     y - 1);
    neighbors += getCell(x + 1, y - 1);
    neighbors += getCell(x - 1, y);
    neighbors += getCell(x + 1, y);
    neighbors += getCell(x - 1, y + 1);
    neighbors += getCell(x,     y + 1);
    neighbors += getCell(x + 1, y + 1);

    let idx = u32(y * w + x);
    let alive = cellsIn[idx];

    // Conway's rules: B3/S23
    if (alive == 1u) {
        cellsOut[idx] = select(0u, 1u, neighbors == 2u || neighbors == 3u);
    } else {
        cellsOut[idx] = select(0u, 1u, neighbors == 3u);
    }
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(computeSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        computeShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout for compute
        WGPUBindGroupLayoutEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Compute;
        entries[0].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Compute;
        entries[1].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Compute;
        entries[2].buffer.type = WGPUBufferBindingType_Storage;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 3;
        bglDesc.entries = entries;
        computeBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &computeBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        WGPUComputePipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.compute.module = computeShader_;
        pipelineDesc.compute.entryPoint = toStringView("main");

        computePipeline_ = wgpuDeviceCreateComputePipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createRenderPipeline() {
        WGPUDevice device = ctx_.device();

        const char* renderSource = R"(
struct Uniforms {
    size: vec2u,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexInput {
    @location(0) cell: u32,
    @location(1) pos: vec2u,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
}

@vertex
fn vs_main(in: VertexInput, @builtin(instance_index) instance: u32) -> VertexOutput {
    let cellX = instance % uniforms.size.x;
    let cellY = instance / uniforms.size.x;

    let cellSize = vec2f(2.0 / f32(uniforms.size.x), 2.0 / f32(uniforms.size.y));
    let cellPos = vec2f(f32(cellX), f32(cellY)) * cellSize - 1.0;
    let vertPos = vec2f(f32(in.pos.x), f32(in.pos.y)) * cellSize;

    var output: VertexOutput;
    output.position = vec4f(cellPos + vertPos, 0.0, 1.0);

    // Color: alive = green, dead = dark gray
    if (in.cell == 1u) {
        output.color = vec3f(0.2, 0.9, 0.3);
    } else {
        output.color = vec3f(0.1, 0.1, 0.12);
    }
    return output;
}

@fragment
fn fs_main(@location(0) color: vec3f) -> @location(0) vec4f {
    return vec4f(color, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(renderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        renderShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout for render
        WGPUBindGroupLayoutEntry entry = {};
        entry.binding = 0;
        entry.visibility = WGPUShaderStage_Vertex;
        entry.buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 1;
        bglDesc.entries = &entry;
        renderBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &renderBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex layouts
        WGPUVertexAttribute cellAttr = {};
        cellAttr.format = WGPUVertexFormat_Uint32;
        cellAttr.offset = 0;
        cellAttr.shaderLocation = 0;

        WGPUVertexAttribute posAttr = {};
        posAttr.format = WGPUVertexFormat_Uint32x2;
        posAttr.offset = 0;
        posAttr.shaderLocation = 1;

        WGPUVertexBufferLayout bufferLayouts[2] = {};
        bufferLayouts[0].arrayStride = sizeof(uint32_t);
        bufferLayouts[0].stepMode = WGPUVertexStepMode_Instance;
        bufferLayouts[0].attributeCount = 1;
        bufferLayouts[0].attributes = &cellAttr;

        bufferLayouts[1].arrayStride = 2 * sizeof(uint32_t);
        bufferLayouts[1].stepMode = WGPUVertexStepMode_Vertex;
        bufferLayouts[1].attributeCount = 1;
        bufferLayouts[1].attributes = &posAttr;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = renderShader_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = renderShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 2;
        pipelineDesc.vertex.buffers = bufferLayouts;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleStrip;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        renderPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        // Size uniform buffer
        uint32_t sizeData[2] = {static_cast<uint32_t>(gridWidth_),
                                static_cast<uint32_t>(gridHeight_)};

        WGPUBufferDescriptor sizeDesc = {};
        sizeDesc.size = sizeof(sizeData);
        sizeDesc.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        sizeBuffer_ = wgpuDeviceCreateBuffer(device, &sizeDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), sizeBuffer_, 0, sizeData, sizeof(sizeData));

        // Cell buffers (ping-pong)
        size_t cellBufferSize = cells_.size() * sizeof(uint32_t);

        WGPUBufferDescriptor cellDesc = {};
        cellDesc.size = cellBufferSize;
        cellDesc.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;

        cellBuffers_[0] = wgpuDeviceCreateBuffer(device, &cellDesc);
        cellBuffers_[1] = wgpuDeviceCreateBuffer(device, &cellDesc);

        uploadInitialState();

        // Vertex buffer for cell quad
        uint32_t vertices[] = {0, 0, 0, 1, 1, 0, 1, 1};

        WGPUBufferDescriptor vertDesc = {};
        vertDesc.size = sizeof(vertices);
        vertDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vertDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));

        // Create compute bind groups for ping-pong
        for (int i = 0; i < 2; i++) {
            WGPUBindGroupEntry entries[3] = {};
            entries[0].binding = 0;
            entries[0].buffer = sizeBuffer_;
            entries[0].size = sizeof(sizeData);
            entries[1].binding = 1;
            entries[1].buffer = cellBuffers_[i];
            entries[1].size = cellBufferSize;
            entries[2].binding = 2;
            entries[2].buffer = cellBuffers_[1 - i];
            entries[2].size = cellBufferSize;

            WGPUBindGroupDescriptor bgDesc = {};
            bgDesc.layout = computeBindGroupLayout_;
            bgDesc.entryCount = 3;
            bgDesc.entries = entries;
            computeBindGroups_[i] = wgpuDeviceCreateBindGroup(device, &bgDesc);
        }

        // Create render bind group
        WGPUBindGroupEntry renderEntry = {};
        renderEntry.binding = 0;
        renderEntry.buffer = sizeBuffer_;
        renderEntry.size = sizeof(sizeData);

        WGPUBindGroupDescriptor renderBgDesc = {};
        renderBgDesc.layout = renderBindGroupLayout_;
        renderBgDesc.entryCount = 1;
        renderBgDesc.entries = &renderEntry;
        renderBindGroup_ = wgpuDeviceCreateBindGroup(device, &renderBgDesc);
    }
};
