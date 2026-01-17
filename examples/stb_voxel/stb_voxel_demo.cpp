#define STB_VOXEL_RENDER_IMPLEMENTATION
#define STBVOX_CONFIG_MODE 20  // Untextured, 32-byte quads with face attributes

#define OGT_VOX_IMPLEMENTATION
#include "ogt_vox.h"

#include "stb_voxel_demo.h"
#include "stb_voxel_render.h"
#include "wgpu_utils.h"
#include "mgfx_dialogs.h"
#include <SDL3/SDL_keycode.h>
#include <imgui.h>
#include <cmath>
#include <algorithm>
#include <fstream>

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
    orbitControls_.setDistanceLimits(2.0f, 300.0f);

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
    releaseTexturedResources();
    if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
    if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
    if (normalBuffer_) wgpuBufferRelease(normalBuffer_);
    if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
    if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
    if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
    if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
}

void StbVoxelDemo::releaseTexturedResources() {
    if (texturedBindGroup_) { wgpuBindGroupRelease(texturedBindGroup_); texturedBindGroup_ = nullptr; }
    if (texturedBindGroupLayout_) { wgpuBindGroupLayoutRelease(texturedBindGroupLayout_); texturedBindGroupLayout_ = nullptr; }
    if (texturedVertexBuffer_) { wgpuBufferRelease(texturedVertexBuffer_); texturedVertexBuffer_ = nullptr; }
    if (texturedPipeline_) { wgpuRenderPipelineRelease(texturedPipeline_); texturedPipeline_ = nullptr; }
    if (texturedShaderModule_) { wgpuShaderModuleRelease(texturedShaderModule_); texturedShaderModule_ = nullptr; }
    if (blockTextureView_) { wgpuTextureViewRelease(blockTextureView_); blockTextureView_ = nullptr; }
    if (blockTextureArray_) { wgpuTextureRelease(blockTextureArray_); blockTextureArray_ = nullptr; }
    if (blockSampler_) { wgpuSamplerRelease(blockSampler_); blockSampler_ = nullptr; }
}

void StbVoxelDemo::setRenderMode(RenderMode mode) {
    if (mode == renderMode_) return;
    renderMode_ = mode;

    // Recreate appropriate resources
    if (mode == RenderMode::VoxTextured && loadedModel_.voxelCount > 0) {
        if (!texturedPipeline_) {
            createTextureResources();
            createTexturedPipeline();
        }
        if (texturedQuadCount_ == 0) {
            buildMeshFromVox();
            createTexturedBuffers();
        }
    }
}

