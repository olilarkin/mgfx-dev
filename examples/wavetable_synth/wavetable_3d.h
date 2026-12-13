#pragma once

#include "wavetable_dsp.h"
#include "mgfx_context.h"
#include "mgfx_offscreen3d.h"

#include <webgpu/webgpu.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

namespace aura {

inline WGPUStringView wgpuStr(const char* s) {
    return {s, s ? std::strlen(s) : 0};
}

class Wavetable3DRenderer {
public:
    static constexpr int kGridX = 128;  // samples across X
    static constexpr int kGridZ = 48;   // slices across Z

    Wavetable3DRenderer(WGPUDevice device, WGPUQueue queue, int sampleCount = 4)
        : device_(device)
        , queue_(queue)
        , sampleCount_(sampleCount)
    {
        initPipelines();
        initFloorGrid();
    }

    ~Wavetable3DRenderer() {
        releaseResources();
    }

    Wavetable3DRenderer(const Wavetable3DRenderer&) = delete;
    Wavetable3DRenderer& operator=(const Wavetable3DRenderer&) = delete;

    // Rebuild 3D mesh from wavetable bank + warp parameter
    void updateMesh(const std::array<std::array<float, kFrameSize>, kNumFrames>& bank,
                    float warp)
    {
        struct SurfaceVertex {
            float pos[3];
            float normal[3];
            float uv[2]; // u=phase 0..1, v=slice 0..1
        };
        struct LineVertex {
            float pos[3];
            float uv[2];
        };

        // Evaluate warped height grid
        std::vector<float> heights(static_cast<size_t>(kGridZ * kGridX));
        auto sampleHeight = [&](int zi, int xi) -> float {
            float zNorm = static_cast<float>(zi) / static_cast<float>(kGridZ - 1);
            float p = static_cast<float>(xi) / static_cast<float>(kGridX - 1);
            if (warp > 0.001f) {
                float bend = 0.5f - warp * 0.36f;
                if (p < bend) {
                    p = 0.5f * (p / std::max(bend, 0.05f));
                } else {
                    p = 0.5f + 0.5f * ((p - bend) / std::max(1.0f - bend, 0.05f));
                }
            }
            p = std::clamp(p, 0.0f, 0.9999f);

            float fPos = zNorm * static_cast<float>(kNumFrames - 1);
            int f0 = static_cast<int>(fPos);
            int f1 = std::min(f0 + 1, kNumFrames - 1);
            float fFrac = fPos - static_cast<float>(f0);

            float sPos = p * static_cast<float>(kFrameSize - 1);
            int s0 = static_cast<int>(sPos);
            int s1 = std::min(s0 + 1, kFrameSize - 1);
            float sFrac = sPos - static_cast<float>(s0);

            float v00 = bank[static_cast<size_t>(f0)][static_cast<size_t>(s0)];
            float v01 = bank[static_cast<size_t>(f0)][static_cast<size_t>(s1)];
            float v10 = bank[static_cast<size_t>(f1)][static_cast<size_t>(s0)];
            float v11 = bank[static_cast<size_t>(f1)][static_cast<size_t>(s1)];

            float a = v00 + (v01 - v00) * sFrac;
            float b = v10 + (v11 - v10) * sFrac;
            float out = a + (b - a) * fFrac;
            if (warp > 0.35f) {
                float fold = (warp - 0.35f) * 2.2f;
                out = std::sin(out * (1.0f + fold));
            }
            return out * 0.68f;
        };

        for (int z = 0; z < kGridZ; ++z) {
            for (int x = 0; x < kGridX; ++x) {
                heights[static_cast<size_t>(z * kGridX + x)] = sampleHeight(z, x);
            }
        }

        const float spanX = 3.4f;
        const float spanZ = 3.0f;

        auto gridPos = [&](int z, int x) -> glm::vec3 {
            float u = static_cast<float>(x) / static_cast<float>(kGridX - 1);
            float v = static_cast<float>(z) / static_cast<float>(kGridZ - 1);
            float px = (u - 0.5f) * spanX;
            float pz = (v - 0.5f) * spanZ;
            float py = heights[static_cast<size_t>(z * kGridX + x)];
            return {px, py, pz};
        };

        // Surface vertices with smooth normals
        std::vector<SurfaceVertex> surfVerts;
        surfVerts.resize(static_cast<size_t>(kGridZ * kGridX));
        for (int z = 0; z < kGridZ; ++z) {
            for (int x = 0; x < kGridX; ++x) {
                glm::vec3 p = gridPos(z, x);
                glm::vec3 pL = gridPos(z, std::max(x - 1, 0));
                glm::vec3 pR = gridPos(z, std::min(x + 1, kGridX - 1));
                glm::vec3 pD = gridPos(std::max(z - 1, 0), x);
                glm::vec3 pU = gridPos(std::min(z + 1, kGridZ - 1), x);
                glm::vec3 n = glm::normalize(glm::cross(pU - pD, pR - pL));

                auto& v = surfVerts[static_cast<size_t>(z * kGridX + x)];
                v.pos[0] = p.x; v.pos[1] = p.y; v.pos[2] = p.z;
                v.normal[0] = n.x; v.normal[1] = n.y; v.normal[2] = n.z;
                v.uv[0] = static_cast<float>(x) / static_cast<float>(kGridX - 1);
                v.uv[1] = static_cast<float>(z) / static_cast<float>(kGridZ - 1);
            }
        }

        if (!surfaceVertexBuffer_) {
            WGPUBufferDescriptor desc = {};
            desc.size = surfVerts.size() * sizeof(SurfaceVertex);
            desc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
            surfaceVertexBuffer_ = wgpuDeviceCreateBuffer(device_, &desc);

            std::vector<uint32_t> indices;
            indices.reserve(static_cast<size_t>((kGridZ - 1) * (kGridX - 1) * 6));
            for (int z = 0; z < kGridZ - 1; ++z) {
                for (int x = 0; x < kGridX - 1; ++x) {
                    uint32_t i0 = static_cast<uint32_t>(z * kGridX + x);
                    uint32_t i1 = i0 + 1;
                    uint32_t i2 = i0 + static_cast<uint32_t>(kGridX);
                    uint32_t i3 = i2 + 1;
                    indices.push_back(i0); indices.push_back(i2); indices.push_back(i1);
                    indices.push_back(i1); indices.push_back(i2); indices.push_back(i3);
                }
            }
            surfaceIndexCount_ = static_cast<uint32_t>(indices.size());
            WGPUBufferDescriptor ibDesc = {};
            ibDesc.size = indices.size() * sizeof(uint32_t);
            ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
            surfaceIndexBuffer_ = wgpuDeviceCreateBuffer(device_, &ibDesc);
            wgpuQueueWriteBuffer(queue_, surfaceIndexBuffer_, 0, indices.data(), ibDesc.size);
        }
        wgpuQueueWriteBuffer(queue_, surfaceVertexBuffer_, 0, surfVerts.data(),
                             surfVerts.size() * sizeof(SurfaceVertex));

        // Wireframe slice lines (every 2nd Z slice + outer longitudinal rails)
        std::vector<LineVertex> lineVerts;
        lineVerts.reserve(static_cast<size_t>(kGridZ * kGridX * 2));
        for (int z = 0; z < kGridZ; z += 2) {
            float v = static_cast<float>(z) / static_cast<float>(kGridZ - 1);
            for (int x = 0; x < kGridX - 1; ++x) {
                glm::vec3 p0 = gridPos(z, x);
                glm::vec3 p1 = gridPos(z, x + 1);
                float u0 = static_cast<float>(x) / static_cast<float>(kGridX - 1);
                float u1 = static_cast<float>(x + 1) / static_cast<float>(kGridX - 1);
                lineVerts.push_back({{p0.x, p0.y + 0.008f, p0.z}, {u0, v}});
                lineVerts.push_back({{p1.x, p1.y + 0.008f, p1.z}, {u1, v}});
            }
        }
        // Subtle longitudinal ribs every 16 samples
        for (int x = 0; x < kGridX; x += 16) {
            float u = static_cast<float>(x) / static_cast<float>(kGridX - 1);
            for (int z = 0; z < kGridZ - 1; ++z) {
                glm::vec3 p0 = gridPos(z, x);
                glm::vec3 p1 = gridPos(z + 1, x);
                float v0 = static_cast<float>(z) / static_cast<float>(kGridZ - 1);
                float v1 = static_cast<float>(z + 1) / static_cast<float>(kGridZ - 1);
                lineVerts.push_back({{p0.x, p0.y + 0.005f, p0.z}, {u, v0}});
                lineVerts.push_back({{p1.x, p1.y + 0.005f, p1.z}, {u, v1}});
            }
        }
        wireVertexCount_ = static_cast<uint32_t>(lineVerts.size());
        if (!wireVertexBuffer_) {
            WGPUBufferDescriptor desc = {};
            desc.size = lineVerts.size() * sizeof(LineVertex);
            desc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
            wireVertexBuffer_ = wgpuDeviceCreateBuffer(device_, &desc);
        }
        wgpuQueueWriteBuffer(queue_, wireVertexBuffer_, 0, lineVerts.data(),
                             lineVerts.size() * sizeof(LineVertex));

        cachedHeights_ = std::move(heights);
    }

