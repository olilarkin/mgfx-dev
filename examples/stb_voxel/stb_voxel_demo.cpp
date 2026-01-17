#define STB_VOXEL_RENDER_IMPLEMENTATION
#define STBVOX_CONFIG_MODE 20  // Untextured, 32-byte quads with face attributes

#include "stb_voxel_demo.h"
#include "stb_voxel_render.h"
#include "wgpu_utils.h"
#include <SDL3/SDL_keycode.h>
#include <imgui.h>
#include <cmath>
#include <algorithm>

// Block colors (Minecraft-style)
const StbVoxelDemo::BlockColor StbVoxelDemo::BLOCK_COLORS[] = {
    {0, 0, 0},       // Air (not rendered)
    {95, 159, 53},   // Grass (green top)
    {134, 96, 67},   // Dirt (brown)
    {128, 128, 128}, // Stone (gray)
    {237, 201, 175}, // Sand (beige)
    {64, 164, 223},  // Water (blue)
    {160, 82, 45},   // Wood (brown)
    {34, 139, 34},   // Leaves (green)
    {255, 250, 250}, // Snow (white)
    {50, 50, 50},    // Bedrock (dark gray)
};

// Default normals from stb_voxel_render.h
static const float NORMALS[32][3] = {
    { 1,0,0 },  // east
    { 0,1,0 },  // north
    { -1,0,0 }, // west
    { 0,-1,0 }, // south
    { 0,0,1 },  // up
    { 0,0,-1 }, // down
    { 0.7071f,0, 0.7071f },
    { 0.7071f,0, -0.7071f },
    { 0.7071f,0, 0.7071f },
    { 0, 0.7071f, 0.7071f },
    { -0.7071f,0, 0.7071f },
    { 0,-0.7071f, 0.7071f },
    { 0.5773f, 0.5773f, 0.5773f },
    { 0.5773f, 0.5773f,-0.5773f },
    { 0, 0.7071f, 0.7071f },
    { 0, 0.7071f, -0.7071f },
    { 0.7071f,0, -0.7071f },
    { 0, 0.7071f, -0.7071f },
    { -0.7071f,0, -0.7071f },
    { 0,-0.7071f, -0.7071f },
    { -0.5773f, 0.5773f, 0.5773f },
    { -0.5773f, 0.5773f,-0.5773f },
    { -0.7071f,0, 0.7071f },
    { -0.7071f,0, -0.7071f },
    { 0.5773f, 0.5773f,0.5773f },
    { -0.5773f, 0.5773f,0.5773f },
    { -0.5773f,-0.5773f,0.5773f },
    { 0.5773f,-0.5773f,0.5773f },
    { -0.5773f,-0.5773f, 0.5773f },
    { -0.5773f,-0.5773f,-0.5773f },
    { 0,-0.7071f, 0.7071f },
    { 0,-0.7071f, -0.7071f },
};

StbVoxelDemo::StbVoxelDemo(mgfx::Context& ctx)
    : ctx_(ctx)
    , window_(ctx.windows()[0])
{
    // Allocate voxel data
    blockTypes_.resize(CHUNK_SIZE_X * CHUNK_SIZE_Y * CHUNK_SIZE_Z, 0);

    // Set up camera
    orbitControls_.setTarget(glm::vec3(CHUNK_SIZE_X / 2.0f, CHUNK_SIZE_Z / 4.0f, CHUNK_SIZE_Y / 2.0f));
    orbitControls_.setDistance(80.0f);
    orbitControls_.setPitch(0.5f);
    orbitControls_.setYaw(-0.7f);
    orbitControls_.setDistanceLimits(10.0f, 200.0f);

    // Generate terrain
    generateTerrain();
    buildMesh();

    // Create rendering resources
    createOffscreenResources();
    createPipeline();
    createBuffers();
    createBlitPipeline();
}

StbVoxelDemo::~StbVoxelDemo() {
    releaseBlitResources();
    releaseOffscreenResources();
    if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
    if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
    if (normalBuffer_) wgpuBufferRelease(normalBuffer_);
    if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
    if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
    if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
    if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
}

// Simple 2D value noise
float StbVoxelDemo::noise2D(float x, float y) {
    int xi = static_cast<int>(std::floor(x));
    int yi = static_cast<int>(std::floor(y));
    float xf = x - xi;
    float yf = y - yi;

    // Hash function
    auto hash = [this](int x, int y) -> float {
        int n = x + y * 57 + terrainSeed_ * 131;
        n = (n << 13) ^ n;
        return 1.0f - static_cast<float>((n * (n * n * 15731 + 789221) + 1376312589) & 0x7fffffff) / 1073741824.0f;
    };

    // Bilinear interpolation
    float v00 = hash(xi, yi);
    float v10 = hash(xi + 1, yi);
    float v01 = hash(xi, yi + 1);
    float v11 = hash(xi + 1, yi + 1);

    // Smooth interpolation
    float sx = xf * xf * (3.0f - 2.0f * xf);
    float sy = yf * yf * (3.0f - 2.0f * yf);

    float v0 = v00 + sx * (v10 - v00);
    float v1 = v01 + sx * (v11 - v01);
    return v0 + sy * (v1 - v0);
}