bool StbVoxelDemo::loadVoxFile(const std::string& path) {
    // Read file into memory
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        printf("Failed to open .vox file: %s\n", path.c_str());
        return false;
    }

    auto size = file.tellg();
    file.seekg(0, std::ios::beg);

    std::vector<uint8_t> buffer(size);
    if (!file.read(reinterpret_cast<char*>(buffer.data()), size)) {
        printf("Failed to read .vox file: %s\n", path.c_str());
        return false;
    }

    // Parse with ogt_vox
    const ogt_vox_scene* scene = ogt_vox_read_scene(buffer.data(), static_cast<uint32_t>(buffer.size()));
    if (!scene) {
        printf("Failed to parse .vox file: %s\n", path.c_str());
        return false;
    }

    // Get the first model (or merge all models later)
    if (scene->num_models == 0) {
        printf("No models in .vox file: %s\n", path.c_str());
        ogt_vox_destroy_scene(scene);
        return false;
    }

    const ogt_vox_model* model = scene->models[0];

    // Store model data
    loadedModel_.sizeX = model->size_x;
    loadedModel_.sizeY = model->size_y;
    loadedModel_.sizeZ = model->size_z;
    loadedModel_.voxelCount = 0;

    size_t totalVoxels = model->size_x * model->size_y * model->size_z;
    loadedModel_.voxelData.resize(totalVoxels);
    loadedModel_.textureIds.resize(totalVoxels);

    // Convert voxel data and map colors to textures
    for (size_t i = 0; i < totalVoxels; ++i) {
        uint8_t colorIdx = model->voxel_data[i];
        loadedModel_.voxelData[i] = colorIdx;

        if (colorIdx != 0) {
            loadedModel_.voxelCount++;
            // Map palette color to texture ID
            const ogt_vox_rgba& color = scene->palette.color[colorIdx];
            loadedModel_.textureIds[i] = static_cast<uint8_t>(
                BlockTextures::colorToTextureID(color.r, color.g, color.b));
        } else {
            loadedModel_.textureIds[i] = 0;
        }
    }

    // Extract filename for display
    size_t lastSlash = path.find_last_of("/\\");
    loadedModel_.filename = (lastSlash != std::string::npos) ? path.substr(lastSlash + 1) : path;

    printf("Loaded .vox file: %s (%ux%ux%u, %u voxels)\n",
           loadedModel_.filename.c_str(),
           loadedModel_.sizeX, loadedModel_.sizeY, loadedModel_.sizeZ,
           loadedModel_.voxelCount);

    ogt_vox_destroy_scene(scene);

    // Update camera for loaded model
    glm::vec3 center(loadedModel_.sizeX / 2.0f, loadedModel_.sizeZ / 2.0f, loadedModel_.sizeY / 2.0f);
    orbitControls_.setTarget(center);
    float maxDim = std::max({loadedModel_.sizeX, loadedModel_.sizeY, loadedModel_.sizeZ});
    orbitControls_.setDistance(maxDim * 1.5f);

    // Create resources if needed
    if (!blockTextureArray_) {
        createTextureResources();
    }
    if (!texturedPipeline_) {
        createTexturedPipeline();
    }

    // Build mesh
    buildMeshFromVox();
    createTexturedBuffers();

    // Switch to textured mode
    renderMode_ = RenderMode::VoxTextured;

    return true;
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

    // Create blocktype array (1 = solid, 0 = air)
    // This is required even when using explicit geometry
    std::vector<uint8_t> blocktype(CHUNK_SIZE_X * CHUNK_SIZE_Y * CHUNK_SIZE_Z, 0);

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
                    blocktype[idx] = 1;  // Mark as solid
                    geometry[idx] = STBVOX_GEOM_solid;
                    const BlockColor& col = BLOCK_COLORS[static_cast<int>(bt)];
                    rgb[idx].r = col.r;
                    rgb[idx].g = col.g;
                    rgb[idx].b = col.b;
                }
            }
        }
    }

    input->blocktype = blocktype.data();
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

void StbVoxelDemo::buildMeshFromVox() {
    if (loadedModel_.voxelCount == 0) return;

    stbvox_mesh_maker mm;
    stbvox_init_mesh_maker(&mm);

    stbvox_input_description* input = stbvox_get_input_description(&mm);

    uint32_t sizeX = loadedModel_.sizeX;
    uint32_t sizeY = loadedModel_.sizeY;
    uint32_t sizeZ = loadedModel_.sizeZ;
    size_t totalVoxels = sizeX * sizeY * sizeZ;

    // Create arrays for stb_voxel_render
    std::vector<uint8_t> blocktype(totalVoxels, 0);
    std::vector<uint8_t> geometry(totalVoxels, 0);
    std::vector<stbvox_rgb> rgb(totalVoxels);

    // For textured rendering, we use the original palette colors
    // but also track texture IDs for the shader
    for (size_t i = 0; i < totalVoxels; ++i) {
        if (loadedModel_.voxelData[i] != 0) {
            blocktype[i] = 1;
            geometry[i] = STBVOX_GEOM_solid;
            // Use texture ID as color hint (shader will use this for texture selection)
            BlockTextures::RGB col = BlockTextures::getTextureColor(
                static_cast<BlockTextures::TextureID>(loadedModel_.textureIds[i]));
            rgb[i].r = col.r;
            rgb[i].g = col.g;
            rgb[i].b = col.b;
        }
    }

    input->blocktype = blocktype.data();
    input->geometry = geometry.data();
    input->rgb = rgb.data();
    input->lighting = nullptr;

    stbvox_set_input_stride(&mm, sizeX, sizeX * sizeY);

    // Set range (with border for neighbors)
    int x0 = std::min(1u, sizeX - 1);
    int y0 = std::min(1u, sizeY - 1);
    int z0 = std::min(1u, sizeZ - 1);
    int x1 = std::max(1u, sizeX - 1);
    int y1 = std::max(1u, sizeY - 1);
    int z1 = std::max(1u, sizeZ - 1);
    stbvox_set_input_range(&mm, x0, y0, z0, x1, y1, z1);

    // Allocate output buffer
    size_t maxQuads = sizeX * sizeY * sizeZ * 3;
    texturedMeshBuffer_.resize(maxQuads * 32);

    stbvox_set_buffer(&mm, 0, 0, texturedMeshBuffer_.data(), texturedMeshBuffer_.size());

    // Generate mesh
    stbvox_make_mesh(&mm);

    texturedQuadCount_ = static_cast<uint32_t>(stbvox_get_quad_count(&mm, 0));
    texturedMeshBuffer_.resize(texturedQuadCount_ * 32);

    printf("Generated %u quads from .vox model (%zu bytes)\n", texturedQuadCount_, texturedMeshBuffer_.size());
}