    // Update the glowing active playhead ribbon & curtain at current morphZ (0..1)
    void updateActiveSlice(float morphZ) {
        if (cachedHeights_.empty()) return;

        struct SliceVertex {
            float pos[3];
            float alpha; // 1.0 at waveform ridge, 0.0 at bottom curtain
        };

        const float spanX = 3.4f;
        const float spanZ = 3.0f;
        float zNorm = std::clamp(morphZ, 0.0f, 1.0f);
        float zf = zNorm * static_cast<float>(kGridZ - 1);
        int z0 = static_cast<int>(zf);
        int z1 = std::min(z0 + 1, kGridZ - 1);
        float zFrac = zf - static_cast<float>(z0);
        float pz = (zNorm - 0.5f) * spanZ;

        std::vector<SliceVertex> verts;
        verts.reserve(static_cast<size_t>((kGridX - 1) * 12));

        auto sampleY = [&](int x) {
            float y0 = cachedHeights_[static_cast<size_t>(z0 * kGridX + x)];
            float y1 = cachedHeights_[static_cast<size_t>(z1 * kGridX + x)];
            return y0 + (y1 - y0) * zFrac;
        };

        // Glowing translucent energy curtain + thick bright top ridge
        for (int x = 0; x < kGridX - 1; ++x) {
            float u0 = static_cast<float>(x) / static_cast<float>(kGridX - 1);
            float u1 = static_cast<float>(x + 1) / static_cast<float>(kGridX - 1);
            float x0 = (u0 - 0.5f) * spanX;
            float x1 = (u1 - 0.5f) * spanX;
            float y0 = sampleY(x) + 0.018f;
            float y1 = sampleY(x + 1) + 0.018f;
            float floorY = -0.82f;

            // Curtain quad
            verts.push_back({{x0, y0, pz}, 0.85f});
            verts.push_back({{x0, floorY, pz}, 0.0f});
            verts.push_back({{x1, y1, pz}, 0.85f});
            verts.push_back({{x1, y1, pz}, 0.85f});
            verts.push_back({{x0, floorY, pz}, 0.0f});
            verts.push_back({{x1, floorY, pz}, 0.0f});

            // Thick glowing ribbon on top of ridge (slightly spread in Z)
            float dz = 0.032f;
            verts.push_back({{x0, y0 + 0.016f, pz - dz}, 1.5f});
            verts.push_back({{x0, y0 + 0.016f, pz + dz}, 1.5f});
            verts.push_back({{x1, y1 + 0.016f, pz - dz}, 1.5f});
            verts.push_back({{x1, y1 + 0.016f, pz - dz}, 1.5f});
            verts.push_back({{x0, y0 + 0.016f, pz + dz}, 1.5f});
            verts.push_back({{x1, y1 + 0.016f, pz + dz}, 1.5f});
        }

        sliceVertexCount_ = static_cast<uint32_t>(verts.size());
        if (!sliceVertexBuffer_) {
            WGPUBufferDescriptor desc = {};
            desc.size = verts.size() * sizeof(SliceVertex);
            desc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
            sliceVertexBuffer_ = wgpuDeviceCreateBuffer(device_, &desc);
        }
        wgpuQueueWriteBuffer(queue_, sliceVertexBuffer_, 0, verts.data(),
                             verts.size() * sizeof(SliceVertex));
    }