float StbVoxelDemo::fbm(float x, float y, int octaves) {
    float value = 0.0f;
    float amplitude = 1.0f;
    float frequency = 1.0f;
    float maxValue = 0.0f;

    for (int i = 0; i < octaves; ++i) {
        value += amplitude * noise2D(x * frequency, y * frequency);
        maxValue += amplitude;
        amplitude *= 0.5f;
        frequency *= 2.0f;
    }

    return value / maxValue;
}

StbVoxelDemo::BlockType StbVoxelDemo::getBlockAt(int x, int y, int z) {
    if (x < 0 || x >= CHUNK_SIZE_X || y < 0 || y >= CHUNK_SIZE_Y || z < 0 || z >= CHUNK_SIZE_Z) {
        return BlockType::Air;
    }
    int idx = x + y * CHUNK_SIZE_X + z * CHUNK_SIZE_X * CHUNK_SIZE_Y;
    return static_cast<BlockType>(blockTypes_[idx]);
}

void StbVoxelDemo::generateTerrain() {
    std::fill(blockTypes_.begin(), blockTypes_.end(), 0);

    for (int y = 0; y < CHUNK_SIZE_Y; ++y) {
        for (int x = 0; x < CHUNK_SIZE_X; ++x) {
            // Generate height using FBM noise
            float nx = x * terrainScale_;
            float ny = y * terrainScale_;
            float height = fbm(nx, ny, 4) * 0.5f + 0.5f; // Normalize to 0-1
            int maxHeight = static_cast<int>(height * terrainHeight_) + 5;

            // Add some variation for mountains
            float mountainNoise = fbm(nx * 0.5f, ny * 0.5f, 3) * 0.5f + 0.5f;
            if (mountainNoise > 0.6f) {
                maxHeight += static_cast<int>((mountainNoise - 0.6f) * 30.0f);
            }

            maxHeight = std::min(maxHeight, CHUNK_SIZE_Z - 1);

            for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
                int idx = x + y * CHUNK_SIZE_X + z * CHUNK_SIZE_X * CHUNK_SIZE_Y;

                if (z == 0) {
                    blockTypes_[idx] = static_cast<uint8_t>(BlockType::Bedrock);
                } else if (z < maxHeight - 4) {
                    blockTypes_[idx] = static_cast<uint8_t>(BlockType::Stone);
                } else if (z < maxHeight - 1) {
                    blockTypes_[idx] = static_cast<uint8_t>(BlockType::Dirt);
                } else if (z < maxHeight) {
                    // Surface block - grass or snow based on height
                    if (z > 25) {
                        blockTypes_[idx] = static_cast<uint8_t>(BlockType::Snow);
                    } else {
                        blockTypes_[idx] = static_cast<uint8_t>(BlockType::Grass);
                    }
                } else if (z < 8) {
                    // Water level
                    blockTypes_[idx] = static_cast<uint8_t>(BlockType::Water);
                } else {
                    blockTypes_[idx] = static_cast<uint8_t>(BlockType::Air);
                }
            }
        }
    }
}

