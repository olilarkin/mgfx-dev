#pragma once

#include "../example.h"
#include "../view_controls_2d.h"
#include <mgfx/mgfx_resources.h>
#include <mgfx/mgfx_dialogs.h>
#include "include/core/SkData.h"
#include <glm/glm.hpp>
#include <imgui.h>

#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <numeric>

// stb_truetype for glyph outline extraction
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

// ─── Slug data types ────────────────────────────────────

namespace slug {

static constexpr int TEXTURE_WIDTH = 4096;
static constexpr int NUM_BANDS = 8;
static constexpr float LINE_EPSILON = 0.125f;

struct QuadCurve {
    float p0[2];
    float p1[2]; // control point
    float p2[2];

    float maxX() const { return std::max({p0[0], p1[0], p2[0]}); }
    float maxY() const { return std::max({p0[1], p1[1], p2[1]}); }
    float minX() const { return std::min({p0[0], p1[0], p2[0]}); }
    float minY() const { return std::min({p0[1], p1[1], p2[1]}); }
};

struct GlyphData {
    float bbox[4]; // xMin, yMin, xMax, yMax in em-space
    uint32_t glyphLoc[2]; // position in band texture
    uint32_t bandMax[2]; // max band index (x, y)
    float bandTransform[4]; // scaleX, scaleY, offsetX, offsetY
    float advance; // advance width in em-space
};

struct FontAtlas {
    std::unordered_map<uint16_t, GlyphData> glyphs;
    std::unordered_map<char32_t, uint16_t> cmap;
    std::vector<std::array<float, 4>> curveTexels;
    uint32_t curveHeight = 0;
    std::vector<std::array<uint32_t, 2>> bandTexels;
    uint32_t bandHeight = 0;
    float ascender = 0.0f;
    float descender = 0.0f;
    float lineGap = 0.0f;
};

// ─── Font parsing ───────────────────────────────────────

inline QuadCurve lineToQuadratic(float x0, float y0, float x1, float y1) {
    // Represent line as degenerate quadratic with midpoint as control point
    float mx = (x0 + x1) * 0.5f;
    float my = (y0 + y1) * 0.5f;
    return {{x0, y0}, {mx, my}, {x1, y1}};
}

inline std::vector<QuadCurve> extractGlyphCurves(const stbtt_fontinfo* info, int glyphIndex, float upem) {
    stbtt_vertex* vertices = nullptr;
    int numVerts = stbtt_GetGlyphShape(info, glyphIndex, &vertices);
    if (numVerts <= 0 || !vertices) return {};

    std::vector<QuadCurve> curves;
    float invUpem = 1.0f / upem;
    float curX = 0, curY = 0;

    auto norm = [invUpem](float v) { return v * invUpem; };

    for (int i = 0; i < numVerts; i++) {
        const auto& v = vertices[i];
        float vx = norm(static_cast<float>(v.x));
        float vy = norm(static_cast<float>(v.y));

        switch (v.type) {
            case STBTT_vmove:
                curX = vx; curY = vy;
                break;

            case STBTT_vline: {
                float dx = vx - curX;
                float dy = vy - curY;
                if (std::abs(dx) > 1e-4f || std::abs(dy) > 1e-4f) {
                    curves.push_back(lineToQuadratic(curX, curY, vx, vy));
                }
                curX = vx; curY = vy;
                break;
            }

            case STBTT_vcurve: {
                float cx = norm(static_cast<float>(v.cx));
                float cy = norm(static_cast<float>(v.cy));
                curves.push_back({{curX, curY}, {cx, cy}, {vx, vy}});
                curX = vx; curY = vy;
                break;
            }

            case STBTT_vcubic: {
                // Convert cubic to 2 quadratics via de Casteljau midpoint subdivision
                float c1x = norm(static_cast<float>(v.cx));
                float c1y = norm(static_cast<float>(v.cy));
                float c2x = norm(static_cast<float>(v.cx1));
                float c2y = norm(static_cast<float>(v.cy1));

                float midx = 0.125f * (curX + 3.0f * c1x + 3.0f * c2x + vx);
                float midy = 0.125f * (curY + 3.0f * c1y + 3.0f * c2y + vy);

                float q1x = 0.5f * (curX + c1x);
                float q1y = 0.5f * (curY + c1y);
                curves.push_back({{curX, curY}, {q1x, q1y}, {midx, midy}});

                float q2x = 0.5f * (c2x + vx);
                float q2y = 0.5f * (c2y + vy);
                curves.push_back({{midx, midy}, {q2x, q2y}, {vx, vy}});

                curX = vx; curY = vy;
                break;
            }
        }
    }

    // Close contour if needed (handled by stb_truetype's close verb which is STBTT_vmove or end)
    stbtt_FreeShape(info, vertices);
    return curves;
}

// ─── Band building ──────────────────────────────────────

struct BandData {
    std::vector<std::vector<size_t>> hBands; // indices into glyph's curve array
    std::vector<std::vector<size_t>> vBands;
};

inline BandData buildBands(const std::vector<QuadCurve>& curves, const float bbox[4]) {
    float xMin = bbox[0], yMin = bbox[1], xMax = bbox[2], yMax = bbox[3];
    float width = xMax - xMin;
    float height = yMax - yMin;

    BandData bands;
    bands.hBands.resize(NUM_BANDS);
    bands.vBands.resize(NUM_BANDS);

    float hScale = height > 0.0f ? (NUM_BANDS - 0.001f) / height : 0.0f;
    float vScale = width > 0.0f ? (NUM_BANDS - 0.001f) / width : 0.0f;

    for (size_t ci = 0; ci < curves.size(); ci++) {
        const auto& c = curves[ci];

        // Horizontal bands (partition by Y)
        if (height > 0.0f) {
            int b0 = std::max(0, static_cast<int>((c.minY() - yMin) * hScale));
            int b1 = std::min(NUM_BANDS - 1, static_cast<int>((c.maxY() - yMin) * hScale));
            for (int b = b0; b <= b1; b++) {
                bands.hBands[static_cast<size_t>(b)].push_back(ci);
            }
        }

        // Vertical bands (partition by X)
        if (width > 0.0f) {
            int b0 = std::max(0, static_cast<int>((c.minX() - xMin) * vScale));
            int b1 = std::min(NUM_BANDS - 1, static_cast<int>((c.maxX() - xMin) * vScale));
            for (int b = b0; b <= b1; b++) {
                bands.vBands[static_cast<size_t>(b)].push_back(ci);
            }
        }
    }

    // Sort h-bands by descending max-x (early exit optimization)
    for (auto& band : bands.hBands) {
        std::sort(band.begin(), band.end(), [&](size_t a, size_t b) {
            return curves[b].maxX() < curves[a].maxX();
        });
    }
    // Sort v-bands by descending max-y
    for (auto& band : bands.vBands) {
        std::sort(band.begin(), band.end(), [&](size_t a, size_t b) {
            return curves[b].maxY() < curves[a].maxY();
        });
    }

    return bands;
}

// ─── Atlas building ─────────────────────────────────────

inline FontAtlas buildFontAtlas(const uint8_t* fontData, size_t /*dataSize*/) {
    FontAtlas atlas;
    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, fontData, stbtt_GetFontOffsetForIndex(fontData, 0))) {
        return atlas;
    }

    // stb_truetype stores head table offset; unitsPerEm is at offset 18 in the head table
    int unitsPerEm = static_cast<unsigned char>(fontData[info.head + 18]) * 256
                   + static_cast<unsigned char>(fontData[info.head + 19]);
    float upem = static_cast<float>(unitsPerEm > 0 ? unitsPerEm : 1000);

    // Read metrics
    int ascent, descent, lineGap;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
    atlas.ascender = static_cast<float>(ascent) / upem;
    atlas.descender = static_cast<float>(descent) / upem;
    atlas.lineGap = static_cast<float>(lineGap) / upem;

    // Unicode ranges to extract
    struct UnicodeRange { char32_t first; char32_t last; };
    static const UnicodeRange ranges[] = {
        {0x0020, 0x007E},   // Basic Latin
        {0x00A0, 0x00FF},   // Latin-1 Supplement
        {0x0100, 0x024F},   // Latin Extended-A & B
        {0x0370, 0x03FF},   // Greek and Coptic
        {0x0400, 0x04FF},   // Cyrillic
        {0x0600, 0x06FF},   // Arabic
        {0x0750, 0x077F},   // Arabic Supplement
        {0x0900, 0x097F},   // Devanagari
        {0x0980, 0x09FF},   // Bengali
        {0xFB50, 0xFDFF},   // Arabic Presentation Forms-A
        {0xFE70, 0xFEFF},   // Arabic Presentation Forms-B
        {0x2000, 0x206F},   // General Punctuation
        {0x2190, 0x21FF},   // Arrows
        {0x2200, 0x22FF},   // Mathematical Operators
        {0x3000, 0x303F},   // CJK Symbols and Punctuation
        {0x4E00, 0x4E4F},   // CJK Unified Ideographs (small sample)
    };

    struct GlyphCurveData {
        std::vector<QuadCurve> curves;
        float bbox[4]; // xMin, yMin, xMax, yMax
    };
    std::unordered_map<uint16_t, GlyphCurveData> glyphCurves;
    std::vector<uint16_t> glyphIds;

    for (const auto& range : ranges) {
        for (char32_t ch = range.first; ch <= range.last; ch++) {
            int gid = stbtt_FindGlyphIndex(&info, static_cast<int>(ch));
            if (gid <= 0) continue;
            auto gidU16 = static_cast<uint16_t>(gid);
            atlas.cmap[ch] = gidU16;

            if (glyphCurves.count(gidU16)) continue;

            auto curves = extractGlyphCurves(&info, gid, upem);

            GlyphCurveData gcd;
            gcd.curves = std::move(curves);

            // Compute bbox
            if (gcd.curves.empty()) {
                gcd.bbox[0] = gcd.bbox[1] = gcd.bbox[2] = gcd.bbox[3] = 0.0f;
            } else {
                gcd.bbox[0] = gcd.bbox[1] = 1e30f;
                gcd.bbox[2] = gcd.bbox[3] = -1e30f;
                for (const auto& c : gcd.curves) {
                    gcd.bbox[0] = std::min(gcd.bbox[0], c.minX());
                    gcd.bbox[1] = std::min(gcd.bbox[1], c.minY());
                gcd.bbox[2] = std::max(gcd.bbox[2], c.maxX());
                gcd.bbox[3] = std::max(gcd.bbox[3], c.maxY());
            }
        }

            glyphCurves[gidU16] = std::move(gcd);
            glyphIds.push_back(gidU16);
        }
    }

    // Sort glyph IDs for deterministic packing
    std::sort(glyphIds.begin(), glyphIds.end());

    // ── Pack curve texture (RGBA32Float, width=4096) ──
    // Each curve = 2 texels: [p0.x, p0.y, p1.x, p1.y] and [p2.x, p2.y, 0, 0]
    struct CurveLoc { size_t col; size_t row; };
    std::unordered_map<uint16_t, std::vector<CurveLoc>> curveLocations;

    size_t curveCol = 0, curveRow = 0;
    for (auto gid : glyphIds) {
        const auto& gcd = glyphCurves[gid];
        auto& locs = curveLocations[gid];
        locs.reserve(gcd.curves.size());
        for (size_t i = 0; i < gcd.curves.size(); i++) {
            if (curveCol + 2 > static_cast<size_t>(TEXTURE_WIDTH)) {
                curveCol = 0;
                curveRow++;
            }
            locs.push_back({curveCol, curveRow});
            curveCol += 2;
        }
    }

    size_t curveHeight = curveRow + 1;
    atlas.curveTexels.resize(curveHeight * TEXTURE_WIDTH, {0.0f, 0.0f, 0.0f, 0.0f});

    for (auto gid : glyphIds) {
        const auto& gcd = glyphCurves[gid];
        const auto& locs = curveLocations[gid];
        for (size_t i = 0; i < gcd.curves.size(); i++) {
            const auto& c = gcd.curves[i];
            size_t idx0 = locs[i].row * TEXTURE_WIDTH + locs[i].col;
            size_t idx1 = idx0 + 1;
            atlas.curveTexels[idx0] = {c.p0[0], c.p0[1], c.p1[0], c.p1[1]};
            atlas.curveTexels[idx1] = {c.p2[0], c.p2[1], 0.0f, 0.0f};
        }
    }
    atlas.curveHeight = static_cast<uint32_t>(curveHeight);

    // ── Build bands and pack band texture (RG32Uint, width=4096) ──
    size_t bandCol = 0, bandRow = 0;

    for (auto gid : glyphIds) {
        auto& gcd = glyphCurves[gid];

        int advW, lsb;
        stbtt_GetGlyphHMetrics(&info, gid, &advW, &lsb);
        float advance = static_cast<float>(advW) / upem;

        if (gcd.curves.empty()) {
            atlas.glyphs[gid] = GlyphData{
                {0, 0, 0, 0}, {0, 0}, {0, 0}, {0, 0, 0, 0}, advance
            };
            continue;
        }

        float xMin = gcd.bbox[0], yMin = gcd.bbox[1];
        float xMax = gcd.bbox[2], yMax = gcd.bbox[3];
        float width = xMax - xMin;
        float height = yMax - yMin;

        float bandScaleX = width > 0.0f ? (NUM_BANDS - 0.001f) / width : 0.0f;
        float bandScaleY = height > 0.0f ? (NUM_BANDS - 0.001f) / height : 0.0f;
        float bandOffsetX = -xMin * bandScaleX;
        float bandOffsetY = -yMin * bandScaleY;

        auto bands = buildBands(gcd.curves, gcd.bbox);

        // Calculate total texels needed for this glyph
        size_t headerSize = NUM_BANDS + NUM_BANDS; // h-band headers + v-band headers
        size_t totalRefs = 0;
        for (const auto& b : bands.hBands) totalRefs += b.size();
        for (const auto& b : bands.vBands) totalRefs += b.size();
        size_t totalGlyphTexels = headerSize + totalRefs;

        // Ensure glyph data doesn't wrap mid-row for headers
        if (bandCol + totalGlyphTexels > static_cast<size_t>(TEXTURE_WIDTH)) {
            bandCol = 0;
            bandRow++;
        }

        size_t glyphStartCol = bandCol;
        size_t glyphStartRow = bandRow;

        // Prepare glyph band data
        std::vector<std::array<uint32_t, 2>> glyphBandData;
        glyphBandData.reserve(totalGlyphTexels);

        size_t curveListOffset = headerSize;

        // H-band headers
        for (const auto& band : bands.hBands) {
            glyphBandData.push_back({static_cast<uint32_t>(band.size()),
                                     static_cast<uint32_t>(curveListOffset)});
            curveListOffset += band.size();
        }
        // V-band headers
        for (const auto& band : bands.vBands) {
            glyphBandData.push_back({static_cast<uint32_t>(band.size()),
                                     static_cast<uint32_t>(curveListOffset)});
            curveListOffset += band.size();
        }

        // Curve index lists for h-bands
        const auto& cLocs = curveLocations[gid];
        for (const auto& band : bands.hBands) {
            for (auto ci : band) {
                glyphBandData.push_back({static_cast<uint32_t>(cLocs[ci].col),
                                         static_cast<uint32_t>(cLocs[ci].row)});
            }
        }
        // Curve index lists for v-bands
        for (const auto& band : bands.vBands) {
            for (auto ci : band) {
                glyphBandData.push_back({static_cast<uint32_t>(cLocs[ci].col),
                                         static_cast<uint32_t>(cLocs[ci].row)});
            }
        }

        // Write to band texture
        size_t neededRows = glyphStartRow + 1 +
            (glyphStartCol + totalGlyphTexels) / static_cast<size_t>(TEXTURE_WIDTH);
        while (atlas.bandTexels.size() < neededRows * TEXTURE_WIDTH) {
            atlas.bandTexels.resize(atlas.bandTexels.size() + TEXTURE_WIDTH, {0, 0});
        }

        size_t writeCol = glyphStartCol;
        size_t writeRow = glyphStartRow;
        for (const auto& texel : glyphBandData) {
            if (writeCol >= static_cast<size_t>(TEXTURE_WIDTH)) {
                writeCol = 0;
                writeRow++;
                while (atlas.bandTexels.size() <= writeRow * TEXTURE_WIDTH + TEXTURE_WIDTH) {
                    atlas.bandTexels.resize(atlas.bandTexels.size() + TEXTURE_WIDTH, {0, 0});
                }
            }
            atlas.bandTexels[writeRow * TEXTURE_WIDTH + writeCol] = texel;
            writeCol++;
        }

        bandCol = writeCol;
        bandRow = writeRow;

        atlas.glyphs[gid] = GlyphData{
            {xMin, yMin, xMax, yMax},
            {static_cast<uint32_t>(glyphStartCol), static_cast<uint32_t>(glyphStartRow)},
            {static_cast<uint32_t>(NUM_BANDS - 1), static_cast<uint32_t>(NUM_BANDS - 1)},
            {bandScaleX, bandScaleY, bandOffsetX, bandOffsetY},
            advance
        };
    }

    // Finalize band texture dimensions
    if (atlas.bandTexels.empty()) {
        atlas.bandTexels.resize(TEXTURE_WIDTH, {0, 0});
    }
    atlas.bandHeight = static_cast<uint32_t>(atlas.bandTexels.size() / TEXTURE_WIDTH);
    if (atlas.bandHeight == 0) atlas.bandHeight = 1;
    atlas.bandTexels.resize(atlas.bandHeight * TEXTURE_WIDTH, {0, 0});

    // Finalize curve texture
    if (atlas.curveTexels.empty()) {
        atlas.curveTexels.resize(TEXTURE_WIDTH, {0.0f, 0.0f, 0.0f, 0.0f});
        atlas.curveHeight = 1;
    }

    return atlas;
}