    void render(WGPURenderPassEncoder pass, int width, int height,
                float azimuth, float elevation, float distance,
                float morphZ, float audioEnergy, float timeSec)
    {
        if (!surfacePipeline_ || !surfaceVertexBuffer_) return;

        float aspect = static_cast<float>(std::max(width, 1)) / static_cast<float>(std::max(height, 1));
        glm::mat4 proj = glm::perspective(glm::radians(38.0f), aspect, 0.1f, 50.0f);

        glm::vec3 eye(
            distance * std::cos(elevation) * std::sin(azimuth),
            distance * std::sin(elevation),
            distance * std::cos(elevation) * std::cos(azimuth)
        );
        glm::mat4 view = glm::lookAt(eye, glm::vec3(0.0f, -0.05f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 viewProj = proj * view;

        struct Uniforms {
            glm::mat4 viewProj;
            glm::vec4 cameraPos;
            float morphZ;
            float energy;
            float time;
            float pad;
        } u{};
        u.viewProj = viewProj;
        u.cameraPos = glm::vec4(eye, 1.0f);
        u.morphZ = morphZ;
        u.energy = audioEnergy;
        u.time = timeSec;
        u.pad = 0.0f;

        wgpuQueueWriteBuffer(queue_, uniformBuffer_, 0, &u, sizeof(u));

        // 1. Perspective Floor Grid
        if (floorPipeline_ && floorVertexBuffer_ && floorVertexCount_ > 0) {
            wgpuRenderPassEncoderSetPipeline(pass, floorPipeline_);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);
            wgpuRenderPassEncoderSetVertexBuffer(pass, 0, floorVertexBuffer_, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderDraw(pass, floorVertexCount_, 1, 0, 0);
        }

        // 2. Translucent Iridescent Wavetable Surface
        wgpuRenderPassEncoderSetPipeline(pass, surfacePipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, surfaceVertexBuffer_, 0, WGPU_WHOLE_SIZE);
        wgpuRenderPassEncoderSetIndexBuffer(pass, surfaceIndexBuffer_, WGPUIndexFormat_Uint32, 0, WGPU_WHOLE_SIZE);
        wgpuRenderPassEncoderDrawIndexed(pass, surfaceIndexCount_, 1, 0, 0, 0);

        // 3. Glowing Wireframe Ridges
        if (wirePipeline_ && wireVertexBuffer_ && wireVertexCount_ > 0) {
            wgpuRenderPassEncoderSetPipeline(pass, wirePipeline_);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);
            wgpuRenderPassEncoderSetVertexBuffer(pass, 0, wireVertexBuffer_, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderDraw(pass, wireVertexCount_, 1, 0, 0);
        }

        // 4. Active Playhead Slice Ribbon + Curtain
        if (slicePipeline_ && sliceVertexBuffer_ && sliceVertexCount_ > 0) {
            wgpuRenderPassEncoderSetPipeline(pass, slicePipeline_);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);
            wgpuRenderPassEncoderSetVertexBuffer(pass, 0, sliceVertexBuffer_, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderDraw(pass, sliceVertexCount_, 1, 0, 0);
        }
    }

private:
    void initPipelines() {
        // Uniform buffer (96 bytes)
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 96;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device_, &ubDesc);

        WGPUBindGroupLayoutEntry bglEntry = {};
        bglEntry.binding = 0;
        bglEntry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        bglEntry.buffer.type = WGPUBufferBindingType_Uniform;
        bglEntry.buffer.minBindingSize = 96;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 1;
        bglDesc.entries = &bglEntry;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device_, &bglDesc);

        WGPUBindGroupEntry bgEntry = {};
        bgEntry.binding = 0;
        bgEntry.buffer = uniformBuffer_;
        bgEntry.size = 96;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 1;
        bgDesc.entries = &bgEntry;
        bindGroup_ = wgpuDeviceCreateBindGroup(device_, &bgDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device_, &plDesc);

        auto createShader = [&](const char* code, const char* label) {
            WGPUShaderSourceWGSL wgsl = {};
            wgsl.chain.sType = WGPUSType_ShaderSourceWGSL;
            wgsl.code = wgpuStr(code);
            WGPUShaderModuleDescriptor md = {};
            md.nextInChain = &wgsl.chain;
            md.label = wgpuStr(label);
            return wgpuDeviceCreateShaderModule(device_, &md);
        };

        WGPUBlendState alphaBlend = {};
        alphaBlend.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        alphaBlend.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        alphaBlend.color.operation = WGPUBlendOperation_Add;
        alphaBlend.alpha.srcFactor = WGPUBlendFactor_One;
        alphaBlend.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        alphaBlend.alpha.operation = WGPUBlendOperation_Add;

        WGPUBlendState additiveBlend = {};
        additiveBlend.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        additiveBlend.color.dstFactor = WGPUBlendFactor_One;
        additiveBlend.color.operation = WGPUBlendOperation_Add;
        additiveBlend.alpha.srcFactor = WGPUBlendFactor_One;
        additiveBlend.alpha.dstFactor = WGPUBlendFactor_One;
        additiveBlend.alpha.operation = WGPUBlendOperation_Add;

        // ── 1. Iridescent Surface Pipeline ────────────────────────────────────
        const char* surfWGSL = R"(
struct Uniforms {
    viewProj: mat4x4f,
    cameraPos: vec4f,
    morphZ: f32,
    energy: f32,
    time: f32,
    pad: f32,
}
@group(0) @binding(0) var<uniform> u: Uniforms;

struct VSOut {
    @builtin(position) pos: vec4f,
    @location(0) worldPos: vec3f,
    @location(1) normal: vec3f,
    @location(2) uv: vec2f,
}

@vertex
fn vs_main(@location(0) pos: vec3f, @location(1) normal: vec3f, @location(2) uv: vec2f) -> VSOut {
    var out: VSOut;
    out.pos = u.viewProj * vec4f(pos, 1.0);
    out.worldPos = pos;
    out.normal = normal;
    out.uv = uv;
    return out;
}

@fragment
fn fs_main(in: VSOut) -> @location(0) vec4f {
    let n = normalize(in.normal);
    let v = normalize(u.cameraPos.xyz - in.worldPos);
    let ndotv = abs(dot(n, v));
    let fresnel = pow(1.0 - ndotv, 2.2);

    let lightDir = normalize(vec3f(0.4, 0.9, 0.5));
    let diff = max(abs(dot(n, lightDir)), 0.15);

    // Iridescent palette across Z (deep indigo -> electric cyan -> violet/magenta)
    let cLow  = vec3f(0.05, 0.16, 0.36);
    let cMid  = vec3f(0.06, 0.72, 0.94);
    let cHigh = vec3f(0.84, 0.24, 0.92);

    let hNorm = clamp(in.worldPos.y * 0.85 + 0.5, 0.0, 1.0);
    var base = mix(cLow, mix(cMid, cHigh, in.uv.y), hNorm * 0.8 + 0.2);

    // Highlight proximity to active playhead slice
    let distZ = abs(in.uv.y - u.morphZ);
    let sliceGlow = exp(-distZ * distZ * 110.0) * (0.9 + 0.7 * u.energy);

    let lit = base * (0.38 + 0.65 * diff) + vec3f(0.18, 0.88, 1.0) * fresnel * 0.55
            + vec3f(0.45, 0.96, 1.0) * sliceGlow * 0.85;

    let alpha = clamp(0.42 + 0.22 * fresnel + 0.32 * sliceGlow, 0.0, 0.92);
    return vec4f(lit, alpha);
}
)";
        WGPUShaderModule surfMod = createShader(surfWGSL, "Wavetable Surface");
        WGPUVertexAttribute surfAttrs[3] = {};
        surfAttrs[0].format = WGPUVertexFormat_Float32x3; surfAttrs[0].offset = 0;  surfAttrs[0].shaderLocation = 0;
        surfAttrs[1].format = WGPUVertexFormat_Float32x3; surfAttrs[1].offset = 12; surfAttrs[1].shaderLocation = 1;
        surfAttrs[2].format = WGPUVertexFormat_Float32x2; surfAttrs[2].offset = 24; surfAttrs[2].shaderLocation = 2;
        WGPUVertexBufferLayout surfVB = {};
        surfVB.arrayStride = 32;
        surfVB.stepMode = WGPUVertexStepMode_Vertex;
        surfVB.attributeCount = 3;
        surfVB.attributes = surfAttrs;