void StbVoxelDemo::createTextureResources() {
    WGPUDevice device = ctx_.device();
    WGPUQueue queue = ctx_.queue();

    // Create the block texture array
    blockTextureArray_ = BlockTextures::createTextureArray(device, queue);

    // Create texture view
    WGPUTextureViewDescriptor viewDesc = {};
    viewDesc.format = WGPUTextureFormat_RGBA8Unorm;
    viewDesc.dimension = WGPUTextureViewDimension_2DArray;
    viewDesc.baseMipLevel = 0;
    viewDesc.mipLevelCount = 1;
    viewDesc.baseArrayLayer = 0;
    viewDesc.arrayLayerCount = BlockTextures::TEXTURE_COUNT;
    blockTextureView_ = wgpuTextureCreateView(blockTextureArray_, &viewDesc);

    // Create sampler
    blockSampler_ = BlockTextures::createSampler(device);

    printf("Created block texture array (%d textures, %dx%d)\n",
           BlockTextures::TEXTURE_COUNT, BlockTextures::TEXTURE_SIZE, BlockTextures::TEXTURE_SIZE);
}

void StbVoxelDemo::createTexturedPipeline() {
    WGPUDevice device = ctx_.device();

    // WGSL shader for textured voxel rendering
    // Uses the same vertex format but adds texture sampling
    const char* texturedShaderSource = R"(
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
@group(0) @binding(2) var blockTextures: texture_2d_array<f32>;
@group(0) @binding(3) var blockSampler: sampler;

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
    @location(4) texCoord: vec2f,
    @location(5) @interpolate(flat) textureIdx: u32,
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

    // Calculate texture coordinates based on face normal (texgen projection)
    var texCoord: vec2f;
    let absNormal = abs(normal);
    if (absNormal.z > 0.5) {
        // Top/bottom face - use XY
        texCoord = fract(vec2f(x, y));
    } else if (absNormal.x > 0.5) {
        // East/west face - use YZ
        texCoord = fract(vec2f(y, z));
    } else {
        // North/south face - use XZ
        texCoord = fract(vec2f(x, z));
    }

    // Map color to texture index (approximate by luminance/hue)
    // This is a simple mapping - grass-green -> grass texture, etc.
    var texIdx: u32 = 3u;  // Default to stone
    let brightness = r * 0.3 + g * 0.59 + b * 0.11;

    // Color-based texture selection
    if (g > r + 0.1 && g > b + 0.1) {
        // Green tones -> grass or leaves
        if (brightness > 0.5) {
            texIdx = 0u;  // Grass top
        } else {
            texIdx = 8u;  // Leaves
        }
    } else if (r > g && r > b) {
        // Red/brown tones -> dirt, wood, brick
        if (brightness > 0.6) {
            texIdx = 4u;  // Sand
        } else if (brightness > 0.4) {
            texIdx = 6u;  // Wood
        } else {
            texIdx = 2u;  // Dirt
        }
    } else if (b > r && b > g) {
        // Blue tones -> water
        texIdx = 5u;  // Water
    } else if (brightness > 0.9) {
        // Very bright -> snow
        texIdx = 9u;  // Snow
    } else if (brightness < 0.3) {
        // Very dark -> bedrock
        texIdx = 10u;  // Bedrock
    } else {
        // Gray tones -> stone or cobblestone
        texIdx = 3u;  // Stone
    }

    output.position = uniforms.viewProj * vec4f(worldPos, 1.0);
    output.worldPos = worldPos;
    output.normal = normal;
    output.color = vec3f(r, g, b);
    output.ao = ao;
    output.texCoord = texCoord;
    output.textureIdx = texIdx;

    return output;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Sample texture
    let texColor = textureSample(blockTextures, blockSampler, in.texCoord, in.textureIdx);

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

    // Mix texture color with vertex color for variety
    let baseColor = mix(texColor.rgb, in.color, 0.3);

    // Final color
    let lit = baseColor * (ambient + diffuse);

    // Simple fog based on distance
    let dist = length(in.worldPos - uniforms.cameraPos.xyz);
    let fogFactor = clamp(1.0 - exp(-dist * 0.008), 0.0, 1.0);
    let fogColor = vec3f(0.7, 0.8, 0.95);
    let finalColor = mix(lit, fogColor, fogFactor);

    return vec4f(finalColor, texColor.a);
}
)";

    WGPUShaderSourceWGSL wgslSource = {};
    wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgslSource.code = toStringView(texturedShaderSource);

    WGPUShaderModuleDescriptor shaderDesc = {};
    shaderDesc.nextInChain = &wgslSource.chain;
    shaderDesc.label = toStringView("Textured Voxel Shader");
    texturedShaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

    // Bind group layout with textures
    WGPUBindGroupLayoutEntry bglEntries[4] = {};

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

    // Texture array
    bglEntries[2].binding = 2;
    bglEntries[2].visibility = WGPUShaderStage_Fragment;
    bglEntries[2].texture.sampleType = WGPUTextureSampleType_Float;
    bglEntries[2].texture.viewDimension = WGPUTextureViewDimension_2DArray;

    // Sampler
    bglEntries[3].binding = 3;
    bglEntries[3].visibility = WGPUShaderStage_Fragment;
    bglEntries[3].sampler.type = WGPUSamplerBindingType_Filtering;

    WGPUBindGroupLayoutDescriptor bglDesc = {};
    bglDesc.entryCount = 4;
    bglDesc.entries = bglEntries;
    texturedBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

    // Pipeline layout
    WGPUPipelineLayoutDescriptor plDesc = {};
    plDesc.bindGroupLayoutCount = 1;
    plDesc.bindGroupLayouts = &texturedBindGroupLayout_;
    WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

    // Vertex attributes (same as solid color pipeline)
    WGPUVertexAttribute attrs[2] = {};
    attrs[0].format = WGPUVertexFormat_Uint32;
    attrs[0].offset = 0;
    attrs[0].shaderLocation = 0;

    attrs[1].format = WGPUVertexFormat_Uint32;
    attrs[1].offset = 4;
    attrs[1].shaderLocation = 1;

    WGPUVertexBufferLayout vertexLayout = {};
    vertexLayout.arrayStride = 8;
    vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
    vertexLayout.attributeCount = 2;
    vertexLayout.attributes = attrs;

    WGPUColorTargetState colorTarget = {};
    colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
    colorTarget.writeMask = WGPUColorWriteMask_All;

    // Enable alpha blending for transparency
    WGPUBlendState blendState = {};
    blendState.color.srcFactor = WGPUBlendFactor_SrcAlpha;
    blendState.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    blendState.color.operation = WGPUBlendOperation_Add;
    blendState.alpha.srcFactor = WGPUBlendFactor_One;
    blendState.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    blendState.alpha.operation = WGPUBlendOperation_Add;
    colorTarget.blend = &blendState;

    WGPUFragmentState fragmentState = {};
    fragmentState.module = texturedShaderModule_;
    fragmentState.entryPoint = toStringView("fs_main");
    fragmentState.targetCount = 1;
    fragmentState.targets = &colorTarget;

    WGPUDepthStencilState depthStencil = {};
    depthStencil.format = WGPUTextureFormat_Depth24Plus;
    depthStencil.depthWriteEnabled = WGPUOptionalBool_True;
    depthStencil.depthCompare = WGPUCompareFunction_Less;

    WGPURenderPipelineDescriptor pipelineDesc = {};
    pipelineDesc.label = toStringView("Textured Voxel Pipeline");
    pipelineDesc.layout = pipelineLayout;
    pipelineDesc.vertex.module = texturedShaderModule_;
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

    texturedPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
    wgpuPipelineLayoutRelease(pipelineLayout);
}