// ─── Vertex generation ──────────────────────────────────

// Bitcast u32 to f32 (same as Rust/TS packU32AsF32)
inline float bitcastU32ToF32(uint32_t v) {
    float f;
    std::memcpy(&f, &v, sizeof(f));
    return f;
}

struct TextMesh {
    std::vector<float> vertices; // 20 floats per vertex (5 x vec4)
    std::vector<uint32_t> indices;
    float totalAdvance = 0.0f;
};

// Decode one UTF-8 codepoint, advance index. Returns U+FFFD on invalid input.
inline char32_t decodeUtf8(const std::string& s, size_t& i) {
    auto byte = static_cast<uint8_t>(s[i]);
    char32_t cp = 0;
    int extra = 0;
    if (byte < 0x80) { cp = byte; extra = 0; }
    else if ((byte & 0xE0) == 0xC0) { cp = byte & 0x1F; extra = 1; }
    else if ((byte & 0xF0) == 0xE0) { cp = byte & 0x0F; extra = 2; }
    else if ((byte & 0xF8) == 0xF0) { cp = byte & 0x07; extra = 3; }
    else { i++; return 0xFFFD; }
    for (int j = 0; j < extra; j++) {
        if (++i >= s.size() || (static_cast<uint8_t>(s[i]) & 0xC0) != 0x80) return 0xFFFD;
        cp = (cp << 6) | (static_cast<uint8_t>(s[i]) & 0x3F);
    }
    i++;
    return cp;
}