        WGPUColorTargetState surfTarget = {};
        surfTarget.format = WGPUTextureFormat_BGRA8Unorm;
        surfTarget.blend = &alphaBlend;
        surfTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState surfFrag = {};
        surfFrag.module = surfMod;
        surfFrag.entryPoint = wgpuStr("fs_main");
        surfFrag.targetCount = 1;
        surfFrag.targets = &surfTarget;

        WGPUDepthStencilState depthState = {};
        depthState.format = WGPUTextureFormat_Depth24Plus;
        depthState.depthWriteEnabled = WGPUOptionalBool_True;
        depthState.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor surfDesc = {};
        surfDesc.label = wgpuStr("Wavetable Surface Pipeline");
        surfDesc.layout = pipelineLayout;
        surfDesc.vertex.module = surfMod;
        surfDesc.vertex.entryPoint = wgpuStr("vs_main");
        surfDesc.vertex.bufferCount = 1;
        surfDesc.vertex.buffers = &surfVB;
        surfDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        surfDesc.primitive.cullMode = WGPUCullMode_None;
        surfDesc.depthStencil = &depthState;
        surfDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        surfDesc.multisample.mask = ~0u;
        surfDesc.fragment = &surfFrag;
        surfacePipeline_ = wgpuDeviceCreateRenderPipeline(device_, &surfDesc);
        wgpuShaderModuleRelease(surfMod);

