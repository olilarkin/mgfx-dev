#pragma once

#include "mgfx.h"
#include "orbit_controls.h"
#include <webgpu/webgpu.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vector>
#include <cstdint>

// Forward declaration
struct stbvox_mesh_maker;

// Minecraft-like voxel demo using stb_voxel_render
class StbVoxelDemo {
public:
    explicit StbVoxelDemo(mgfx::Context& ctx);
    ~StbVoxelDemo();

    StbVoxelDemo(const StbVoxelDemo&) = delete;
    StbVoxelDemo& operator=(const StbVoxelDemo&) = delete;

    void onUpdate(float deltaTime);
    void onRender(WGPURenderPassEncoder encoder);
    void onResize(int width, int height);
    bool onEvent(const mgfx::Event& event);
    void onImGui();
    bool shouldClose() const { return shouldClose_; }

private:
    // Constants
    static constexpr int CHUNK_SIZE_X = 64;
    static constexpr int CHUNK_SIZE_Y = 64;
    static constexpr int CHUNK_SIZE_Z = 64;

    // Block types
    enum class BlockType : uint8_t {
        Air = 0,
        Grass,
        Dirt,
        Stone,
        Sand,
        Water,
        Wood,
        Leaves,
        Snow,
        Bedrock
    };

    // RGB color for each block type
    struct BlockColor {
        uint8_t r, g, b;
    };

    static const BlockColor BLOCK_COLORS[];

    // Terrain generation
    void generateTerrain();
    float noise2D(float x, float y);
    float fbm(float x, float y, int octaves);
    BlockType getBlockAt(int x, int y, int z);

    // Mesh generation
    void buildMesh();

    // Pipeline creation
    void createPipeline();
    void createOffscreenResources();
    void createBlitPipeline();
    void createBuffers();

    // Rendering
    void updateUniforms();
    void renderOffscreen();

    // Cleanup
    void releaseOffscreenResources();
    void releaseBlitResources();
    void recreateForMSAA();

    // Context
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    OrbitControls orbitControls_;
    bool shouldClose_ = false;

    // Voxel data
    std::vector<uint8_t> blockTypes_;
    std::vector<uint8_t> blockColors_; // RGB per block

    // Mesh data from stb_voxel_render
    std::vector<uint8_t> meshBuffer_;
    uint32_t quadCount_ = 0;

    // WebGPU resources
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBuffer normalBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    // Offscreen resources for MSAA
    WGPUTexture msaaTexture_ = nullptr;
    WGPUTextureView msaaTextureView_ = nullptr;
    WGPUTexture resolveTexture_ = nullptr;
    WGPUTextureView resolveTextureView_ = nullptr;
    WGPUTexture depthTexture_ = nullptr;
    WGPUTextureView depthTextureView_ = nullptr;
    WGPUSampler sampler_ = nullptr;

    // Blit resources
    WGPUShaderModule blitShader_ = nullptr;
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUBindGroupLayout blitBindGroupLayout_ = nullptr;
    WGPUBindGroup blitBindGroup_ = nullptr;

    // Settings
    uint32_t sampleCount_ = 4;
    uint32_t pendingSampleCount_ = 4;
    uint32_t textureWidth_ = 0;
    uint32_t textureHeight_ = 0;
    int width_ = 800;
    int height_ = 600;

    // Terrain generation parameters
    float terrainScale_ = 0.03f;
    float terrainHeight_ = 20.0f;
    int terrainSeed_ = 12345;
    bool regenerateTerrain_ = false;

    // Lighting
    glm::vec3 lightDir_ = glm::normalize(glm::vec3(0.5f, 1.0f, 0.3f));
    glm::vec3 ambientColor_ = glm::vec3(0.3f, 0.35f, 0.4f);
    glm::vec3 sunColor_ = glm::vec3(1.0f, 0.95f, 0.9f);
};
