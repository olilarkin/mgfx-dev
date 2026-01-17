#pragma once

#include "mgfx.h"
#include "orbit_controls.h"
#include "block_textures.h"
#include <webgpu/webgpu.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vector>
#include <cstdint>
#include <string>

// Forward declarations
struct stbvox_mesh_maker;
struct ogt_vox_scene;

// Minecraft-like voxel demo using stb_voxel_render
// Supports:
// - Procedural terrain with solid colors
// - MagicaVoxel .vox file loading with textures
class StbVoxelDemo {
public:
    explicit StbVoxelDemo(mgfx::Context& ctx);
    ~StbVoxelDemo();

    StbVoxelDemo(const StbVoxelDemo&) = delete;
    StbVoxelDemo& operator=(const StbVoxelDemo&) = delete;

    void onUpdate(float deltaTime);
    void onRender(WGPURenderPassEncoder encoder);
    bool onEvent(const mgfx::Event& event);
    void onImGui();

    // Load a .vox file
    bool loadVoxFile(const std::string& path);

    // Rendering modes
    enum class RenderMode {
        ProceduralColored,  // Original solid-color procedural terrain
        VoxTextured         // Loaded .vox model with textures
    };

    void setRenderMode(RenderMode mode);
    RenderMode renderMode() const { return renderMode_; }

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
    void buildMeshFromVox();

    // Pipeline creation
    void createPipeline();
    void createTexturedPipeline();
    void createOffscreenResources();
    void createBlitPipeline();
    void createBuffers();
    void createTexturedBuffers();
    void createTextureResources();

    // Rendering
    void updateUniforms();
    void renderOffscreen();
    void renderTexturedOffscreen();

    // Cleanup
    void releaseOffscreenResources();
    void releaseBlitResources();
    void releaseTexturedResources();
    void recreateForMSAA();

    // Context
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    OrbitControls orbitControls_;

    // Render mode
    RenderMode renderMode_ = RenderMode::ProceduralColored;

    // Voxel data (procedural)
    std::vector<uint8_t> blockTypes_;
    std::vector<uint8_t> blockColors_; // RGB per block

    // Loaded .vox model data
    struct VoxModel {
        uint32_t sizeX = 0, sizeY = 0, sizeZ = 0;
        std::vector<uint8_t> voxelData;    // Color indices
        std::vector<uint8_t> textureIds;   // Texture ID per voxel
        uint32_t voxelCount = 0;
        std::string filename;
    };
    VoxModel loadedModel_;

    // Mesh data from stb_voxel_render
    std::vector<uint8_t> meshBuffer_;
    uint32_t quadCount_ = 0;

    // Textured mesh data (for .vox models)
    std::vector<uint8_t> texturedMeshBuffer_;
    uint32_t texturedQuadCount_ = 0;

    // WebGPU resources (solid color pipeline)
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBuffer normalBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    // WebGPU resources (textured pipeline)
    WGPUShaderModule texturedShaderModule_ = nullptr;
    WGPURenderPipeline texturedPipeline_ = nullptr;
    WGPUBuffer texturedVertexBuffer_ = nullptr;
    WGPUBindGroupLayout texturedBindGroupLayout_ = nullptr;
    WGPUBindGroup texturedBindGroup_ = nullptr;
    WGPUTexture blockTextureArray_ = nullptr;
    WGPUTextureView blockTextureView_ = nullptr;
    WGPUSampler blockSampler_ = nullptr;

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