        // ── 2. Glowing Wireframe Ridges Pipeline ──────────────────────────────
        const char* wireWGSL = R"(
struct Uniforms {
    viewProj: mat4x4f,
    cameraPos: vec4f,
    morphZ: f32,
    energy: f32,
    time: f32,
    pad: f32,
}
@group(0) @binding(0) var<uniform> u: Uniforms;

struct VSOut {
    @builtin(position) pos: vec4f,
    @location(0) uv: vec2f,
    @location(1) yVal: f32,
}

@vertex
fn vs_main(@location(0) pos: vec3f, @location(1) uv: vec2f) -> VSOut {
    var out: VSOut;
    out.pos = u.viewProj * vec4f(pos, 1.0);
    out.uv = uv;
    out.yVal = pos.y;
    return out;
}

@fragment
fn fs_main(in: VSOut) -> @location(0) vec4f {
    let distZ = abs(in.uv.y - u.morphZ);
    let nearSlice = exp(-distZ * distZ * 90.0);
    let cA = vec3f(0.12, 0.85, 1.0);
    let cB = vec3f(0.95, 0.30, 0.85);
    let col = mix(mix(cA, cB, in.uv.y), vec3f(0.85, 1.0, 1.0), nearSlice * 0.85);
    let alpha = clamp(0.26 + 0.25 * clamp(in.yVal + 0.5, 0.0, 1.0) + 0.65 * nearSlice, 0.0, 1.0);
    return vec4f(col, alpha);
}
)";
        WGPUShaderModule wireMod = createShader(wireWGSL, "Wavetable Wire");
        WGPUVertexAttribute wireAttrs[2] = {};
        wireAttrs[0].format = WGPUVertexFormat_Float32x3; wireAttrs[0].offset = 0;  wireAttrs[0].shaderLocation = 0;
        wireAttrs[1].format = WGPUVertexFormat_Float32x2; wireAttrs[1].offset = 12; wireAttrs[1].shaderLocation = 1;
        WGPUVertexBufferLayout wireVB = {};
        wireVB.arrayStride = 20;
        wireVB.stepMode = WGPUVertexStepMode_Vertex;
        wireVB.attributeCount = 2;
        wireVB.attributes = wireAttrs;