void StbVoxelDemo::buildMesh() {
    stbvox_mesh_maker mm;
    stbvox_init_mesh_maker(&mm);

    // Set up input data
    stbvox_input_description* input = stbvox_get_input_description(&mm);

    // Create geometry array (solid cubes)
    std::vector<uint8_t> geometry(CHUNK_SIZE_X * CHUNK_SIZE_Y * CHUNK_SIZE_Z, 0);

    // Create RGB color array
    std::vector<stbvox_rgb> rgb(CHUNK_SIZE_X * CHUNK_SIZE_Y * CHUNK_SIZE_Z);

    for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
        for (int y = 0; y < CHUNK_SIZE_Y; ++y) {
            for (int x = 0; x < CHUNK_SIZE_X; ++x) {
                int idx = x + y * CHUNK_SIZE_X + z * CHUNK_SIZE_X * CHUNK_SIZE_Y;
                BlockType bt = static_cast<BlockType>(blockTypes_[idx]);

                if (bt != BlockType::Air) {
                    geometry[idx] = STBVOX_GEOM_solid;
                    const BlockColor& col = BLOCK_COLORS[static_cast<int>(bt)];
                    rgb[idx].r = col.r;
                    rgb[idx].g = col.g;
                    rgb[idx].b = col.b;
                }
            }
        }
    }

    input->blocktype = nullptr;  // Not using blocktype palette
    input->geometry = geometry.data();
    input->rgb = rgb.data();
    input->lighting = nullptr;  // We'll compute lighting in shader

    // Set strides
    stbvox_set_input_stride(&mm, CHUNK_SIZE_X, CHUNK_SIZE_X * CHUNK_SIZE_Y);

    // Set input range (leave 1 voxel border for neighbor data)
    stbvox_set_input_range(&mm, 1, 1, 1, CHUNK_SIZE_X - 1, CHUNK_SIZE_Y - 1, CHUNK_SIZE_Z - 1);

    // Allocate output buffer (32 bytes per quad, estimate max quads)
    size_t maxQuads = CHUNK_SIZE_X * CHUNK_SIZE_Y * CHUNK_SIZE_Z * 3; // Rough estimate
    meshBuffer_.resize(maxQuads * 32);

    stbvox_set_buffer(&mm, 0, 0, meshBuffer_.data(), meshBuffer_.size());

    // Generate mesh
    stbvox_make_mesh(&mm);

    // Get actual quad count
    quadCount_ = static_cast<uint32_t>(stbvox_get_quad_count(&mm, 0));

    // Trim buffer to actual size
    meshBuffer_.resize(quadCount_ * 32);

    printf("Generated %u quads (%zu bytes)\n", quadCount_, meshBuffer_.size());
}