inline TextMesh prepareText(const FontAtlas& atlas, const std::string& text, float fontSize) {
    TextMesh mesh;
    float scale = fontSize; // pixels per em
    float cursorX = 0.0f;
    uint32_t quadIdx = 0;

    for (size_t i = 0; i < text.size(); ) {
        char32_t ch = decodeUtf8(text, i);
        auto cmapIt = atlas.cmap.find(ch);
        if (cmapIt == atlas.cmap.end()) {
            // Space or unknown - try to advance by space width
            auto spaceIt = atlas.cmap.find(U' ');
            if (spaceIt != atlas.cmap.end()) {
                auto glyphIt = atlas.glyphs.find(spaceIt->second);
                if (glyphIt != atlas.glyphs.end()) {
                    cursorX += glyphIt->second.advance;
                }
            }
            continue;
        }

        auto glyphIt = atlas.glyphs.find(cmapIt->second);
        if (glyphIt == atlas.glyphs.end()) continue;

        const auto& gd = glyphIt->second;

        // Skip whitespace glyphs (no curves)
        if (gd.bbox[0] == 0 && gd.bbox[1] == 0 && gd.bbox[2] == 0 && gd.bbox[3] == 0) {
            cursorX += gd.advance;
            continue;
        }

        float xMin = gd.bbox[0], yMin = gd.bbox[1];
        float xMax = gd.bbox[2], yMax = gd.bbox[3];

        // Object-space quad corners (pixel coords, Y-up)
        float x0 = (cursorX + xMin) * scale;
        float y0 = yMin * scale;
        float x1 = (cursorX + xMax) * scale;
        float y1 = yMax * scale;

        // Pack glyph location and band max as bitcast u32->f32
        float glyphLocPacked = bitcastU32ToF32(
            (gd.glyphLoc[1] << 16u) | gd.glyphLoc[0]);
        float bandMaxPacked = bitcastU32ToF32(
            (gd.bandMax[1] << 16u) | gd.bandMax[0]);

        float invScale = 1.0f / scale;

        // 4 corners: BL, BR, TR, TL
        struct Corner { float px, py, nx, ny, ex, ey; };
        Corner corners[4] = {
            {x0, y0, -1, -1, xMin, yMin},
            {x1, y0,  1, -1, xMax, yMin},
            {x1, y1,  1,  1, xMax, yMax},
            {x0, y1, -1,  1, xMin, yMax},
        };

        for (const auto& [px, py, nx, ny, ex, ey] : corners) {
            // pos (location 0): object-space position + normal for dilation
            mesh.vertices.push_back(px);
            mesh.vertices.push_back(py);
            mesh.vertices.push_back(nx);
            mesh.vertices.push_back(ny);
            // tex (location 1): em-space coords + packed glyph/band data
            mesh.vertices.push_back(ex);
            mesh.vertices.push_back(ey);
            mesh.vertices.push_back(glyphLocPacked);
            mesh.vertices.push_back(bandMaxPacked);
            // jac (location 2): inverse Jacobian (d(em)/d(obj))
            mesh.vertices.push_back(invScale);
            mesh.vertices.push_back(0.0f);
            mesh.vertices.push_back(0.0f);
            mesh.vertices.push_back(invScale);
            // bnd (location 3): band transform
            mesh.vertices.push_back(gd.bandTransform[0]);
            mesh.vertices.push_back(gd.bandTransform[1]);
            mesh.vertices.push_back(gd.bandTransform[2]);
            mesh.vertices.push_back(gd.bandTransform[3]);
            // col (location 4): vertex color
            mesh.vertices.push_back(1.0f);
            mesh.vertices.push_back(1.0f);
            mesh.vertices.push_back(1.0f);
            mesh.vertices.push_back(1.0f);
        }

        uint32_t base = quadIdx * 4;
        mesh.indices.push_back(base);
        mesh.indices.push_back(base + 1);
        mesh.indices.push_back(base + 2);
        mesh.indices.push_back(base);
        mesh.indices.push_back(base + 2);
        mesh.indices.push_back(base + 3);

        cursorX += gd.advance;
        quadIdx++;
    }

    mesh.totalAdvance = cursorX;
    return mesh;
}