        WGPUColorTargetState addTarget = {};
        addTarget.format = WGPUTextureFormat_BGRA8Unorm;
        addTarget.blend = &additiveBlend;
        addTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState wireFrag = {};
        wireFrag.module = wireMod;
        wireFrag.entryPoint = wgpuStr("fs_main");
        wireFrag.targetCount = 1;
        wireFrag.targets = &addTarget;

        WGPUDepthStencilState depthReadOnly = depthState;
        depthReadOnly.depthWriteEnabled = WGPUOptionalBool_False;
        depthReadOnly.depthCompare = WGPUCompareFunction_LessEqual;

        WGPURenderPipelineDescriptor wireDesc = {};
        wireDesc.label = wgpuStr("Wavetable Wire Pipeline");
        wireDesc.layout = pipelineLayout;
        wireDesc.vertex.module = wireMod;
        wireDesc.vertex.entryPoint = wgpuStr("vs_main");
        wireDesc.vertex.bufferCount = 1;
        wireDesc.vertex.buffers = &wireVB;
        wireDesc.primitive.topology = WGPUPrimitiveTopology_LineList;
        wireDesc.depthStencil = &depthReadOnly;
        wireDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        wireDesc.multisample.mask = ~0u;
        wireDesc.fragment = &wireFrag;
        wirePipeline_ = wgpuDeviceCreateRenderPipeline(device_, &wireDesc);
        wgpuShaderModuleRelease(wireMod);