void StbVoxelDemo::createPipeline() {
    WGPUDevice device = ctx_.device();

    // WGSL shader for voxel rendering
    // Vertex format: 8 bytes per vertex (4 bytes vertex data + 4 bytes face data)
    // - Vertex (uint32): x[0:6], y[7:13], z[14:22], ao[23:28], texlerp[29:31]
    // - Face (4 uint8): R, G, B, face_info (normal<<2 | rotation)
    const char* shaderSource = R"(
struct Uniforms {
    viewProj: mat4x4f,
    model: mat4x4f,
    cameraPos: vec4f,
    lightDir: vec4f,
    ambientColor: vec4f,
    sunColor: vec4f,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var<storage, read> normals: array<vec4f, 32>;

struct VertexInput {
    @location(0) vertexData: u32,
    @location(1) faceData: u32,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) worldPos: vec3f,
    @location(1) normal: vec3f,
    @location(2) color: vec3f,
    @location(3) ao: f32,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var output: VertexOutput;

    // Decode vertex position from packed uint32
    let x = f32(in.vertexData & 0x7Fu);
    let y = f32((in.vertexData >> 7u) & 0x7Fu);
    let z = f32((in.vertexData >> 14u) & 0x1FFu);
    let ao = f32((in.vertexData >> 23u) & 0x3Fu) / 63.0;

    // Decode face data
    let r = f32(in.faceData & 0xFFu) / 255.0;
    let g = f32((in.faceData >> 8u) & 0xFFu) / 255.0;
    let b = f32((in.faceData >> 16u) & 0xFFu) / 255.0;
    let faceInfo = (in.faceData >> 24u) & 0xFFu;
    let normalIdx = (faceInfo >> 2u) & 0x1Fu;

    // Get normal from table
    let normal = normals[normalIdx].xyz;

    // Transform position
    let localPos = vec3f(x, z, y);  // Swap Y and Z for standard up axis
    let worldPos = (uniforms.model * vec4f(localPos, 1.0)).xyz;

    output.position = uniforms.viewProj * vec4f(worldPos, 1.0);
    output.worldPos = worldPos;
    output.normal = normal;
    output.color = vec3f(r, g, b);
    output.ao = ao;

    return output;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Transform normal to world space (swap Y and Z to match position transform)
    let worldNormal = normalize(vec3f(in.normal.x, in.normal.z, in.normal.y));

    // Simple directional lighting
    let lightDir = normalize(uniforms.lightDir.xyz);
    let NdotL = max(dot(worldNormal, lightDir), 0.0);

    // Half-lambert for softer lighting
    let halfLambert = NdotL * 0.5 + 0.5;

    // Combine lighting with AO
    let ao = mix(0.3, 1.0, in.ao);
    let ambient = uniforms.ambientColor.xyz * ao;
    let diffuse = uniforms.sunColor.xyz * halfLambert * ao;

    // Final color
    let lit = in.color * (ambient + diffuse);

    // Simple fog based on distance
    let dist = length(in.worldPos - uniforms.cameraPos.xyz);
    let fogFactor = clamp(1.0 - exp(-dist * 0.008), 0.0, 1.0);
    let fogColor = vec3f(0.7, 0.8, 0.95);
    let finalColor = mix(lit, fogColor, fogFactor);

    return vec4f(finalColor, 1.0);
}
)";

    WGPUShaderSourceWGSL wgslSource = {};
    wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgslSource.code = toStringView(shaderSource);

    WGPUShaderModuleDescriptor shaderDesc = {};
    shaderDesc.nextInChain = &wgslSource.chain;
    shaderDesc.label = toStringView("Voxel Shader");

    if (!shaderModule_) {
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);
    }

    // Bind group layout
    WGPUBindGroupLayoutEntry bglEntries[2] = {};
    // Uniform buffer
    bglEntries[0].binding = 0;
    bglEntries[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
    bglEntries[0].buffer.type = WGPUBufferBindingType_Uniform;
    bglEntries[0].buffer.minBindingSize = sizeof(float) * (16 + 16 + 4 + 4 + 4 + 4);

    // Normal table storage buffer
    bglEntries[1].binding = 1;
    bglEntries[1].visibility = WGPUShaderStage_Vertex;
    bglEntries[1].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
    bglEntries[1].buffer.minBindingSize = sizeof(float) * 4 * 32;

    WGPUBindGroupLayoutDescriptor bglDesc = {};
    bglDesc.entryCount = 2;
    bglDesc.entries = bglEntries;
    bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

    // Pipeline layout
    WGPUPipelineLayoutDescriptor plDesc = {};
    plDesc.bindGroupLayoutCount = 1;
    plDesc.bindGroupLayouts = &bindGroupLayout_;
    WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

    // Vertex attributes (8 bytes per vertex: 4 bytes vertex + 4 bytes face)
    WGPUVertexAttribute attrs[2] = {};
    attrs[0].format = WGPUVertexFormat_Uint32;
    attrs[0].offset = 0;
    attrs[0].shaderLocation = 0;  // vertexData

    attrs[1].format = WGPUVertexFormat_Uint32;
    attrs[1].offset = 4;
    attrs[1].shaderLocation = 1;  // faceData

    WGPUVertexBufferLayout vertexLayout = {};
    vertexLayout.arrayStride = 8;  // 8 bytes per vertex
    vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
    vertexLayout.attributeCount = 2;
    vertexLayout.attributes = attrs;

    WGPUColorTargetState colorTarget = {};
    colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
    colorTarget.writeMask = WGPUColorWriteMask_All;

    WGPUFragmentState fragmentState = {};
    fragmentState.module = shaderModule_;
    fragmentState.entryPoint = toStringView("fs_main");
    fragmentState.targetCount = 1;
    fragmentState.targets = &colorTarget;

    WGPUDepthStencilState depthStencil = {};
    depthStencil.format = WGPUTextureFormat_Depth24Plus;
    depthStencil.depthWriteEnabled = WGPUOptionalBool_True;
    depthStencil.depthCompare = WGPUCompareFunction_Less;

    WGPURenderPipelineDescriptor pipelineDesc = {};
    pipelineDesc.label = toStringView("Voxel Pipeline");
    pipelineDesc.layout = pipelineLayout;
    pipelineDesc.vertex.module = shaderModule_;
    pipelineDesc.vertex.entryPoint = toStringView("vs_main");
    pipelineDesc.vertex.bufferCount = 1;
    pipelineDesc.vertex.buffers = &vertexLayout;
    pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
    pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
    pipelineDesc.multisample.count = sampleCount_;
    pipelineDesc.multisample.mask = ~0u;
    pipelineDesc.fragment = &fragmentState;
    pipelineDesc.depthStencil = &depthStencil;

    pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
    wgpuPipelineLayoutRelease(pipelineLayout);
}