// ─── WGSL Shader ────────────────────────────────────────

static const char* kSlugShaderSource = R"(
// Slug algorithm - WGSL port of Eric Lengyel's reference code (public domain).

struct Uniforms {
    mvp: mat4x4<f32>,
    viewport: vec2<f32>,
    _pad0: f32,
    _pad1: f32,
};

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

@group(1) @binding(0) var curve_texture: texture_2d<f32>;
@group(1) @binding(1) var band_texture: texture_2d<u32>;

const K_LOG_BAND_TEXTURE_WIDTH: u32 = 12u;
const K_BAND_TEXTURE_WIDTH: i32 = 4096;

struct VertexInput {
    @location(0) pos: vec4<f32>,
    @location(1) tex: vec4<f32>,
    @location(2) jac: vec4<f32>,
    @location(3) bnd: vec4<f32>,
    @location(4) col: vec4<f32>,
};

struct VertexOutput {
    @builtin(position) position: vec4<f32>,
    @location(0) color: vec4<f32>,
    @location(1) texcoord: vec2<f32>,
    @location(2) @interpolate(flat) banding: vec4<f32>,
    @location(3) @interpolate(flat) glyph: vec4<i32>,
};

fn slug_unpack(tex: vec4<f32>, bnd: vec4<f32>, vbnd: ptr<function, vec4<f32>>, vgly: ptr<function, vec4<i32>>) {
    let g = vec2<u32>(bitcast<u32>(tex.z), bitcast<u32>(tex.w));
    *vgly = vec4<i32>(
        i32(g.x & 0xFFFFu),
        i32(g.x >> 16u),
        i32(g.y & 0xFFFFu),
        i32(g.y >> 16u),
    );
    *vbnd = bnd;
}

fn slug_dilate(
    pos: vec4<f32>,
    tex: vec4<f32>,
    jac: vec4<f32>,
    m0: vec4<f32>,
    m1: vec4<f32>,
    m3: vec4<f32>,
    dim: vec2<f32>,
    vpos: ptr<function, vec2<f32>>,
) -> vec2<f32> {
    let n = normalize(pos.zw);
    let s = dot(m3.xy, pos.xy) + m3.w;
    let t = dot(m3.xy, n);

    let u_val = (s * dot(m0.xy, n) - t * (dot(m0.xy, pos.xy) + m0.w)) * dim.x;
    let v_val = (s * dot(m1.xy, n) - t * (dot(m1.xy, pos.xy) + m1.w)) * dim.y;

    let s2 = s * s;
    let st = s * t;
    let uv = u_val * u_val + v_val * v_val;
    let d = pos.zw * (s2 * (st + sqrt(uv)) / (uv - st * st));

    *vpos = pos.xy + d;
    return vec2<f32>(tex.x + dot(d, jac.xy), tex.y + dot(d, jac.zw));
}

@vertex
fn vs_main(input: VertexInput) -> VertexOutput {
    var out: VertexOutput;
    var p: vec2<f32>;

    out.texcoord = slug_dilate(
        input.pos, input.tex, input.jac,
        uniforms.mvp[0], uniforms.mvp[1], uniforms.mvp[3],
        uniforms.viewport.xy,
        &p,
    );

    out.position = vec4<f32>(
        p.x * uniforms.mvp[0].x + p.y * uniforms.mvp[0].y + uniforms.mvp[0].w,
        p.x * uniforms.mvp[1].x + p.y * uniforms.mvp[1].y + uniforms.mvp[1].w,
        p.x * uniforms.mvp[2].x + p.y * uniforms.mvp[2].y + uniforms.mvp[2].w,
        p.x * uniforms.mvp[3].x + p.y * uniforms.mvp[3].y + uniforms.mvp[3].w,
    );

    var vbnd: vec4<f32>;
    var vgly: vec4<i32>;
    slug_unpack(input.tex, input.bnd, &vbnd, &vgly);
    out.banding = vbnd;
    out.glyph = vgly;
    out.color = input.col;

    return out;
}

// Fragment shader helpers

fn calc_root_code(y1: f32, y2: f32, y3: f32) -> u32 {
    let i1 = bitcast<u32>(y1) >> 31u;
    let i2 = bitcast<u32>(y2) >> 30u;
    let i3 = bitcast<u32>(y3) >> 29u;

    var shift = (i2 & 2u) | (i1 & ~2u);
    shift = (i3 & 4u) | (shift & ~4u);

    return (0x2E74u >> shift) & 0x0101u;
}

fn solve_horiz_poly(p12: vec4<f32>, p3: vec2<f32>) -> vec2<f32> {
    let a = p12.xy - p12.zw * 2.0 + p3;
    let b = p12.xy - p12.zw;
    let ra = 1.0 / a.y;
    let rb = 0.5 / b.y;

    let d = sqrt(max(b.y * b.y - a.y * p12.y, 0.0));
    var t1 = (b.y - d) * ra;
    var t2 = (b.y + d) * ra;

    if abs(a.y) < 1.0 / 65536.0 {
        t1 = p12.y * rb;
        t2 = t1;
    }

    return vec2<f32>(
        (a.x * t1 - b.x * 2.0) * t1 + p12.x,
        (a.x * t2 - b.x * 2.0) * t2 + p12.x,
    );
}

fn solve_vert_poly(p12: vec4<f32>, p3: vec2<f32>) -> vec2<f32> {
    let a = p12.xy - p12.zw * 2.0 + p3;
    let b = p12.xy - p12.zw;
    let ra = 1.0 / a.x;
    let rb = 0.5 / b.x;

    let d = sqrt(max(b.x * b.x - a.x * p12.x, 0.0));
    var t1 = (b.x - d) * ra;
    var t2 = (b.x + d) * ra;

    if abs(a.x) < 1.0 / 65536.0 {
        t1 = p12.x * rb;
        t2 = t1;
    }

    return vec2<f32>(
        (a.y * t1 - b.y * 2.0) * t1 + p12.y,
        (a.y * t2 - b.y * 2.0) * t2 + p12.y,
    );
}

