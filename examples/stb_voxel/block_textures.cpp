#include "block_textures.h"
#include "wgpu_utils.h"
#include <cmath>
#include <random>
#include <algorithm>

namespace BlockTextures {

// Base colors for each texture type
static const RGB BASE_COLORS[] = {
    {95, 159, 53},    // TEX_GRASS_TOP - bright green
    {95, 80, 53},     // TEX_GRASS_SIDE - green/dirt
    {134, 96, 67},    // TEX_DIRT - brown
    {128, 128, 128},  // TEX_STONE - gray
    {237, 201, 175},  // TEX_SAND - beige
    {64, 164, 223},   // TEX_WATER - blue
    {160, 82, 45},    // TEX_WOOD_SIDE - brown bark
    {180, 140, 80},   // TEX_WOOD_TOP - light wood
    {34, 139, 34},    // TEX_LEAVES - forest green
    {255, 250, 250},  // TEX_SNOW - white
    {50, 50, 50},     // TEX_BEDROCK - dark gray
    {100, 100, 100},  // TEX_COBBLESTONE - medium gray
    {180, 80, 60},    // TEX_BRICK - red-brown
    {180, 140, 90},   // TEX_PLANKS - wood color
    {150, 140, 130},  // TEX_GRAVEL - tan gray
    {200, 220, 230},  // TEX_GLASS - light blue tint
};

RGB getTextureColor(TextureID id) {
    if (id < TEX_COUNT) {
        return BASE_COLORS[id];
    }
    return {128, 128, 128};
}

// Simple hash-based noise for texture generation
static float hash(int x, int y, int seed) {
    int n = x + y * 57 + seed * 131;
    n = (n << 13) ^ n;
    return 1.0f - static_cast<float>((n * (n * n * 15731 + 789221) + 1376312589) & 0x7fffffff) / 1073741824.0f;
}

static float noise2D(float x, float y, int seed) {
    int xi = static_cast<int>(std::floor(x));
    int yi = static_cast<int>(std::floor(y));
    float xf = x - xi;
    float yf = y - yi;

    float v00 = hash(xi, yi, seed);
    float v10 = hash(xi + 1, yi, seed);
    float v01 = hash(xi, yi + 1, seed);
    float v11 = hash(xi + 1, yi + 1, seed);

    float sx = xf * xf * (3.0f - 2.0f * xf);
    float sy = yf * yf * (3.0f - 2.0f * yf);

    float v0 = v00 + sx * (v10 - v00);
    float v1 = v01 + sx * (v11 - v01);
    return v0 + sy * (v1 - v0);
}

// Generate a single texture and write to the buffer at the given layer offset
static void generateTexture(std::vector<uint8_t>& buffer, int layer, TextureID id) {
    const int pixelsPerLayer = TEXTURE_SIZE * TEXTURE_SIZE;
    uint8_t* dst = buffer.data() + layer * pixelsPerLayer * 4;

    RGB base = BASE_COLORS[id];
    std::mt19937 rng(id * 12345);

    for (int y = 0; y < TEXTURE_SIZE; ++y) {
        for (int x = 0; x < TEXTURE_SIZE; ++x) {
            int idx = (y * TEXTURE_SIZE + x) * 4;
            uint8_t r = base.r;
            uint8_t g = base.g;
            uint8_t b = base.b;
            uint8_t a = 255;

            float fx = x / static_cast<float>(TEXTURE_SIZE);
            float fy = y / static_cast<float>(TEXTURE_SIZE);

            switch (id) {
                case TEX_GRASS_TOP: {
                    // Green with darker spots
                    float n = noise2D(x * 0.5f, y * 0.5f, 1) * 0.3f;
                    r = std::clamp(static_cast<int>(base.r * (0.85f + n)), 0, 255);
                    g = std::clamp(static_cast<int>(base.g * (0.85f + n)), 0, 255);
                    b = std::clamp(static_cast<int>(base.b * (0.85f + n)), 0, 255);
                    // Random darker spots
                    if ((rng() % 8) == 0) {
                        r = r * 3 / 4;
                        g = g * 3 / 4;
                        b = b * 3 / 4;
                    }
                    break;
                }

                case TEX_GRASS_SIDE: {
                    // Top 25% is grass, rest is dirt
                    if (y < TEXTURE_SIZE / 4) {
                        r = 95; g = 159; b = 53;
                        float n = noise2D(x * 0.5f, y * 0.5f, 2) * 0.3f;
                        r = std::clamp(static_cast<int>(r * (0.85f + n)), 0, 255);
                        g = std::clamp(static_cast<int>(g * (0.85f + n)), 0, 255);
                        b = std::clamp(static_cast<int>(b * (0.85f + n)), 0, 255);
                    } else {
                        r = 134; g = 96; b = 67;
                        float n = noise2D(x * 0.3f, y * 0.3f, 3) * 0.25f;
                        r = std::clamp(static_cast<int>(r * (0.8f + n)), 0, 255);
                        g = std::clamp(static_cast<int>(g * (0.8f + n)), 0, 255);
                        b = std::clamp(static_cast<int>(b * (0.8f + n)), 0, 255);
                    }
                    break;
                }

                case TEX_DIRT: {
                    // Brown with variation
                    float n = noise2D(x * 0.3f, y * 0.3f, 4) * 0.3f;
                    r = std::clamp(static_cast<int>(base.r * (0.75f + n)), 0, 255);
                    g = std::clamp(static_cast<int>(base.g * (0.75f + n)), 0, 255);
                    b = std::clamp(static_cast<int>(base.b * (0.75f + n)), 0, 255);
                    // Occasional lighter spots (pebbles)
                    if ((rng() % 12) == 0) {
                        r = std::min(255, r + 30);
                        g = std::min(255, g + 25);
                        b = std::min(255, b + 20);
                    }
                    break;
                }

                case TEX_STONE: {
                    // Gray with cracks and variations
                    float n1 = noise2D(x * 0.4f, y * 0.4f, 5) * 0.2f;
                    float n2 = noise2D(x * 0.8f, y * 0.8f, 6) * 0.15f;
                    float total = 0.7f + n1 + n2;
                    r = std::clamp(static_cast<int>(base.r * total), 0, 255);
                    g = std::clamp(static_cast<int>(base.g * total), 0, 255);
                    b = std::clamp(static_cast<int>(base.b * total), 0, 255);
                    // Dark crack lines
                    if (noise2D(x * 1.5f, y * 1.5f, 7) > 0.7f) {
                        r = r * 2 / 3;
                        g = g * 2 / 3;
                        b = b * 2 / 3;
                    }
                    break;
                }

                case TEX_SAND: {
                    // Beige with grain
                    float n = noise2D(x * 0.5f, y * 0.5f, 8) * 0.2f;
                    r = std::clamp(static_cast<int>(base.r * (0.85f + n)), 0, 255);
                    g = std::clamp(static_cast<int>(base.g * (0.85f + n)), 0, 255);
                    b = std::clamp(static_cast<int>(base.b * (0.85f + n)), 0, 255);
                    // Random grains
                    if ((rng() % 6) == 0) {
                        int adj = (rng() % 2) ? 15 : -15;
                        r = std::clamp(r + adj, 0, 255);
                        g = std::clamp(g + adj, 0, 255);
                        b = std::clamp(b + adj, 0, 255);
                    }
                    break;
                }

                case TEX_WATER: {
                    // Blue with wave pattern
                    float wave = std::sin(fx * 8.0f + fy * 4.0f) * 0.15f;
                    float n = noise2D(x * 0.4f, y * 0.4f, 9) * 0.1f;
                    float brightness = 0.8f + wave + n;
                    r = std::clamp(static_cast<int>(base.r * brightness), 0, 255);
                    g = std::clamp(static_cast<int>(base.g * brightness), 0, 255);
                    b = std::clamp(static_cast<int>(base.b * brightness), 0, 255);
                    a = 200; // Semi-transparent
                    break;
                }

                case TEX_WOOD_SIDE: {
                    // Vertical wood grain
                    float grain = std::sin(x * 0.8f + noise2D(x * 0.2f, y * 0.5f, 10) * 2.0f) * 0.2f;
                    float brightness = 0.85f + grain;
                    r = std::clamp(static_cast<int>(base.r * brightness), 0, 255);
                    g = std::clamp(static_cast<int>(base.g * brightness), 0, 255);
                    b = std::clamp(static_cast<int>(base.b * brightness), 0, 255);
                    break;
                }

                case TEX_WOOD_TOP: {
                    // Ring pattern from center
                    float cx = x - TEXTURE_SIZE / 2.0f;
                    float cy = y - TEXTURE_SIZE / 2.0f;
                    float dist = std::sqrt(cx * cx + cy * cy);
                    float ring = std::sin(dist * 0.8f) * 0.2f;
                    float brightness = 0.85f + ring;
                    r = std::clamp(static_cast<int>(base.r * brightness), 0, 255);
                    g = std::clamp(static_cast<int>(base.g * brightness), 0, 255);
                    b = std::clamp(static_cast<int>(base.b * brightness), 0, 255);
                    break;
                }

                case TEX_LEAVES: {
                    // Dense green with gaps
                    float n = noise2D(x * 0.6f, y * 0.6f, 11) * 0.4f;
                    r = std::clamp(static_cast<int>(base.r * (0.7f + n)), 0, 255);
                    g = std::clamp(static_cast<int>(base.g * (0.7f + n)), 0, 255);
                    b = std::clamp(static_cast<int>(base.b * (0.7f + n)), 0, 255);
                    // Random gaps (transparency)
                    if ((rng() % 8) == 0) {
                        a = 0;
                    }
                    break;
                }

                case TEX_SNOW: {
                    // White with subtle texture
                    float n = noise2D(x * 0.3f, y * 0.3f, 12) * 0.08f;
                    r = std::clamp(static_cast<int>(base.r * (0.95f + n)), 0, 255);
                    g = std::clamp(static_cast<int>(base.g * (0.95f + n)), 0, 255);
                    b = std::clamp(static_cast<int>(base.b * (0.95f + n)), 0, 255);
                    break;
                }

                case TEX_BEDROCK: {
                    // Dark chaotic pattern
                    float n1 = noise2D(x * 0.5f, y * 0.5f, 13) * 0.3f;
                    float n2 = noise2D(x * 1.0f, y * 1.0f, 14) * 0.2f;
                    float brightness = 0.6f + n1 + n2;
                    r = std::clamp(static_cast<int>(base.r * brightness), 0, 255);
                    g = std::clamp(static_cast<int>(base.g * brightness), 0, 255);
                    b = std::clamp(static_cast<int>(base.b * brightness), 0, 255);
                    break;
                }

                case TEX_COBBLESTONE: {
                    // Irregular stone pattern
                    float n = noise2D(x * 0.6f, y * 0.6f, 15);
                    // Create cell-like pattern
                    int cellX = x / 4;
                    int cellY = y / 4;
                    float cellNoise = hash(cellX, cellY, 16) * 0.3f;
                    float brightness = 0.7f + n * 0.2f + cellNoise;
                    r = std::clamp(static_cast<int>(base.r * brightness), 0, 255);
                    g = std::clamp(static_cast<int>(base.g * brightness), 0, 255);
                    b = std::clamp(static_cast<int>(base.b * brightness), 0, 255);
                    // Mortar lines
                    if ((x % 4 == 0) || (y % 4 == 0)) {
                        r = r * 3 / 4;
                        g = g * 3 / 4;
                        b = b * 3 / 4;
                    }
                    break;
                }

                case TEX_BRICK: {
                    // Regular brick pattern
                    int brickY = y / 4;
                    int offsetX = (brickY % 2) * 4;
                    int brickX = (x + offsetX) / 8;
                    bool isMortar = ((y % 4) == 0) || (((x + offsetX) % 8) == 0);
                    if (isMortar) {
                        r = 150; g = 140; b = 130; // Mortar color
                    } else {
                        float n = hash(brickX, brickY, 17) * 0.3f;
                        r = std::clamp(static_cast<int>(base.r * (0.8f + n)), 0, 255);
                        g = std::clamp(static_cast<int>(base.g * (0.8f + n)), 0, 255);
                        b = std::clamp(static_cast<int>(base.b * (0.8f + n)), 0, 255);
                    }
                    break;
                }

                case TEX_PLANKS: {
                    // Horizontal wood planks
                    int plankY = y / 4;
                    bool isGap = (y % 4 == 0);
                    float grain = noise2D(x * 0.3f, plankY * 0.5f, 18) * 0.2f;
                    float brightness = isGap ? 0.5f : (0.85f + grain);
                    r = std::clamp(static_cast<int>(base.r * brightness), 0, 255);
                    g = std::clamp(static_cast<int>(base.g * brightness), 0, 255);
                    b = std::clamp(static_cast<int>(base.b * brightness), 0, 255);
                    break;
                }

                case TEX_GRAVEL: {
                    // Mixed gray/brown pebbles
                    float n = noise2D(x * 0.8f, y * 0.8f, 19) * 0.4f;
                    r = std::clamp(static_cast<int>(base.r * (0.7f + n)), 0, 255);
                    g = std::clamp(static_cast<int>(base.g * (0.7f + n)), 0, 255);
                    b = std::clamp(static_cast<int>(base.b * (0.7f + n)), 0, 255);
                    // Random pebble colors
                    if ((rng() % 5) == 0) {
                        int shift = (rng() % 30) - 15;
                        r = std::clamp(r + shift, 0, 255);
                        g = std::clamp(g + shift, 0, 255);
                        b = std::clamp(b + shift, 0, 255);
                    }
                    break;
                }

                case TEX_GLASS: {
                    // Transparent with slight tint and edge highlight
                    bool isEdge = (x == 0 || x == TEXTURE_SIZE - 1 || y == 0 || y == TEXTURE_SIZE - 1);
                    if (isEdge) {
                        r = 180; g = 200; b = 210;
                        a = 255;
                    } else {
                        r = base.r; g = base.g; b = base.b;
                        a = 40; // Very transparent
                    }
                    break;
                }

                default:
                    break;
            }

            dst[idx + 0] = r;
            dst[idx + 1] = g;
            dst[idx + 2] = b;
            dst[idx + 3] = a;
        }
    }
}

std::vector<uint8_t> generateAllTextures() {
    std::vector<uint8_t> buffer(TEXTURE_COUNT * TEXTURE_SIZE * TEXTURE_SIZE * 4);

    for (int i = 0; i < TEXTURE_COUNT; ++i) {
        generateTexture(buffer, i, static_cast<TextureID>(i));
    }

    return buffer;
}

WGPUTexture createTextureArray(WGPUDevice device, WGPUQueue queue) {
    std::vector<uint8_t> textureData = generateAllTextures();

    WGPUTextureDescriptor texDesc = {};
    texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    texDesc.dimension = WGPUTextureDimension_2D;
    texDesc.size = {TEXTURE_SIZE, TEXTURE_SIZE, TEXTURE_COUNT};
    texDesc.format = WGPUTextureFormat_RGBA8Unorm;
    texDesc.mipLevelCount = 1;
    texDesc.sampleCount = 1;

    WGPUTexture texture = wgpuDeviceCreateTexture(device, &texDesc);

    // Upload all layers
    WGPUTexelCopyTextureInfo destination = {};
    destination.texture = texture;

    WGPUTexelCopyBufferLayout layout = {};
    layout.bytesPerRow = TEXTURE_SIZE * 4;
    layout.rowsPerImage = TEXTURE_SIZE;

    WGPUExtent3D extent = {TEXTURE_SIZE, TEXTURE_SIZE, TEXTURE_COUNT};

    wgpuQueueWriteTexture(queue, &destination, textureData.data(), textureData.size(), &layout, &extent);

    return texture;
}

WGPUSampler createSampler(WGPUDevice device) {
    WGPUSamplerDescriptor samplerDesc = {};
    samplerDesc.addressModeU = WGPUAddressMode_Repeat;
    samplerDesc.addressModeV = WGPUAddressMode_Repeat;
    samplerDesc.addressModeW = WGPUAddressMode_ClampToEdge;
    samplerDesc.magFilter = WGPUFilterMode_Nearest; // Pixelated look
    samplerDesc.minFilter = WGPUFilterMode_Nearest;
    samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    samplerDesc.maxAnisotropy = 1;

    return wgpuDeviceCreateSampler(device, &samplerDesc);
}

// Color distance in LAB-like space for better perceptual matching
static float colorDistance(RGB c1, RGB c2) {
    // Simple weighted RGB distance (approximates perceptual difference)
    float dr = static_cast<float>(c1.r) - c2.r;
    float dg = static_cast<float>(c1.g) - c2.g;
    float db = static_cast<float>(c1.b) - c2.b;
    // Weight green more (human eye is more sensitive to it)
    return dr * dr * 0.3f + dg * dg * 0.59f + db * db * 0.11f;
}

TextureID colorToTextureID(uint8_t r, uint8_t g, uint8_t b) {
    RGB input = {r, g, b};
    TextureID bestMatch = TEX_STONE;
    float bestDist = 1e9f;

    // Check against base colors for each texture
    for (int i = 0; i < TEX_COUNT; ++i) {
        float dist = colorDistance(input, BASE_COLORS[i]);
        if (dist < bestDist) {
            bestDist = dist;
            bestMatch = static_cast<TextureID>(i);
        }
    }

    return bestMatch;
}

} // namespace BlockTextures