void StbVoxelDemo::createOffscreenResources() {
    WGPUDevice device = ctx_.device();

    textureWidth_ = static_cast<uint32_t>(window_->pixelWidth());
    textureHeight_ = static_cast<uint32_t>(window_->pixelHeight());
    if (textureWidth_ == 0) textureWidth_ = 1;
    if (textureHeight_ == 0) textureHeight_ = 1;

    // MSAA texture
    if (sampleCount_ > 1) {
        WGPUTextureDescriptor msaaDesc = {};
        msaaDesc.size = {textureWidth_, textureHeight_, 1};
        msaaDesc.mipLevelCount = 1;
        msaaDesc.sampleCount = sampleCount_;
        msaaDesc.dimension = WGPUTextureDimension_2D;
        msaaDesc.format = WGPUTextureFormat_BGRA8Unorm;
        msaaDesc.usage = WGPUTextureUsage_RenderAttachment;
        msaaTexture_ = wgpuDeviceCreateTexture(device, &msaaDesc);

        WGPUTextureViewDescriptor msaaViewDesc = {};
        msaaViewDesc.format = WGPUTextureFormat_BGRA8Unorm;
        msaaViewDesc.dimension = WGPUTextureViewDimension_2D;
        msaaViewDesc.mipLevelCount = 1;
        msaaViewDesc.arrayLayerCount = 1;
        msaaTextureView_ = wgpuTextureCreateView(msaaTexture_, &msaaViewDesc);
    }

    // Resolve texture
    WGPUTextureDescriptor resolveDesc = {};
    resolveDesc.size = {textureWidth_, textureHeight_, 1};
    resolveDesc.mipLevelCount = 1;
    resolveDesc.sampleCount = 1;
    resolveDesc.dimension = WGPUTextureDimension_2D;
    resolveDesc.format = WGPUTextureFormat_BGRA8Unorm;
    resolveDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    resolveTexture_ = wgpuDeviceCreateTexture(device, &resolveDesc);

    WGPUTextureViewDescriptor resolveViewDesc = {};
    resolveViewDesc.format = WGPUTextureFormat_BGRA8Unorm;
    resolveViewDesc.dimension = WGPUTextureViewDimension_2D;
    resolveViewDesc.mipLevelCount = 1;
    resolveViewDesc.arrayLayerCount = 1;
    resolveTextureView_ = wgpuTextureCreateView(resolveTexture_, &resolveViewDesc);

    // Depth texture
    WGPUTextureDescriptor depthDesc = {};
    depthDesc.size = {textureWidth_, textureHeight_, 1};
    depthDesc.mipLevelCount = 1;
    depthDesc.sampleCount = sampleCount_;
    depthDesc.dimension = WGPUTextureDimension_2D;
    depthDesc.format = WGPUTextureFormat_Depth24Plus;
    depthDesc.usage = WGPUTextureUsage_RenderAttachment;
    depthTexture_ = wgpuDeviceCreateTexture(device, &depthDesc);

    WGPUTextureViewDescriptor depthViewDesc = {};
    depthViewDesc.format = WGPUTextureFormat_Depth24Plus;
    depthViewDesc.dimension = WGPUTextureViewDimension_2D;
    depthViewDesc.mipLevelCount = 1;
    depthViewDesc.arrayLayerCount = 1;
    depthTextureView_ = wgpuTextureCreateView(depthTexture_, &depthViewDesc);

    // Sampler
    WGPUSamplerDescriptor samplerDesc = {};
    samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
    samplerDesc.magFilter = WGPUFilterMode_Linear;
    samplerDesc.minFilter = WGPUFilterMode_Linear;
    samplerDesc.maxAnisotropy = 1;
    sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
}

void StbVoxelDemo::createBlitPipeline() {
    WGPUDevice device = ctx_.device();

    const char* blitShaderSource = R"(
@group(0) @binding(0) var blitTexture: texture_2d<f32>;
@group(0) @binding(1) var blitSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var positions = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
    );
    var uvs = array<vec2f, 6>(
        vec2f(0.0, 1.0), vec2f(1.0, 1.0), vec2f(1.0, 0.0),
        vec2f(0.0, 1.0), vec2f(1.0, 0.0), vec2f(0.0, 0.0)
    );

    var output: VertexOutput;
    output.position = vec4f(positions[vertexIndex], 0.0, 1.0);
    output.uv = uvs[vertexIndex];
    return output;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    return textureSample(blitTexture, blitSampler, uv);
}
)";

    WGPUShaderSourceWGSL wgslSource = {};
    wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgslSource.code = toStringView(blitShaderSource);

    WGPUShaderModuleDescriptor shaderDesc = {};
    shaderDesc.nextInChain = &wgslSource.chain;
    shaderDesc.label = toStringView("Blit Shader");
    blitShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

    // Bind group layout
    WGPUBindGroupLayoutEntry entries[2] = {};
    entries[0].binding = 0;
    entries[0].visibility = WGPUShaderStage_Fragment;
    entries[0].texture.sampleType = WGPUTextureSampleType_Float;
    entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

    entries[1].binding = 1;
    entries[1].visibility = WGPUShaderStage_Fragment;
    entries[1].sampler.type = WGPUSamplerBindingType_Filtering;

    WGPUBindGroupLayoutDescriptor bglDesc = {};
    bglDesc.entryCount = 2;
    bglDesc.entries = entries;
    blitBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

    WGPUPipelineLayoutDescriptor plDesc = {};
    plDesc.bindGroupLayoutCount = 1;
    plDesc.bindGroupLayouts = &blitBindGroupLayout_;
    WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

    WGPUColorTargetState colorTarget = {};
    colorTarget.format = window_->surfaceFormat();
    colorTarget.writeMask = WGPUColorWriteMask_All;

    WGPUFragmentState fragmentState = {};
    fragmentState.module = blitShader_;
    fragmentState.entryPoint = toStringView("fs_main");
    fragmentState.targetCount = 1;
    fragmentState.targets = &colorTarget;

    WGPURenderPipelineDescriptor pipelineDesc = {};
    pipelineDesc.label = toStringView("Blit Pipeline");
    pipelineDesc.layout = pipelineLayout;
    pipelineDesc.vertex.module = blitShader_;
    pipelineDesc.vertex.entryPoint = toStringView("vs_main");
    pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    pipelineDesc.multisample.count = 1;
    pipelineDesc.multisample.mask = ~0u;
    pipelineDesc.fragment = &fragmentState;

    blitPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
    wgpuPipelineLayoutRelease(pipelineLayout);

    // Bind group
    WGPUBindGroupEntry bgEntries[2] = {};
    bgEntries[0].binding = 0;
    bgEntries[0].textureView = resolveTextureView_;
    bgEntries[1].binding = 1;
    bgEntries[1].sampler = sampler_;

    WGPUBindGroupDescriptor bgDesc = {};
    bgDesc.layout = blitBindGroupLayout_;
    bgDesc.entryCount = 2;
    bgDesc.entries = bgEntries;
    blitBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
}