void StbVoxelDemo::createTexturedBuffers() {
    WGPUDevice device = ctx_.device();

    // Convert quads to triangles
    std::vector<uint8_t> triangleBuffer;
    triangleBuffer.reserve(texturedQuadCount_ * 6 * 8);

    for (uint32_t q = 0; q < texturedQuadCount_; ++q) {
        const uint8_t* quad = texturedMeshBuffer_.data() + q * 32;
        const uint8_t* v0 = quad;
        const uint8_t* v1 = quad + 8;
        const uint8_t* v2 = quad + 16;
        const uint8_t* v3 = quad + 24;

        triangleBuffer.insert(triangleBuffer.end(), v0, v0 + 8);
        triangleBuffer.insert(triangleBuffer.end(), v1, v1 + 8);
        triangleBuffer.insert(triangleBuffer.end(), v2, v2 + 8);

        triangleBuffer.insert(triangleBuffer.end(), v0, v0 + 8);
        triangleBuffer.insert(triangleBuffer.end(), v2, v2 + 8);
        triangleBuffer.insert(triangleBuffer.end(), v3, v3 + 8);
    }

    // Release old buffer
    if (texturedVertexBuffer_) {
        wgpuBufferRelease(texturedVertexBuffer_);
        texturedVertexBuffer_ = nullptr;
    }

    if (!triangleBuffer.empty()) {
        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = triangleBuffer.size();
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        texturedVertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), texturedVertexBuffer_, 0, triangleBuffer.data(), triangleBuffer.size());
    }

    // Release old bind group
    if (texturedBindGroup_) {
        wgpuBindGroupRelease(texturedBindGroup_);
        texturedBindGroup_ = nullptr;
    }

    // Create bind group
    WGPUBindGroupEntry bgEntries[4] = {};
    bgEntries[0].binding = 0;
    bgEntries[0].buffer = uniformBuffer_;
    bgEntries[0].size = sizeof(float) * (16 + 16 + 4 + 4 + 4 + 4);

    bgEntries[1].binding = 1;
    bgEntries[1].buffer = normalBuffer_;
    bgEntries[1].size = sizeof(float) * 4 * 32;

    bgEntries[2].binding = 2;
    bgEntries[2].textureView = blockTextureView_;

    bgEntries[3].binding = 3;
    bgEntries[3].sampler = blockSampler_;

    WGPUBindGroupDescriptor bgDesc = {};
    bgDesc.layout = texturedBindGroupLayout_;
    bgDesc.entryCount = 4;
    bgDesc.entries = bgEntries;
    texturedBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
}