fn calc_band_loc(glyph_loc: vec2<i32>, offset: u32) -> vec2<i32> {
    var band_loc = vec2<i32>(glyph_loc.x + i32(offset), glyph_loc.y);
    band_loc.y += band_loc.x >> u32(K_LOG_BAND_TEXTURE_WIDTH);
    band_loc.x &= K_BAND_TEXTURE_WIDTH - 1;
    return band_loc;
}

fn calc_coverage(xcov: f32, ycov: f32, xwgt: f32, ywgt: f32) -> f32 {
    var coverage = max(
        abs(xcov * xwgt + ycov * ywgt) / max(xwgt + ywgt, 1.0 / 65536.0),
        min(abs(xcov), abs(ycov)),
    );
    coverage = clamp(coverage, 0.0, 1.0);
    return coverage;
}

@fragment
fn fs_main(input: VertexOutput) -> @location(0) vec4<f32> {
    let render_coord = input.texcoord;
    let band_transform = input.banding;
    let glyph_data = input.glyph;

    let ems_per_pixel = fwidthFine(render_coord);
    let pixels_per_em = 1.0 / ems_per_pixel;

    var band_max = glyph_data.zw;
    band_max.y &= 0x00FF;

    let band_index = clamp(
        vec2<i32>(vec2<f32>(render_coord * band_transform.xy + band_transform.zw)),
        vec2<i32>(0, 0),
        band_max,
    );
    let glyph_loc = glyph_data.xy;

    // Horizontal bands
    var xcov: f32 = 0.0;
    var xwgt: f32 = 0.0;

    let hband_data = textureLoad(band_texture, vec2<i32>(glyph_loc.x + band_index.y, glyph_loc.y), 0).xy;
    let hband_loc = calc_band_loc(glyph_loc, hband_data.y);

    for (var ci: i32 = 0; ci < i32(hband_data.x); ci++) {
        let curve_loc = vec2<i32>(textureLoad(band_texture, vec2<i32>(hband_loc.x + ci, hband_loc.y), 0).xy);

        let p12 = textureLoad(curve_texture, curve_loc, 0) - vec4<f32>(render_coord, render_coord);
        let p3 = textureLoad(curve_texture, vec2<i32>(curve_loc.x + 1, curve_loc.y), 0).xy - render_coord;

        if max(max(p12.x, p12.z), p3.x) * pixels_per_em.x < -0.5 {
            break;
        }

        let code = calc_root_code(p12.y, p12.w, p3.y);
        if code != 0u {
            let r = solve_horiz_poly(p12, p3) * pixels_per_em.x;

            if (code & 1u) != 0u {
                xcov += clamp(r.x + 0.5, 0.0, 1.0);
                xwgt = max(xwgt, clamp(1.0 - abs(r.x) * 2.0, 0.0, 1.0));
            }
            if code > 1u {
                xcov -= clamp(r.y + 0.5, 0.0, 1.0);
                xwgt = max(xwgt, clamp(1.0 - abs(r.y) * 2.0, 0.0, 1.0));
            }
        }
    }

    // Vertical bands
    var ycov: f32 = 0.0;
    var ywgt: f32 = 0.0;

    let vband_data = textureLoad(band_texture, vec2<i32>(glyph_loc.x + band_max.y + 1 + band_index.x, glyph_loc.y), 0).xy;
    let vband_loc = calc_band_loc(glyph_loc, vband_data.y);

    for (var ci: i32 = 0; ci < i32(vband_data.x); ci++) {
        let curve_loc = vec2<i32>(textureLoad(band_texture, vec2<i32>(vband_loc.x + ci, vband_loc.y), 0).xy);

        let p12 = textureLoad(curve_texture, curve_loc, 0) - vec4<f32>(render_coord, render_coord);
        let p3 = textureLoad(curve_texture, vec2<i32>(curve_loc.x + 1, curve_loc.y), 0).xy - render_coord;

        if max(max(p12.y, p12.w), p3.y) * pixels_per_em.y < -0.5 {
            break;
        }

        let code = calc_root_code(p12.x, p12.z, p3.x);
        if code != 0u {
            let r = solve_vert_poly(p12, p3) * pixels_per_em.y;

            if (code & 1u) != 0u {
                ycov -= clamp(r.x + 0.5, 0.0, 1.0);
                ywgt = max(ywgt, clamp(1.0 - abs(r.x) * 2.0, 0.0, 1.0));
            }
            if code > 1u {
                ycov += clamp(r.y + 0.5, 0.0, 1.0);
                ywgt = max(ywgt, clamp(1.0 - abs(r.y) * 2.0, 0.0, 1.0));
            }
        }
    }

    let coverage = calc_coverage(xcov, ycov, xwgt, ywgt);
    return input.color * coverage;
}
)";

} // namespace slug

// ─── SlugTextExample ────────────────────────────────────

class SlugTextExample : public Example {
public:
    explicit SlugTextExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        viewControls_.setZoomLimits(0.1f, 100.0f);