void StbVoxelDemo::createBuffers() {
    WGPUDevice device = ctx_.device();

    // Vertex buffer (stb_voxel_render outputs quads as 4 vertices each)
    // Each quad: 4 vertices × 8 bytes = 32 bytes
    // We need to convert quads to triangles (6 vertices per quad)
    // So we'll expand the buffer: quadCount_ * 6 * 8 bytes
    std::vector<uint8_t> triangleBuffer;
    triangleBuffer.reserve(quadCount_ * 6 * 8);

    // Convert quads to triangles
    for (uint32_t q = 0; q < quadCount_; ++q) {
        const uint8_t* quad = meshBuffer_.data() + q * 32;
        // Vertices: 0, 1, 2, 3 (each 8 bytes)
        // Triangle 1: 0, 1, 2
        // Triangle 2: 0, 2, 3
        const uint8_t* v0 = quad;
        const uint8_t* v1 = quad + 8;
        const uint8_t* v2 = quad + 16;
        const uint8_t* v3 = quad + 24;

        // Triangle 1
        triangleBuffer.insert(triangleBuffer.end(), v0, v0 + 8);
        triangleBuffer.insert(triangleBuffer.end(), v1, v1 + 8);
        triangleBuffer.insert(triangleBuffer.end(), v2, v2 + 8);

        // Triangle 2
        triangleBuffer.insert(triangleBuffer.end(), v0, v0 + 8);
        triangleBuffer.insert(triangleBuffer.end(), v2, v2 + 8);
        triangleBuffer.insert(triangleBuffer.end(), v3, v3 + 8);
    }

    if (!triangleBuffer.empty()) {
        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = triangleBuffer.size();
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, triangleBuffer.data(), triangleBuffer.size());
    }

    // Uniform buffer
    WGPUBufferDescriptor ubDesc = {};
    ubDesc.size = sizeof(float) * (16 + 16 + 4 + 4 + 4 + 4);  // viewProj + model + cameraPos + lightDir + ambient + sun
    ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

    // Normal table buffer
    std::vector<float> normalData(32 * 4);
    for (int i = 0; i < 32; ++i) {
        normalData[i * 4 + 0] = NORMALS[i][0];
        normalData[i * 4 + 1] = NORMALS[i][1];
        normalData[i * 4 + 2] = NORMALS[i][2];
        normalData[i * 4 + 3] = 0.0f;  // Padding
    }

    WGPUBufferDescriptor nbDesc = {};
    nbDesc.size = normalData.size() * sizeof(float);
    nbDesc.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
    normalBuffer_ = wgpuDeviceCreateBuffer(device, &nbDesc);
    wgpuQueueWriteBuffer(ctx_.queue(), normalBuffer_, 0, normalData.data(), normalData.size() * sizeof(float));

    // Bind group
    WGPUBindGroupEntry bgEntries[2] = {};
    bgEntries[0].binding = 0;
    bgEntries[0].buffer = uniformBuffer_;
    bgEntries[0].size = sizeof(float) * (16 + 16 + 4 + 4 + 4 + 4);

    bgEntries[1].binding = 1;
    bgEntries[1].buffer = normalBuffer_;
    bgEntries[1].size = normalData.size() * sizeof(float);

    WGPUBindGroupDescriptor bgDesc = {};
    bgDesc.layout = bindGroupLayout_;
    bgDesc.entryCount = 2;
    bgDesc.entries = bgEntries;
    bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

    updateUniforms();
}