        // ── 3. Active Playhead Slice Ribbon & Curtain Pipeline ────────────────
        const char* sliceWGSL = R"(
struct Uniforms {
    viewProj: mat4x4f,
    cameraPos: vec4f,
    morphZ: f32,
    energy: f32,
    time: f32,
    pad: f32,
}
@group(0) @binding(0) var<uniform> u: Uniforms;

struct VSOut {
    @builtin(position) pos: vec4f,
    @location(0) a: f32,
}

@vertex
fn vs_main(@location(0) pos: vec3f, @location(1) a: f32) -> VSOut {
    var out: VSOut;
    out.pos = u.viewProj * vec4f(pos, 1.0);
    out.a = a;
    return out;
}

@fragment
fn fs_main(in: VSOut) -> @location(0) vec4f {
    let pulse = 0.85 + 0.35 * u.energy;
    if (in.a > 1.0) {
        return vec4f(0.85, 0.98, 1.0, 0.96);
    }
    return vec4f(0.15, 0.92, 1.0, in.a * 0.42 * pulse);
}
)";
        WGPUShaderModule sliceMod = createShader(sliceWGSL, "Wavetable Active Slice");
        WGPUVertexAttribute sliceAttrs[2] = {};
        sliceAttrs[0].format = WGPUVertexFormat_Float32x3; sliceAttrs[0].offset = 0;  sliceAttrs[0].shaderLocation = 0;
        sliceAttrs[1].format = WGPUVertexFormat_Float32;   sliceAttrs[1].offset = 12; sliceAttrs[1].shaderLocation = 1;
        WGPUVertexBufferLayout sliceVB = {};
        sliceVB.arrayStride = 16;
        sliceVB.stepMode = WGPUVertexStepMode_Vertex;
        sliceVB.attributeCount = 2;
        sliceVB.attributes = sliceAttrs;

        WGPUFragmentState sliceFrag = {};
        sliceFrag.module = sliceMod;
        sliceFrag.entryPoint = wgpuStr("fs_main");
        sliceFrag.targetCount = 1;
        sliceFrag.targets = &addTarget;

        WGPURenderPipelineDescriptor sliceDesc = {};
        sliceDesc.label = wgpuStr("Wavetable Slice Pipeline");
        sliceDesc.layout = pipelineLayout;
        sliceDesc.vertex.module = sliceMod;
        sliceDesc.vertex.entryPoint = wgpuStr("vs_main");
        sliceDesc.vertex.bufferCount = 1;
        sliceDesc.vertex.buffers = &sliceVB;
        sliceDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        sliceDesc.primitive.cullMode = WGPUCullMode_None;
        sliceDesc.depthStencil = &depthReadOnly;
        sliceDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        sliceDesc.multisample.mask = ~0u;
        sliceDesc.fragment = &sliceFrag;
        slicePipeline_ = wgpuDeviceCreateRenderPipeline(device_, &sliceDesc);
        wgpuShaderModuleRelease(sliceMod);

        // ── 4. Floor Grid Pipeline ────────────────────────────────────────────
        const char* floorWGSL = R"(
struct Uniforms {
    viewProj: mat4x4f,
    cameraPos: vec4f,
    morphZ: f32,
    energy: f32,
    time: f32,
    pad: f32,
}
@group(0) @binding(0) var<uniform> u: Uniforms;

struct VSOut {
    @builtin(position) pos: vec4f,
    @location(0) worldPos: vec3f,
}

@vertex
fn vs_main(@location(0) pos: vec3f) -> VSOut {
    var out: VSOut;
    out.pos = u.viewProj * vec4f(pos, 1.0);
    out.worldPos = pos;
    return out;
}