        loadFont();
        createSlugPipeline();
        createOffscreenResources();
        createBlitPipeline();
        rebuildText();
    }

    ~SlugTextExample() override {
        releaseTextBuffers();
        releaseSlugTextures();
        releaseBlitResources();
        releaseOffscreenResources();
        if (slugPipeline_) wgpuRenderPipelineRelease(slugPipeline_);
        if (slugShader_) wgpuShaderModuleRelease(slugShader_);
    }

    const char* name() const override { return "Slug Text"; }

    const char* description() const override {
        return "GPU vector text rendering using the Slug algorithm.\n"
               "Evaluates quadratic Bezier curves per-pixel in the\n"
               "fragment shader for resolution-independent text.\n"
               "Pan with arrow keys, zoom with +/- or scroll wheel.";
    }

    void onUpdate(float /*deltaTime*/) override {
        uint32_t w = static_cast<uint32_t>(window_->pixelWidth());
        uint32_t h = static_cast<uint32_t>(window_->pixelHeight());
        if (w != texWidth_ || h != texHeight_) {
            releaseBlitResources();
            releaseOffscreenResources();
            createOffscreenResources();
            createBlitPipeline();
        }

        if (textDirty_) {
            rebuildText();
            textDirty_ = false;
        }

        renderSlug();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        if (!blitPipeline_ || !blitBindGroup_) return;

        // Blit is a simple 1:1 copy - zoom/pan is applied in the Slug MVP
        struct ViewUniforms {
            float offsetX, offsetY, scale, padding;
        } viewData;
        viewData.offsetX = 0.0f;
        viewData.offsetY = 0.0f;
        viewData.scale = 1.0f;
        viewData.padding = 0.0f;
        wgpuQueueWriteBuffer(ctx_.queue(), viewUniformBuffer_, 0, &viewData, sizeof(viewData));

        wgpuRenderPassEncoderSetPipeline(encoder, blitPipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, blitBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        if (ImGui::Button("Load Font...")) {
            if (!dialogCtx_) {
                dialogCtx_ = std::make_unique<mgfx::dialogs::DialogContext>(nullptr);
            }
            auto path = dialogCtx_->promptForFile(
                mgfx::dialogs::FileDialogMode::Open,
                "ttf;otf;ttc",
                std::filesystem::path{}
            );
            if (path.has_value()) {
                loadFontFromFile(path->string());
            }
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%s", fontName_.c_str());

        if (ImGui::SliderFloat("Font Size", &fontSize_, 12.0f, 1000.0f, "%.0f")) {
            textDirty_ = true;
        }

        if (ImGui::InputText("Text", textBuf_, sizeof(textBuf_))) {
            textDirty_ = true;
        }

        if (ImGui::ColorEdit3("Color", textColor_)) {
            textDirty_ = true;
        }

        ImGui::ColorEdit3("Background", clearColor_);

        ImGui::SliderFloat("Rotation", &rotationDeg_, -180.0f, 180.0f, "%.1f deg");

        ImGui::Separator();
        ImGui::Text("Glyphs in atlas: %u", static_cast<uint32_t>(atlas_.cmap.size()));
        ImGui::Text("Visible glyphs: %u", glyphCount_);
        ImGui::Text("Curves in atlas: %u", totalCurves_);
        ImGui::Text("Zoom: %.1fx", viewControls_.getScale());
        if (ImGui::Button("Reset View")) {
            viewControls_.reset();
            rotationDeg_ = 0.0f;
        }
#endif
    }

    bool onEvent(const mgfx::Event& event) override {
        return viewControls_.onEvent(event,
            static_cast<float>(window_->width()),
            static_cast<float>(window_->height()));
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    mgfx::ResourceManager resources_;
    ViewControls2D viewControls_;

    // Font
    slug::FontAtlas atlas_;
    sk_sp<SkData> fontData_;
    std::vector<uint8_t> externalFontData_; // for fonts loaded from file
    std::string fontName_ = "Roboto-Medium";
    uint32_t totalCurves_ = 0;
    std::unique_ptr<mgfx::dialogs::DialogContext> dialogCtx_;

    // Slug pipeline
    WGPUShaderModule slugShader_ = nullptr;
    WGPURenderPipeline slugPipeline_ = nullptr;
    WGPUBindGroupLayout uniformBGL_ = nullptr;
    WGPUBindGroupLayout textureBGL_ = nullptr;
    WGPUBindGroup uniformBG_ = nullptr;
    WGPUBindGroup textureBG_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer indexBuffer_ = nullptr;
    WGPUTexture curveTexture_ = nullptr;
    WGPUTextureView curveTextureView_ = nullptr;
    WGPUTexture bandTexture_ = nullptr;
    WGPUTextureView bandTextureView_ = nullptr;

    // Offscreen render target
    WGPUTexture colorTexture_ = nullptr;
    WGPUTextureView colorTextureView_ = nullptr;
    WGPUSampler sampler_ = nullptr;

    // Blit pipeline
    WGPUShaderModule blitShader_ = nullptr;
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUBindGroupLayout blitBGL_ = nullptr;
    WGPUBindGroup blitBindGroup_ = nullptr;
    WGPUBuffer viewUniformBuffer_ = nullptr;

    uint32_t texWidth_ = 0, texHeight_ = 0;
    uint32_t glyphCount_ = 0;
    uint32_t indexCount_ = 0;

    float fontSize_ = 48.0f;
    float rotationDeg_ = 0.0f;
    char textBuf_[256] = "Hello, Slug!";
    float textColor_[3] = {1.0f, 1.0f, 1.0f};
    float clearColor_[3] = {0.08f, 0.08f, 0.12f};
    bool textDirty_ = false;
    float cachedTextWidth_ = 0.0f; // cached total advance * fontSize

    // ── Font loading ──

    void loadFont() {
        fontData_ = resources_.loadData("res://fonts/Roboto-Medium.ttf");
        if (!fontData_) {
            printf("SlugText: failed to load embedded font\n");
            return;
        }

        rebuildAtlas(static_cast<const uint8_t*>(fontData_->data()), fontData_->size());
    }

    void loadFontFromFile(const std::string& path) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) return;

        auto size = file.tellg();
        file.seekg(0);
        externalFontData_.resize(static_cast<size_t>(size));
        file.read(reinterpret_cast<char*>(externalFontData_.data()),
                  static_cast<std::streamsize>(size));

        fontName_ = std::filesystem::path(path).stem().string();

        releaseSlugTextures();
        rebuildAtlas(externalFontData_.data(), externalFontData_.size());
        textDirty_ = true;
    }

    void rebuildAtlas(const uint8_t* data, size_t size) {
        atlas_ = slug::buildFontAtlas(data, size);
        totalCurves_ = atlas_.curveHeight > 0
            ? static_cast<uint32_t>(atlas_.curveTexels.size() / 2) : 0;
        uploadSlugTextures();
    }

    void uploadSlugTextures() {
        WGPUDevice device = ctx_.device();

        // Curve texture (RGBA32Float)
        {
            WGPUTextureDescriptor desc = {};
            desc.size = {static_cast<uint32_t>(slug::TEXTURE_WIDTH), atlas_.curveHeight, 1};
            desc.mipLevelCount = 1;
            desc.sampleCount = 1;
            desc.dimension = WGPUTextureDimension_2D;
            desc.format = WGPUTextureFormat_RGBA32Float;
            desc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
            curveTexture_ = wgpuDeviceCreateTexture(device, &desc);

            WGPUTextureViewDescriptor viewDesc = {};
            viewDesc.format = WGPUTextureFormat_RGBA32Float;
            viewDesc.dimension = WGPUTextureViewDimension_2D;
            viewDesc.mipLevelCount = 1;
            viewDesc.arrayLayerCount = 1;
            curveTextureView_ = wgpuTextureCreateView(curveTexture_, &viewDesc);

            WGPUTexelCopyTextureInfo dst = {};
            dst.texture = curveTexture_;
            WGPUTexelCopyBufferLayout layout = {};
            layout.bytesPerRow = slug::TEXTURE_WIDTH * 4 * sizeof(float);
            layout.rowsPerImage = atlas_.curveHeight;
            WGPUExtent3D extent = {static_cast<uint32_t>(slug::TEXTURE_WIDTH), atlas_.curveHeight, 1};

            wgpuQueueWriteTexture(ctx_.queue(), &dst, atlas_.curveTexels.data(),
                atlas_.curveTexels.size() * sizeof(std::array<float, 4>), &layout, &extent);
        }

        // Band texture (RG32Uint)
        {
            WGPUTextureDescriptor desc = {};
            desc.size = {static_cast<uint32_t>(slug::TEXTURE_WIDTH), atlas_.bandHeight, 1};
            desc.mipLevelCount = 1;
            desc.sampleCount = 1;
            desc.dimension = WGPUTextureDimension_2D;
            desc.format = WGPUTextureFormat_RG32Uint;
            desc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
            bandTexture_ = wgpuDeviceCreateTexture(device, &desc);

            WGPUTextureViewDescriptor viewDesc = {};
            viewDesc.format = WGPUTextureFormat_RG32Uint;
            viewDesc.dimension = WGPUTextureViewDimension_2D;
            viewDesc.mipLevelCount = 1;
            viewDesc.arrayLayerCount = 1;
            bandTextureView_ = wgpuTextureCreateView(bandTexture_, &viewDesc);

            WGPUTexelCopyTextureInfo dst = {};
            dst.texture = bandTexture_;
            WGPUTexelCopyBufferLayout layout = {};
            layout.bytesPerRow = slug::TEXTURE_WIDTH * 2 * sizeof(uint32_t);
            layout.rowsPerImage = atlas_.bandHeight;
            WGPUExtent3D extent = {static_cast<uint32_t>(slug::TEXTURE_WIDTH), atlas_.bandHeight, 1};

            wgpuQueueWriteTexture(ctx_.queue(), &dst, atlas_.bandTexels.data(),
                atlas_.bandTexels.size() * sizeof(std::array<uint32_t, 2>), &layout, &extent);
        }
    }

    void releaseSlugTextures() {
        if (curveTextureView_) { wgpuTextureViewRelease(curveTextureView_); curveTextureView_ = nullptr; }
        if (curveTexture_) { wgpuTextureRelease(curveTexture_); curveTexture_ = nullptr; }
        if (bandTextureView_) { wgpuTextureViewRelease(bandTextureView_); bandTextureView_ = nullptr; }
        if (bandTexture_) { wgpuTextureRelease(bandTexture_); bandTexture_ = nullptr; }
    }

    // ── Text mesh ──

    void rebuildText() {
        auto mesh = slug::prepareText(atlas_, textBuf_, fontSize_);

        // Apply text color to all vertices
        for (size_t i = 0; i < mesh.vertices.size(); i += 20) {
            mesh.vertices[i + 16] = textColor_[0];
            mesh.vertices[i + 17] = textColor_[1];
            mesh.vertices[i + 18] = textColor_[2];
            mesh.vertices[i + 19] = 1.0f;
        }

        glyphCount_ = static_cast<uint32_t>(mesh.indices.size() / 6);
        indexCount_ = static_cast<uint32_t>(mesh.indices.size());
        cachedTextWidth_ = mesh.totalAdvance * fontSize_;

        releaseTextBuffers();

        if (mesh.vertices.empty() || mesh.indices.empty()) return;

        WGPUDevice device = ctx_.device();

        // Vertex buffer
        {
            WGPUBufferDescriptor desc = {};
            desc.size = mesh.vertices.size() * sizeof(float);
            desc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
            vertexBuffer_ = wgpuDeviceCreateBuffer(device, &desc);
            wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0,
                mesh.vertices.data(), desc.size);
        }

        // Index buffer
        {
            WGPUBufferDescriptor desc = {};
            desc.size = mesh.indices.size() * sizeof(uint32_t);
            desc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
            indexBuffer_ = wgpuDeviceCreateBuffer(device, &desc);
            wgpuQueueWriteBuffer(ctx_.queue(), indexBuffer_, 0,
                mesh.indices.data(), desc.size);
        }

        // Recreate uniform bind group (needs to exist after text rebuild)
        createUniformBindGroup();
        createTextureBindGroup();
    }

    void releaseTextBuffers() {
        if (vertexBuffer_) { wgpuBufferRelease(vertexBuffer_); vertexBuffer_ = nullptr; }
        if (indexBuffer_) { wgpuBufferRelease(indexBuffer_); indexBuffer_ = nullptr; }
        if (uniformBG_) { wgpuBindGroupRelease(uniformBG_); uniformBG_ = nullptr; }
        if (textureBG_) { wgpuBindGroupRelease(textureBG_); textureBG_ = nullptr; }
    }

    // ── Slug pipeline ──

    void createSlugPipeline() {
        WGPUDevice device = ctx_.device();

        // Shader
        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(slug::kSlugShaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Slug Shader");
        slugShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout 0: uniforms
        {
            WGPUBindGroupLayoutEntry entry = {};
            entry.binding = 0;
            entry.visibility = WGPUShaderStage_Vertex;
            entry.buffer.type = WGPUBufferBindingType_Uniform;
            entry.buffer.minBindingSize = 80; // mat4x4 (64) + vec2 (8) + 2 padding (8)

            WGPUBindGroupLayoutDescriptor desc = {};
            desc.entryCount = 1;
            desc.entries = &entry;
            uniformBGL_ = wgpuDeviceCreateBindGroupLayout(device, &desc);
        }

        // Bind group layout 1: textures
        {
            WGPUBindGroupLayoutEntry entries[2] = {};
            entries[0].binding = 0;
            entries[0].visibility = WGPUShaderStage_Fragment;
            entries[0].texture.sampleType = WGPUTextureSampleType_UnfilterableFloat;
            entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

            entries[1].binding = 1;
            entries[1].visibility = WGPUShaderStage_Fragment;
            entries[1].texture.sampleType = WGPUTextureSampleType_Uint;
            entries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

            WGPUBindGroupLayoutDescriptor desc = {};
            desc.entryCount = 2;
            desc.entries = entries;
            textureBGL_ = wgpuDeviceCreateBindGroupLayout(device, &desc);
        }

        // Pipeline layout
        WGPUBindGroupLayout bgls[2] = {uniformBGL_, textureBGL_};
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 2;
        plDesc.bindGroupLayouts = bgls;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex attributes: 5 x vec4<f32>
        WGPUVertexAttribute attrs[5] = {};
        for (int i = 0; i < 5; i++) {
            attrs[i].format = WGPUVertexFormat_Float32x4;
            attrs[i].offset = static_cast<uint64_t>(i) * 16;
            attrs[i].shaderLocation = static_cast<uint32_t>(i);
        }

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = 80; // 5 * vec4 * 4 bytes
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 5;
        vertexLayout.attributes = attrs;

        // Color target with premultiplied alpha blending
        WGPUBlendState blendState = {};
        blendState.color.srcFactor = WGPUBlendFactor_One;
        blendState.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        blendState.color.operation = WGPUBlendOperation_Add;
        blendState.alpha.srcFactor = WGPUBlendFactor_One;
        blendState.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        blendState.alpha.operation = WGPUBlendOperation_Add;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
        colorTarget.blend = &blendState;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = slugShader_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Slug Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = slugShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        slugPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        // Uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 80; // mat4x4 + vec2 + padding
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);
    }

    void createUniformBindGroup() {
        if (uniformBG_) { wgpuBindGroupRelease(uniformBG_); uniformBG_ = nullptr; }
        if (!uniformBuffer_ || !uniformBGL_) return;

        WGPUBindGroupEntry entry = {};
        entry.binding = 0;
        entry.buffer = uniformBuffer_;
        entry.size = 80;

        WGPUBindGroupDescriptor desc = {};
        desc.layout = uniformBGL_;
        desc.entryCount = 1;
        desc.entries = &entry;
        uniformBG_ = wgpuDeviceCreateBindGroup(ctx_.device(), &desc);
    }

    void createTextureBindGroup() {
        if (textureBG_) { wgpuBindGroupRelease(textureBG_); textureBG_ = nullptr; }
        if (!curveTextureView_ || !bandTextureView_ || !textureBGL_) return;

        WGPUBindGroupEntry entries[2] = {};
        entries[0].binding = 0;
        entries[0].textureView = curveTextureView_;
        entries[1].binding = 1;
        entries[1].textureView = bandTextureView_;

        WGPUBindGroupDescriptor desc = {};
        desc.layout = textureBGL_;
        desc.entryCount = 2;
        desc.entries = entries;
        textureBG_ = wgpuDeviceCreateBindGroup(ctx_.device(), &desc);
    }

    // ── Offscreen rendering ──

    void createOffscreenResources() {
        texWidth_ = static_cast<uint32_t>(window_->pixelWidth());
        texHeight_ = static_cast<uint32_t>(window_->pixelHeight());
        if (texWidth_ == 0) texWidth_ = 1;
        if (texHeight_ == 0) texHeight_ = 1;

        WGPUDevice device = ctx_.device();

        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {texWidth_, texHeight_, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_BGRA8Unorm;
        texDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        colorTexture_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_BGRA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        colorTextureView_ = wgpuTextureCreateView(colorTexture_, &viewDesc);

        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void releaseOffscreenResources() {
        if (colorTextureView_) { wgpuTextureViewRelease(colorTextureView_); colorTextureView_ = nullptr; }
        if (colorTexture_) { wgpuTextureRelease(colorTexture_); colorTexture_ = nullptr; }
        if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
    }

    void renderSlug() {
        if (!slugPipeline_ || !vertexBuffer_ || !indexBuffer_ || indexCount_ == 0) return;
        if (!uniformBG_ || !textureBG_) return;

        // Build orthographic MVP with zoom/pan/rotation baked in
        // This ensures fwidthFine() sees actual screen-space derivatives
        float w = static_cast<float>(texWidth_);
        float h = static_cast<float>(texHeight_);
        float zoom = viewControls_.getScale();
        auto pan = viewControls_.getOffset();

        // Text center in object space (vertices are at pixel coords starting near origin)
        float cx = cachedTextWidth_ * 0.5f;
        float cy = (atlas_.ascender + atlas_.descender) * fontSize_ * 0.5f;

        // Screen-centering offset (applied after rotation)
        float textOffX = (w - cachedTextWidth_) * 0.5f;
        float textOffY = h * 0.5f - fontSize_ * atlas_.ascender * 0.5f;

        // Rotation around text center in object space
        float theta = rotationDeg_ * 3.14159265f / 180.0f;
        float cosT = std::cos(theta);
        float sinT = std::sin(theta);

        // Transform: rotate around (cx,cy), then translate by (textOffX, textOffY),
        // then ortho projection with zoom/pan.
        // p' = R*(p-c)+c  (rotate in obj space)
        // clip = (p' + textOff) * (2*zoom/viewport) - zoom + pan
        float sx = 2.0f * zoom / w;
        float sy = 2.0f * zoom / h;
        float tx = (-cosT * cx + sinT * cy + cx + textOffX) * sx - zoom + pan.x;
        float ty = (-sinT * cx - cosT * cy + cy + textOffY) * sy - zoom + pan.y;

        // Shader reads: clip.x = p.x*col0.x + p.y*col0.y + col0.w
        //               clip.y = p.x*col1.x + p.y*col1.y + col1.w
        // After rotation: clip.x uses sx for both terms, clip.y uses sy
        float mvp[16] = {};
        mvp[0]  =  cosT * sx;   // col0.x: p.x coeff for clip.x
        mvp[1]  = -sinT * sx;   // col0.y: p.y coeff for clip.x
        mvp[3]  =  tx;          // col0.w: constant for clip.x
        mvp[4]  =  sinT * sy;   // col1.x: p.x coeff for clip.y
        mvp[5]  =  cosT * sy;   // col1.y: p.y coeff for clip.y
        mvp[7]  =  ty;          // col1.w: constant for clip.y
        mvp[10] =  1.0f;        // col2.z
        mvp[15] =  1.0f;        // col3.w

        struct Uniforms {
            float mvp[16];
            float viewport[2];
            float pad[2];
        } uniforms;
        std::memcpy(uniforms.mvp, mvp, sizeof(mvp));
        uniforms.viewport[0] = w * 0.5f;
        uniforms.viewport[1] = h * 0.5f;
        uniforms.pad[0] = uniforms.pad[1] = 0.0f;

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Render pass
        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = colorTextureView_;
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {
            static_cast<double>(clearColor_[0]),
            static_cast<double>(clearColor_[1]),
            static_cast<double>(clearColor_[2]), 1.0};

        WGPURenderPassDescriptor rpDesc = {};
        rpDesc.colorAttachmentCount = 1;
        rpDesc.colorAttachments = &colorAttachment;

        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);
        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &rpDesc);

        wgpuRenderPassEncoderSetPipeline(pass, slugPipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, uniformBG_, 0, nullptr);
        wgpuRenderPassEncoderSetBindGroup(pass, 1, textureBG_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0,
            static_cast<uint64_t>(glyphCount_) * 4 * 80);
        wgpuRenderPassEncoderSetIndexBuffer(pass, indexBuffer_, WGPUIndexFormat_Uint32, 0,
            static_cast<uint64_t>(indexCount_) * sizeof(uint32_t));
        wgpuRenderPassEncoderDrawIndexed(pass, indexCount_, 1, 0, 0, 0);

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);
        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
    }

    // ── Blit pipeline ──

    void createBlitPipeline() {
        WGPUDevice device = ctx_.device();

        WGPUBufferDescriptor bufDesc = {};
        bufDesc.size = 16;
        bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        viewUniformBuffer_ = wgpuDeviceCreateBuffer(device, &bufDesc);

        const char* blitSrc = R"(
@group(0) @binding(0) var blitTexture: texture_2d<f32>;
@group(0) @binding(1) var blitSampler: sampler;

struct ViewUniforms {
    offset: vec2f,
    scale: f32,
}
@group(0) @binding(2) var<uniform> view: ViewUniforms;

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
    let centeredUV = uvs[vertexIndex] - 0.5;
    output.uv = centeredUV / view.scale - view.offset * 0.5 + 0.5;
    return output;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    return textureSample(blitTexture, blitSampler, uv);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(blitSrc);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Slug Blit Shader");
        blitShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        WGPUBindGroupLayoutEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Fragment;
        entries[0].texture.sampleType = WGPUTextureSampleType_Float;
        entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].sampler.type = WGPUSamplerBindingType_Filtering;

        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Vertex;
        entries[2].buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 3;
        bglDesc.entries = entries;
        blitBGL_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &blitBGL_;
        WGPUPipelineLayout pl = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = blitShader_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Slug Blit Pipeline");
        pipelineDesc.layout = pl;
        pipelineDesc.vertex.module = blitShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        blitPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pl);

        // Bind group
        WGPUBindGroupEntry bgEntries[3] = {};
        bgEntries[0].binding = 0;
        bgEntries[0].textureView = colorTextureView_;
        bgEntries[1].binding = 1;
        bgEntries[1].sampler = sampler_;
        bgEntries[2].binding = 2;
        bgEntries[2].buffer = viewUniformBuffer_;
        bgEntries[2].size = 16;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = blitBGL_;
        bgDesc.entryCount = 3;
        bgDesc.entries = bgEntries;
        blitBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    void releaseBlitResources() {
        if (blitBindGroup_) { wgpuBindGroupRelease(blitBindGroup_); blitBindGroup_ = nullptr; }
        if (blitBGL_) { wgpuBindGroupLayoutRelease(blitBGL_); blitBGL_ = nullptr; }
        if (blitPipeline_) { wgpuRenderPipelineRelease(blitPipeline_); blitPipeline_ = nullptr; }
        if (blitShader_) { wgpuShaderModuleRelease(blitShader_); blitShader_ = nullptr; }
        if (viewUniformBuffer_) { wgpuBufferRelease(viewUniformBuffer_); viewUniformBuffer_ = nullptr; }
    }
};