void StbVoxelDemo::updateUniforms() {
    // View-projection matrix
    glm::mat4 view = orbitControls_.getViewMatrix();
    float aspect = static_cast<float>(textureWidth_) / static_cast<float>(textureHeight_);
    if (aspect == 0.0f) aspect = 1.0f;
    glm::mat4 proj = glm::perspective(glm::radians(60.0f), aspect, 0.1f, 500.0f);
    glm::mat4 viewProj = proj * view;

    // Model matrix (identity - chunk at origin)
    glm::mat4 model = glm::mat4(1.0f);

    // Camera position
    glm::vec3 camPos = orbitControls_.getPosition();

    // Pack uniforms
    struct Uniforms {
        float viewProj[16];
        float model[16];
        float cameraPos[4];
        float lightDir[4];
        float ambientColor[4];
        float sunColor[4];
    } uniforms;

    memcpy(uniforms.viewProj, glm::value_ptr(viewProj), 64);
    memcpy(uniforms.model, glm::value_ptr(model), 64);
    uniforms.cameraPos[0] = camPos.x;
    uniforms.cameraPos[1] = camPos.y;
    uniforms.cameraPos[2] = camPos.z;
    uniforms.cameraPos[3] = 0.0f;
    uniforms.lightDir[0] = lightDir_.x;
    uniforms.lightDir[1] = lightDir_.y;
    uniforms.lightDir[2] = lightDir_.z;
    uniforms.lightDir[3] = 0.0f;
    uniforms.ambientColor[0] = ambientColor_.x;
    uniforms.ambientColor[1] = ambientColor_.y;
    uniforms.ambientColor[2] = ambientColor_.z;
    uniforms.ambientColor[3] = 1.0f;
    uniforms.sunColor[0] = sunColor_.x;
    uniforms.sunColor[1] = sunColor_.y;
    uniforms.sunColor[2] = sunColor_.z;
    uniforms.sunColor[3] = 1.0f;

    wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(uniforms));
}

void StbVoxelDemo::renderOffscreen() {
    if (quadCount_ == 0) return;

    WGPURenderPassColorAttachment colorAttachment = {};
    colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    colorAttachment.loadOp = WGPULoadOp_Clear;
    colorAttachment.clearValue = {0.5f, 0.65f, 0.9f, 1.0f};  // Sky blue

    if (sampleCount_ > 1) {
        colorAttachment.view = msaaTextureView_;
        colorAttachment.resolveTarget = resolveTextureView_;
        colorAttachment.storeOp = WGPUStoreOp_Discard;
    } else {
        colorAttachment.view = resolveTextureView_;
        colorAttachment.storeOp = WGPUStoreOp_Store;
    }

    WGPURenderPassDepthStencilAttachment depthAttachment = {};
    depthAttachment.view = depthTextureView_;
    depthAttachment.depthLoadOp = WGPULoadOp_Clear;
    depthAttachment.depthStoreOp = WGPUStoreOp_Discard;
    depthAttachment.depthClearValue = 1.0f;

    WGPURenderPassDescriptor renderPassDesc = {};
    renderPassDesc.colorAttachmentCount = 1;
    renderPassDesc.colorAttachments = &colorAttachment;
    renderPassDesc.depthStencilAttachment = &depthAttachment;

    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &renderPassDesc);

    wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);
    wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, quadCount_ * 6 * 8);
    wgpuRenderPassEncoderDraw(pass, quadCount_ * 6, 1, 0, 0);

    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);

    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuCommandEncoderRelease(encoder);

    wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
    wgpuCommandBufferRelease(cmd);
}

void StbVoxelDemo::releaseOffscreenResources() {
    if (depthTextureView_) { wgpuTextureViewRelease(depthTextureView_); depthTextureView_ = nullptr; }
    if (depthTexture_) { wgpuTextureRelease(depthTexture_); depthTexture_ = nullptr; }
    if (resolveTextureView_) { wgpuTextureViewRelease(resolveTextureView_); resolveTextureView_ = nullptr; }
    if (resolveTexture_) { wgpuTextureRelease(resolveTexture_); resolveTexture_ = nullptr; }
    if (msaaTextureView_) { wgpuTextureViewRelease(msaaTextureView_); msaaTextureView_ = nullptr; }
    if (msaaTexture_) { wgpuTextureRelease(msaaTexture_); msaaTexture_ = nullptr; }
    if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
}

