#pragma once

#include <webgpu/webgpu.h>
#include <cstdint>
#include <vector>

// Procedural Minecraft-style block texture atlas
// Generates 16x16 textures at runtime for use with stb_voxel_render

namespace BlockTextures {

// Texture IDs (indices into the texture array)
enum TextureID : uint8_t {
    TEX_GRASS_TOP = 0,
    TEX_GRASS_SIDE,
    TEX_DIRT,
    TEX_STONE,
    TEX_SAND,
    TEX_WATER,
    TEX_WOOD_SIDE,
    TEX_WOOD_TOP,
    TEX_LEAVES,
    TEX_SNOW,
    TEX_BEDROCK,
    TEX_COBBLESTONE,
    TEX_BRICK,
    TEX_PLANKS,
    TEX_GRAVEL,
    TEX_GLASS,
    TEX_COUNT
};

// Texture atlas constants
constexpr int TEXTURE_SIZE = 16;
constexpr int TEXTURE_COUNT = TEX_COUNT;

// RGB color structure
struct RGB {
    uint8_t r, g, b;
};

// Generate all textures and return as a flat RGBA buffer
// Layout: TEXTURE_COUNT layers of TEXTURE_SIZE x TEXTURE_SIZE pixels
std::vector<uint8_t> generateAllTextures();

// Create WebGPU 2D texture array from generated textures
WGPUTexture createTextureArray(WGPUDevice device, WGPUQueue queue);

// Create sampler for the texture array
WGPUSampler createSampler(WGPUDevice device);

// Map an RGB color to the closest matching texture ID
TextureID colorToTextureID(uint8_t r, uint8_t g, uint8_t b);

// Get the base color for a texture ID (for solid color fallback)
RGB getTextureColor(TextureID id);

} // namespace BlockTextures