void StbVoxelDemo::renderTexturedOffscreen() {
    if (texturedQuadCount_ == 0) return;

    WGPURenderPassColorAttachment colorAttachment = {};
    colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    colorAttachment.loadOp = WGPULoadOp_Clear;
    colorAttachment.clearValue = {0.5f, 0.65f, 0.9f, 1.0f};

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

    wgpuRenderPassEncoderSetPipeline(pass, texturedPipeline_);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, texturedBindGroup_, 0, nullptr);
    wgpuRenderPassEncoderSetVertexBuffer(pass, 0, texturedVertexBuffer_, 0, texturedQuadCount_ * 6 * 8);
    wgpuRenderPassEncoderDraw(pass, texturedQuadCount_ * 6, 1, 0, 0);

    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);

    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuCommandEncoderRelease(encoder);

    wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
    wgpuCommandBufferRelease(cmd);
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

    // Render based on mode
    if (renderMode_ == RenderMode::VoxTextured && texturedQuadCount_ > 0) {
        renderTexturedOffscreen();
    } else {
        renderOffscreen();
    }
}

void StbVoxelDemo::onRender(WGPURenderPassEncoder encoder) {
    // Blit offscreen texture to screen
    wgpuRenderPassEncoderSetPipeline(encoder, blitPipeline_);
    wgpuRenderPassEncoderSetBindGroup(encoder, 0, blitBindGroup_, 0, nullptr);
    wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
}