@fragment
fn fs_main(in: VSOut) -> @location(0) vec4f {
    let r = length(in.worldPos.xz) / 3.6;
    let fade = clamp(1.0 - r * r, 0.0, 1.0);
    return vec4f(0.18, 0.36, 0.56, 0.28 * fade);
}
)";
        WGPUShaderModule floorMod = createShader(floorWGSL, "Wavetable Floor");
        WGPUVertexAttribute floorAttr = {};
        floorAttr.format = WGPUVertexFormat_Float32x3;
        floorAttr.offset = 0;
        floorAttr.shaderLocation = 0;
        WGPUVertexBufferLayout floorVB = {};
        floorVB.arrayStride = 12;
        floorVB.stepMode = WGPUVertexStepMode_Vertex;
        floorVB.attributeCount = 1;
        floorVB.attributes = &floorAttr;

        WGPUFragmentState floorFrag = {};
        floorFrag.module = floorMod;
        floorFrag.entryPoint = wgpuStr("fs_main");
        floorFrag.targetCount = 1;
        floorFrag.targets = &surfTarget;

        WGPURenderPipelineDescriptor floorDesc = {};
        floorDesc.label = wgpuStr("Wavetable Floor Pipeline");
        floorDesc.layout = pipelineLayout;
        floorDesc.vertex.module = floorMod;
        floorDesc.vertex.entryPoint = wgpuStr("vs_main");
        floorDesc.vertex.bufferCount = 1;
        floorDesc.vertex.buffers = &floorVB;
        floorDesc.primitive.topology = WGPUPrimitiveTopology_LineList;
        floorDesc.depthStencil = &depthReadOnly;
        floorDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        floorDesc.multisample.mask = ~0u;
        floorDesc.fragment = &floorFrag;
        floorPipeline_ = wgpuDeviceCreateRenderPipeline(device_, &floorDesc);
        wgpuShaderModuleRelease(floorMod);

        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void initFloorGrid() {
        std::vector<float> verts;
        const float y = -0.82f;
        const int lines = 14;
        const float extent = 2.8f;
        for (int i = -lines; i <= lines; ++i) {
            float t = (static_cast<float>(i) / static_cast<float>(lines)) * extent;
            verts.push_back(t); verts.push_back(y); verts.push_back(-extent);
            verts.push_back(t); verts.push_back(y); verts.push_back(extent);
            verts.push_back(-extent); verts.push_back(y); verts.push_back(t);
            verts.push_back(extent); verts.push_back(y); verts.push_back(t);
        }
        floorVertexCount_ = static_cast<uint32_t>(verts.size() / 3);
        WGPUBufferDescriptor desc = {};
        desc.size = verts.size() * sizeof(float);
        desc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        floorVertexBuffer_ = wgpuDeviceCreateBuffer(device_, &desc);
        wgpuQueueWriteBuffer(queue_, floorVertexBuffer_, 0, verts.data(), desc.size);
    }

    void releaseResources() {
        if (floorVertexBuffer_) wgpuBufferRelease(floorVertexBuffer_);
        if (sliceVertexBuffer_) wgpuBufferRelease(sliceVertexBuffer_);
        if (wireVertexBuffer_) wgpuBufferRelease(wireVertexBuffer_);
        if (surfaceIndexBuffer_) wgpuBufferRelease(surfaceIndexBuffer_);
        if (surfaceVertexBuffer_) wgpuBufferRelease(surfaceVertexBuffer_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (floorPipeline_) wgpuRenderPipelineRelease(floorPipeline_);
        if (slicePipeline_) wgpuRenderPipelineRelease(slicePipeline_);
        if (wirePipeline_) wgpuRenderPipelineRelease(wirePipeline_);
        if (surfacePipeline_) wgpuRenderPipelineRelease(surfacePipeline_);
    }

    WGPUDevice device_ = nullptr;
    WGPUQueue queue_ = nullptr;
    int sampleCount_ = 4;

    WGPURenderPipeline surfacePipeline_ = nullptr;
    WGPURenderPipeline wirePipeline_ = nullptr;
    WGPURenderPipeline slicePipeline_ = nullptr;
    WGPURenderPipeline floorPipeline_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBuffer surfaceVertexBuffer_ = nullptr;
    WGPUBuffer surfaceIndexBuffer_ = nullptr;
    uint32_t surfaceIndexCount_ = 0;

    WGPUBuffer wireVertexBuffer_ = nullptr;
    uint32_t wireVertexCount_ = 0;

    WGPUBuffer sliceVertexBuffer_ = nullptr;
    uint32_t sliceVertexCount_ = 0;

    WGPUBuffer floorVertexBuffer_ = nullptr;
    uint32_t floorVertexCount_ = 0;

    std::vector<float> cachedHeights_;
};

} // namespace aura