void StbVoxelDemo::releaseBlitResources() {
    if (blitBindGroup_) { wgpuBindGroupRelease(blitBindGroup_); blitBindGroup_ = nullptr; }
    if (blitBindGroupLayout_) { wgpuBindGroupLayoutRelease(blitBindGroupLayout_); blitBindGroupLayout_ = nullptr; }
    if (blitPipeline_) { wgpuRenderPipelineRelease(blitPipeline_); blitPipeline_ = nullptr; }
    if (blitShader_) { wgpuShaderModuleRelease(blitShader_); blitShader_ = nullptr; }
}

void StbVoxelDemo::recreateForMSAA() {
    releaseBlitResources();
    releaseOffscreenResources();
    if (pipeline_) { wgpuRenderPipelineRelease(pipeline_); pipeline_ = nullptr; }

    createOffscreenResources();
    createPipeline();
    createBlitPipeline();
}

void StbVoxelDemo::onUpdate(float /*deltaTime*/) {
    // Check for resize or MSAA change
    uint32_t w = static_cast<uint32_t>(window_->pixelWidth());
    uint32_t h = static_cast<uint32_t>(window_->pixelHeight());
    if (pendingSampleCount_ != sampleCount_ || w != textureWidth_ || h != textureHeight_) {
        sampleCount_ = pendingSampleCount_;
        recreateForMSAA();
    }

    // Handle terrain regeneration
    if (regenerateTerrain_) {
        regenerateTerrain_ = false;
        generateTerrain();
        buildMesh();

        // Recreate vertex buffer
        if (vertexBuffer_) {
            wgpuBufferRelease(vertexBuffer_);
            vertexBuffer_ = nullptr;
        }
        if (bindGroup_) {
            wgpuBindGroupRelease(bindGroup_);
            bindGroup_ = nullptr;
        }
        createBuffers();
    }

    updateUniforms();
    renderOffscreen();
}

void StbVoxelDemo::onRender(WGPURenderPassEncoder encoder) {
    // Blit offscreen texture to screen
    wgpuRenderPassEncoderSetPipeline(encoder, blitPipeline_);
    wgpuRenderPassEncoderSetBindGroup(encoder, 0, blitBindGroup_, 0, nullptr);
    wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
}

void StbVoxelDemo::onResize(int width, int height) {
    width_ = width;
    height_ = height;
}

bool StbVoxelDemo::onEvent(const mgfx::Event& event) {
    if (event.type == mgfx::Event::Type::KeyDown) {
        if (event.key.keycode == SDLK_ESCAPE) {
            shouldClose_ = true;
            return true;
        }
    }
    return orbitControls_.onEvent(event);
}

void StbVoxelDemo::onImGui() {
#ifdef MGFX_HAS_IMGUI
    ImGui::Begin("Voxel Settings");

    // MSAA
    const char* msaaOptions[] = { "1x (Off)", "4x" };
    int msaaIndex = (pendingSampleCount_ == 4) ? 1 : 0;
    if (ImGui::Combo("MSAA", &msaaIndex, msaaOptions, 2)) {
        pendingSampleCount_ = (msaaIndex == 1) ? 4 : 1;
    }

    // Stats
    ImGui::Separator();
    ImGui::Text("Quads: %u", quadCount_);
    ImGui::Text("Triangles: %u", quadCount_ * 2);
    ImGui::Text("Vertices: %u", quadCount_ * 6);

    // Terrain generation
    ImGui::Separator();
    ImGui::Text("Terrain Generation");
    ImGui::SliderFloat("Scale", &terrainScale_, 0.01f, 0.1f);
    ImGui::SliderFloat("Height", &terrainHeight_, 5.0f, 50.0f);
    ImGui::InputInt("Seed", &terrainSeed_);
    if (ImGui::Button("Regenerate Terrain")) {
        regenerateTerrain_ = true;
    }

    // Lighting
    ImGui::Separator();
    ImGui::Text("Lighting");
    ImGui::SliderFloat3("Light Direction", &lightDir_.x, -1.0f, 1.0f);
    lightDir_ = glm::normalize(lightDir_);
    ImGui::ColorEdit3("Ambient", &ambientColor_.x);
    ImGui::ColorEdit3("Sun", &sunColor_.x);

    // Camera
    ImGui::Separator();
    ImGui::Text("Camera");
    glm::vec3 pos = orbitControls_.getPosition();
    ImGui::Text("Position: (%.1f, %.1f, %.1f)", pos.x, pos.y, pos.z);
    ImGui::Text("Distance: %.1f", orbitControls_.distance());

    ImGui::End();
#endif
}