bool StbVoxelDemo::onEvent(const mgfx::Event& event) {
    return orbitControls_.onEvent(event);
}

void StbVoxelDemo::onImGui() {
#ifdef MGFX_HAS_IMGUI
    ImGui::Begin("Voxel Settings");

    // Render Mode
    ImGui::Text("Render Mode");
    int modeIdx = (renderMode_ == RenderMode::VoxTextured) ? 1 : 0;
    if (ImGui::RadioButton("Procedural Terrain", &modeIdx, 0)) {
        setRenderMode(RenderMode::ProceduralColored);
        // Reset camera for terrain
        orbitControls_.setTarget(glm::vec3(CHUNK_SIZE_X / 2.0f, CHUNK_SIZE_Z / 4.0f, CHUNK_SIZE_Y / 2.0f));
        orbitControls_.setDistance(80.0f);
    }
    ImGui::SameLine();
    bool hasModel = loadedModel_.voxelCount > 0;
    if (!hasModel) ImGui::BeginDisabled();
    if (ImGui::RadioButton("Loaded Model", &modeIdx, 1)) {
        setRenderMode(RenderMode::VoxTextured);
        // Reset camera for model
        glm::vec3 center(loadedModel_.sizeX / 2.0f, loadedModel_.sizeZ / 2.0f, loadedModel_.sizeY / 2.0f);
        orbitControls_.setTarget(center);
        float maxDim = std::max({loadedModel_.sizeX, loadedModel_.sizeY, loadedModel_.sizeZ});
        orbitControls_.setDistance(maxDim * 1.5f);
    }
    if (!hasModel) ImGui::EndDisabled();

    // Load .vox File
    ImGui::Separator();
    if (ImGui::Button("Load .vox File...")) {
        mgfx::dialogs::DialogContext dialogs(nullptr);
        auto result = dialogs.promptForFile(
            mgfx::dialogs::FileDialogMode::Open,
            "vox"
        );
        if (result) {
            loadVoxFile(result->string());
        }
    }
    if (hasModel) {
        ImGui::Text("File: %s", loadedModel_.filename.c_str());
        ImGui::Text("Size: %u x %u x %u", loadedModel_.sizeX, loadedModel_.sizeY, loadedModel_.sizeZ);
        ImGui::Text("Voxels: %u", loadedModel_.voxelCount);
    }

    // MSAA
    ImGui::Separator();
    const char* msaaOptions[] = { "1x (Off)", "4x" };
    int msaaIndex = (pendingSampleCount_ == 4) ? 1 : 0;
    if (ImGui::Combo("MSAA", &msaaIndex, msaaOptions, 2)) {
        pendingSampleCount_ = (msaaIndex == 1) ? 4 : 1;
    }

    // Stats
    ImGui::Separator();
    uint32_t displayQuadCount = (renderMode_ == RenderMode::VoxTextured) ? texturedQuadCount_ : quadCount_;
    ImGui::Text("Quads: %u", displayQuadCount);
    ImGui::Text("Triangles: %u", displayQuadCount * 2);
    ImGui::Text("Vertices: %u", displayQuadCount * 6);

    // Terrain generation (only for procedural mode)
    if (renderMode_ == RenderMode::ProceduralColored) {
        ImGui::Separator();
        ImGui::Text("Terrain Generation");
        ImGui::SliderFloat("Scale", &terrainScale_, 0.01f, 0.1f);
        ImGui::SliderFloat("Height", &terrainHeight_, 5.0f, 50.0f);
        ImGui::InputInt("Seed", &terrainSeed_);
        if (ImGui::Button("Regenerate Terrain")) {
            regenerateTerrain_ = true;
        }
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
