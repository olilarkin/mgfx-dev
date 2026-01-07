//
// Copyright (c) 2024 MGFX Contributors
// WebGPU backend for NanoVG
// Based on nanovg by Mikko Mononen and MetalNanoVG by Olli Wang
//

#ifndef NANOVG_WGPU_H
#define NANOVG_WGPU_H

#include <webgpu/webgpu.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "nanovg.h"

// Create flags
enum NVGcreateFlags {
    NVG_ANTIALIAS = 1 << 0,       // Flag indicating if geometry based anti-aliasing is used
    NVG_STENCIL_STROKES = 1 << 1, // Flag indicating if strokes should be drawn using stencil buffer
    NVG_DEBUG = 1 << 2,           // Flag indicating if debug info should be printed
};

// Creates NanoVG context for WebGPU rendering
NVGcontext* nvgCreateWGPU(WGPUDevice device, WGPUQueue queue, int flags);

// Deletes the WebGPU NanoVG context
void nvgDeleteWGPU(NVGcontext* ctx);

// Sets the surface format (call before first render if not BGRA8Unorm)
void nvgSetSurfaceFormat(NVGcontext* ctx, WGPUTextureFormat format);

// Begins rendering to the specified render pass encoder
void nvgBindRenderPass(NVGcontext* ctx, WGPURenderPassEncoder encoder);

#ifdef __cplusplus
}
#endif

#ifndef NANOVG_WGPU_IMPLEMENTATION
#define NANOVG_WGPU_IMPLEMENTATION

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <vector>
#include <cstring>

// Shader types
enum WGPUNVGshaderType {
    NSVG_SHADER_FILLGRAD,
    NSVG_SHADER_FILLIMG,
    NSVG_SHADER_SIMPLE,
    NSVG_SHADER_IMG,
};

// Uniform data for fragment shader - padded to 256 bytes for dynamic offset alignment
struct WGPUNVGfragUniforms {
    float scissorMat[12];  // 3x4 matrix (padded for alignment)
    float paintMat[12];    // 3x4 matrix (padded for alignment)
    float innerCol[4];
    float outerCol[4];
    float scissorExt[2];
    float scissorScale[2];
    float extent[2];
    float radius;
    float feather;
    float strokeMult;
    float strokeThr;
    int texType;
    int type;
    float padding[20];     // Pad to 256 bytes for WebGPU dynamic offset alignment
};
static_assert(sizeof(WGPUNVGfragUniforms) == 256, "WGPUNVGfragUniforms must be 256 bytes");

// Texture entry
struct WGPUNVGtexture {
    int id;
    WGPUTexture texture;
    WGPUTextureView view;
    WGPUSampler sampler;
    WGPUBindGroup bindGroup;
    int width, height;
    int type;
    int flags;
};

// Draw call
struct WGPUNVGcall {
    int type;
    int image;
    int pathOffset;
    int pathCount;
    int triangleOffset;
    int triangleCount;
    int uniformOffset;
    WGPUNVGfragUniforms uniforms;
    WGPUBlendFactor blendSrcRGB;
    WGPUBlendFactor blendDstRGB;
    WGPUBlendFactor blendSrcAlpha;
    WGPUBlendFactor blendDstAlpha;
};

// Path data
struct WGPUNVGpath {
    int fillOffset;
    int fillCount;
    int strokeOffset;
    int strokeCount;
};

// Context data
struct WGPUNVGcontext {
    WGPUDevice device;
    WGPUQueue queue;
    WGPURenderPassEncoder renderPass;
    WGPUTextureFormat surfaceFormat;

    // Pipelines
    WGPURenderPipeline fillPipeline;
    WGPURenderPipeline strokePipeline;
    WGPURenderPipeline trianglesPipeline;
    WGPURenderPipeline stencilFillPipeline;
    WGPURenderPipeline stencilStrokePipeline;
    WGPURenderPipeline stencilAAFillPipeline;

    // Shader module
    WGPUShaderModule shaderModule;

    // Bind group layouts
    WGPUBindGroupLayout uniformBindGroupLayout;
    WGPUBindGroupLayout textureBindGroupLayout;

    // Pipeline layout
    WGPUPipelineLayout pipelineLayout;

    // Buffers
    WGPUBuffer vertexBuffer;
    WGPUBuffer uniformBuffer;
    size_t vertexBufferSize;
    size_t uniformBufferSize;

    // Bind groups
    WGPUBindGroup uniformBindGroup;
    WGPUBindGroup dummyTextureBindGroup;
    WGPUTexture dummyTexture;
    WGPUTextureView dummyTextureView;
    WGPUSampler dummySampler;

    // Textures
    std::vector<WGPUNVGtexture> textures;
    int textureIdCounter;

    // Call queue
    std::vector<WGPUNVGcall> calls;
    std::vector<WGPUNVGpath> paths;
    std::vector<NVGvertex> verts;
    std::vector<WGPUNVGfragUniforms> uniforms;

    // Viewport
    float viewWidth;
    float viewHeight;
    float devicePixelRatio;

    // Flags
    int flags;
    int edgeAntiAlias;
};

// WGSL Shader code
static const char* wgpuNVGShaderSource = R"(
struct Uniforms {
    viewSize: vec2f,
    padding: vec2f,
}

struct FragUniforms {
    scissorMat: mat3x4f,
    paintMat: mat3x4f,
    innerCol: vec4f,
    outerCol: vec4f,
    scissorExt: vec2f,
    scissorScale: vec2f,
    extent: vec2f,
    radius: f32,
    feather: f32,
    strokeMult: f32,
    strokeThr: f32,
    texType: i32,
    shaderType: i32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var<uniform> fragUniforms: FragUniforms;

@group(1) @binding(0) var textureSampler: sampler;
@group(1) @binding(1) var textureData: texture_2d<f32>;

struct VertexInput {
    @location(0) pos: vec2f,
    @location(1) tcoord: vec2f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) ftcoord: vec2f,
    @location(1) fpos: vec2f,
}

@vertex
fn vs_main(input: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    output.ftcoord = input.tcoord;
    output.fpos = input.pos;
    output.position = vec4f(
        2.0 * input.pos.x / uniforms.viewSize.x - 1.0,
        1.0 - 2.0 * input.pos.y / uniforms.viewSize.y,
        0.0,
        1.0
    );
    return output;
}

fn scissorMask(p: vec2f) -> f32 {
    // Match original NanoVG GL shader scissor calculation
    var sc = abs((fragUniforms.scissorMat * vec3f(p, 1.0)).xy) - fragUniforms.scissorExt;
    sc = vec2f(0.5, 0.5) - sc * fragUniforms.scissorScale;
    return clamp(sc.x, 0.0, 1.0) * clamp(sc.y, 0.0, 1.0);
}

fn strokeMask(ftcoord: vec2f) -> f32 {
    return min(1.0, (1.0 - abs(ftcoord.x * 2.0 - 1.0)) * fragUniforms.strokeMult) * min(1.0, ftcoord.y);
}

fn sdroundrect(pt: vec2f, ext: vec2f, rad: f32) -> f32 {
    let ext2 = ext - vec2f(rad, rad);
    let d = abs(pt) - ext2;
    return min(max(d.x, d.y), 0.0) + length(max(d, vec2f(0.0))) - rad;
}

// Linear to sRGB conversion for correct gamma when outputting to linear framebuffer
fn linearToSrgb(c: f32) -> f32 {
    if (c <= 0.0031308) {
        return c * 12.92;
    } else {
        return 1.055 * pow(c, 1.0 / 2.4) - 0.055;
    }
}

fn linearToSrgbVec4(color: vec4f) -> vec4f {
    return vec4f(linearToSrgb(color.r), linearToSrgb(color.g), linearToSrgb(color.b), color.a);
}

@fragment
fn fs_main(input: VertexOutput) -> @location(0) vec4f {
    var result: vec4f;
    let scissor = scissorMask(input.fpos);

    if (fragUniforms.shaderType == 0) {
        // FILLGRAD - Gradient fill (matches original NanoVG shader)
        let pt = (fragUniforms.paintMat * vec3f(input.fpos, 1.0)).xy;
        let d = clamp((sdroundrect(pt, fragUniforms.extent, fragUniforms.radius) + fragUniforms.feather * 0.5) / fragUniforms.feather, 0.0, 1.0);
        var color = mix(fragUniforms.innerCol, fragUniforms.outerCol, d);
        color *= scissor;
        result = color;
    } else if (fragUniforms.shaderType == 1) {
        // FILLIMG - Image fill
        let pt = (fragUniforms.paintMat * vec3f(input.fpos, 1.0)).xy / fragUniforms.extent;
        var color = textureSample(textureData, textureSampler, pt);
        if (fragUniforms.texType == 1) {
            // Non-premultiplied RGBA - convert to premultiplied
            color = vec4f(color.rgb * color.a, color.a);
        } else if (fragUniforms.texType == 2) {
            // Alpha/grayscale texture - use red channel for all
            color = vec4f(color.r, color.r, color.r, color.r);
        }
        color *= fragUniforms.innerCol;
        color *= scissor;
        result = color;
    } else if (fragUniforms.shaderType == 2) {
        // SIMPLE - Stencil fill
        result = vec4f(1.0, 1.0, 1.0, 1.0);
    } else if (fragUniforms.shaderType == 3) {
        // IMG - Image (for text)
        var color = textureSample(textureData, textureSampler, input.ftcoord);
        if (fragUniforms.texType == 1) {
            // Non-premultiplied RGBA - convert to premultiplied
            color = vec4f(color.rgb * color.a, color.a);
        } else if (fragUniforms.texType == 2) {
            // Alpha/grayscale texture - use red channel for all
            color = vec4f(color.r, color.r, color.r, color.r);
        }
        color *= scissor;
        result = color * fragUniforms.innerCol;
    } else {
        result = vec4f(1.0, 0.0, 1.0, 1.0); // Error color
    }

    return result;
}

@fragment
fn fs_stencil() -> @location(0) vec4f {
    return vec4f(0.0);
}

@fragment
fn fs_aa(input: VertexOutput) -> @location(0) vec4f {
    var result: vec4f;
    let scissor = scissorMask(input.fpos);
    let strokeAlpha = strokeMask(input.ftcoord);

    if (strokeAlpha < fragUniforms.strokeThr) {
        discard;
    }

    if (fragUniforms.shaderType == 0) {
        // FILLGRAD - Gradient fill with anti-aliasing (matches original NanoVG shader)
        let pt = (fragUniforms.paintMat * vec3f(input.fpos, 1.0)).xy;
        let d = clamp((sdroundrect(pt, fragUniforms.extent, fragUniforms.radius) + fragUniforms.feather * 0.5) / fragUniforms.feather, 0.0, 1.0);
        var color = mix(fragUniforms.innerCol, fragUniforms.outerCol, d);
        color *= strokeAlpha * scissor;
        result = color;
    } else if (fragUniforms.shaderType == 1) {
        // FILLIMG - Image fill with anti-aliasing
        let pt = (fragUniforms.paintMat * vec3f(input.fpos, 1.0)).xy / fragUniforms.extent;
        var color = textureSample(textureData, textureSampler, pt);
        if (fragUniforms.texType == 1) {
            // Non-premultiplied RGBA - convert to premultiplied
            color = vec4f(color.rgb * color.a, color.a);
        } else if (fragUniforms.texType == 2) {
            // Alpha/grayscale texture - use red channel for all
            color = vec4f(color.r, color.r, color.r, color.r);
        }
        color *= fragUniforms.innerCol;
        color *= strokeAlpha * scissor;
        result = color;
    } else {
        result = vec4f(1.0, 0.0, 1.0, 1.0);
    }

    return result;
}
)";

// Forward declarations
static int wgpunvg__renderCreate(void* uptr);
static int wgpunvg__renderCreateTexture(void* uptr, int type, int w, int h, int imageFlags, const unsigned char* data);
static int wgpunvg__renderDeleteTexture(void* uptr, int image);
static int wgpunvg__renderUpdateTexture(void* uptr, int image, int x, int y, int w, int h, const unsigned char* data);
static int wgpunvg__renderGetTextureSize(void* uptr, int image, int* w, int* h);
static void wgpunvg__renderViewport(void* uptr, float width, float height, float devicePixelRatio);
static void wgpunvg__renderCancel(void* uptr);
static void wgpunvg__renderFlush(void* uptr);
static void wgpunvg__renderFill(void* uptr, NVGpaint* paint, NVGcompositeOperationState compositeOperation, NVGscissor* scissor, float fringe, const float* bounds, const NVGpath* paths, int npaths);
static void wgpunvg__renderStroke(void* uptr, NVGpaint* paint, NVGcompositeOperationState compositeOperation, NVGscissor* scissor, float fringe, float strokeWidth, const NVGpath* paths, int npaths);
static void wgpunvg__renderTriangles(void* uptr, NVGpaint* paint, NVGcompositeOperationState compositeOperation, NVGscissor* scissor, const NVGvertex* verts, int nverts, float fringe);
static void wgpunvg__renderDelete(void* uptr);

// Helper to create string view
static WGPUStringView toStringView(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

// Convert NVG blend factor to WebGPU
static WGPUBlendFactor wgpunvg__blendFactor(int factor) {
    if (factor == NVG_ZERO) return WGPUBlendFactor_Zero;
    if (factor == NVG_ONE) return WGPUBlendFactor_One;
    if (factor == NVG_SRC_COLOR) return WGPUBlendFactor_Src;
    if (factor == NVG_ONE_MINUS_SRC_COLOR) return WGPUBlendFactor_OneMinusSrc;
    if (factor == NVG_DST_COLOR) return WGPUBlendFactor_Dst;
    if (factor == NVG_ONE_MINUS_DST_COLOR) return WGPUBlendFactor_OneMinusDst;
    if (factor == NVG_SRC_ALPHA) return WGPUBlendFactor_SrcAlpha;
    if (factor == NVG_ONE_MINUS_SRC_ALPHA) return WGPUBlendFactor_OneMinusSrcAlpha;
    if (factor == NVG_DST_ALPHA) return WGPUBlendFactor_DstAlpha;
    if (factor == NVG_ONE_MINUS_DST_ALPHA) return WGPUBlendFactor_OneMinusDstAlpha;
    if (factor == NVG_SRC_ALPHA_SATURATE) return WGPUBlendFactor_SrcAlphaSaturated;
    return WGPUBlendFactor_Zero;
}

// Find texture by id
static WGPUNVGtexture* wgpunvg__findTexture(WGPUNVGcontext* wgpu, int id) {
    for (auto& tex : wgpu->textures) {
        if (tex.id == id) return &tex;
    }
    return nullptr;
}

// Allocate texture
static WGPUNVGtexture* wgpunvg__allocTexture(WGPUNVGcontext* wgpu) {
    // Find free slot
    for (auto& tex : wgpu->textures) {
        if (tex.id == 0) {
            tex.id = ++wgpu->textureIdCounter;
            return &tex;
        }
    }
    // Add new
    wgpu->textures.push_back({});
    wgpu->textures.back().id = ++wgpu->textureIdCounter;
    return &wgpu->textures.back();
}

// Transform matrix operations
static void wgpunvg__xformToMat3x4(float* m3, const float* t) {
    m3[0] = t[0]; m3[1] = t[1]; m3[2] = 0.0f; m3[3] = 0.0f;
    m3[4] = t[2]; m3[5] = t[3]; m3[6] = 0.0f; m3[7] = 0.0f;
    m3[8] = t[4]; m3[9] = t[5]; m3[10] = 1.0f; m3[11] = 0.0f;
}

static int wgpunvg__convertPaint(WGPUNVGcontext* wgpu, WGPUNVGfragUniforms* frag, NVGpaint* paint,
                                  NVGscissor* scissor, float width, float fringe, float strokeThr) {
    memset(frag, 0, sizeof(*frag));

    frag->innerCol[0] = paint->innerColor.r * paint->innerColor.a;
    frag->innerCol[1] = paint->innerColor.g * paint->innerColor.a;
    frag->innerCol[2] = paint->innerColor.b * paint->innerColor.a;
    frag->innerCol[3] = paint->innerColor.a;

    frag->outerCol[0] = paint->outerColor.r * paint->outerColor.a;
    frag->outerCol[1] = paint->outerColor.g * paint->outerColor.a;
    frag->outerCol[2] = paint->outerColor.b * paint->outerColor.a;
    frag->outerCol[3] = paint->outerColor.a;

    if (scissor->extent[0] < -0.5f || scissor->extent[1] < -0.5f) {
        // No scissor
        memset(frag->scissorMat, 0, sizeof(frag->scissorMat));
        frag->scissorExt[0] = 1.0f;
        frag->scissorExt[1] = 1.0f;
        frag->scissorScale[0] = 1.0f;
        frag->scissorScale[1] = 1.0f;
    } else {
        float invxform[6];
        nvgTransformInverse(invxform, scissor->xform);
        wgpunvg__xformToMat3x4(frag->scissorMat, invxform);
        frag->scissorExt[0] = scissor->extent[0];
        frag->scissorExt[1] = scissor->extent[1];
        frag->scissorScale[0] = sqrtf(scissor->xform[0]*scissor->xform[0] + scissor->xform[2]*scissor->xform[2]) / fringe;
        frag->scissorScale[1] = sqrtf(scissor->xform[1]*scissor->xform[1] + scissor->xform[3]*scissor->xform[3]) / fringe;
    }

    frag->extent[0] = paint->extent[0];
    frag->extent[1] = paint->extent[1];
    frag->strokeMult = (width * 0.5f + fringe * 0.5f) / fringe;
    frag->strokeThr = strokeThr;

    if (paint->image != 0) {
        WGPUNVGtexture* tex = wgpunvg__findTexture(wgpu, paint->image);
        if (tex == nullptr) return 0;

        if ((tex->flags & NVG_IMAGE_FLIPY) != 0) {
            float m1[6], m2[6];
            nvgTransformTranslate(m1, 0.0f, frag->extent[1] * 0.5f);
            nvgTransformMultiply(m1, paint->xform);
            nvgTransformScale(m2, 1.0f, -1.0f);
            nvgTransformMultiply(m2, m1);
            nvgTransformTranslate(m1, 0.0f, -frag->extent[1] * 0.5f);
            nvgTransformMultiply(m1, m2);
            nvgTransformInverse(m2, m1);
            wgpunvg__xformToMat3x4(frag->paintMat, m2);
        } else {
            float invxform[6];
            nvgTransformInverse(invxform, paint->xform);
            wgpunvg__xformToMat3x4(frag->paintMat, invxform);
        }

        frag->type = NSVG_SHADER_FILLIMG;

        if (tex->type == NVG_TEXTURE_RGBA) {
            frag->texType = (tex->flags & NVG_IMAGE_PREMULTIPLIED) ? 0 : 1;
        } else {
            frag->texType = 2;  // Alpha texture
        }
    } else {
        frag->type = NSVG_SHADER_FILLGRAD;
        frag->radius = paint->radius;
        frag->feather = paint->feather;
        float invxform[6];
        nvgTransformInverse(invxform, paint->xform);
        wgpunvg__xformToMat3x4(frag->paintMat, invxform);
    }

    return 1;
}

// Create render resources
static int wgpunvg__renderCreate(void* uptr) {
    WGPUNVGcontext* wgpu = (WGPUNVGcontext*)uptr;

    // Create shader module
    WGPUShaderSourceWGSL wgslSource = {};
    wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgslSource.code = toStringView(wgpuNVGShaderSource);

    WGPUShaderModuleDescriptor shaderDesc = {};
    shaderDesc.nextInChain = &wgslSource.chain;
    shaderDesc.label = toStringView("NanoVG Shader");
    wgpu->shaderModule = wgpuDeviceCreateShaderModule(wgpu->device, &shaderDesc);

    // Create bind group layouts
    // Layout 0: Uniforms
    WGPUBindGroupLayoutEntry uniformEntries[2] = {};
    uniformEntries[0].binding = 0;
    uniformEntries[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
    uniformEntries[0].buffer.type = WGPUBufferBindingType_Uniform;
    uniformEntries[0].buffer.minBindingSize = 16;  // viewSize + padding

    uniformEntries[1].binding = 1;
    uniformEntries[1].visibility = WGPUShaderStage_Fragment;
    uniformEntries[1].buffer.type = WGPUBufferBindingType_Uniform;
    uniformEntries[1].buffer.hasDynamicOffset = true;
    uniformEntries[1].buffer.minBindingSize = sizeof(WGPUNVGfragUniforms);

    WGPUBindGroupLayoutDescriptor uniformLayoutDesc = {};
    uniformLayoutDesc.entryCount = 2;
    uniformLayoutDesc.entries = uniformEntries;
    wgpu->uniformBindGroupLayout = wgpuDeviceCreateBindGroupLayout(wgpu->device, &uniformLayoutDesc);

    // Layout 1: Texture
    WGPUBindGroupLayoutEntry textureEntries[2] = {};
    textureEntries[0].binding = 0;
    textureEntries[0].visibility = WGPUShaderStage_Fragment;
    textureEntries[0].sampler.type = WGPUSamplerBindingType_Filtering;

    textureEntries[1].binding = 1;
    textureEntries[1].visibility = WGPUShaderStage_Fragment;
    textureEntries[1].texture.sampleType = WGPUTextureSampleType_Float;
    textureEntries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

    WGPUBindGroupLayoutDescriptor textureLayoutDesc = {};
    textureLayoutDesc.entryCount = 2;
    textureLayoutDesc.entries = textureEntries;
    wgpu->textureBindGroupLayout = wgpuDeviceCreateBindGroupLayout(wgpu->device, &textureLayoutDesc);

    // Pipeline layout
    WGPUBindGroupLayout layouts[2] = { wgpu->uniformBindGroupLayout, wgpu->textureBindGroupLayout };
    WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
    pipelineLayoutDesc.bindGroupLayoutCount = 2;
    pipelineLayoutDesc.bindGroupLayouts = layouts;
    wgpu->pipelineLayout = wgpuDeviceCreatePipelineLayout(wgpu->device, &pipelineLayoutDesc);

    // Create dummy texture for when no texture is bound
    WGPUTextureDescriptor dummyTexDesc = {};
    dummyTexDesc.size = {1, 1, 1};
    dummyTexDesc.format = WGPUTextureFormat_RGBA8Unorm;
    dummyTexDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    dummyTexDesc.dimension = WGPUTextureDimension_2D;
    dummyTexDesc.mipLevelCount = 1;
    dummyTexDesc.sampleCount = 1;
    wgpu->dummyTexture = wgpuDeviceCreateTexture(wgpu->device, &dummyTexDesc);

    WGPUTextureViewDescriptor dummyViewDesc = {};
    dummyViewDesc.format = WGPUTextureFormat_RGBA8Unorm;
    dummyViewDesc.dimension = WGPUTextureViewDimension_2D;
    dummyViewDesc.mipLevelCount = 1;
    dummyViewDesc.arrayLayerCount = 1;
    wgpu->dummyTextureView = wgpuTextureCreateView(wgpu->dummyTexture, &dummyViewDesc);

    WGPUSamplerDescriptor dummySamplerDesc = {};
    dummySamplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
    dummySamplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
    dummySamplerDesc.magFilter = WGPUFilterMode_Linear;
    dummySamplerDesc.minFilter = WGPUFilterMode_Linear;
    dummySamplerDesc.maxAnisotropy = 1;
    wgpu->dummySampler = wgpuDeviceCreateSampler(wgpu->device, &dummySamplerDesc);

    // Create dummy texture bind group
    WGPUBindGroupEntry dummyBindEntries[2] = {};
    dummyBindEntries[0].binding = 0;
    dummyBindEntries[0].sampler = wgpu->dummySampler;
    dummyBindEntries[1].binding = 1;
    dummyBindEntries[1].textureView = wgpu->dummyTextureView;

    WGPUBindGroupDescriptor dummyBindDesc = {};
    dummyBindDesc.layout = wgpu->textureBindGroupLayout;
    dummyBindDesc.entryCount = 2;
    dummyBindDesc.entries = dummyBindEntries;
    wgpu->dummyTextureBindGroup = wgpuDeviceCreateBindGroup(wgpu->device, &dummyBindDesc);

    // Upload white pixel to dummy texture
    uint8_t white[4] = {255, 255, 255, 255};
    WGPUTexelCopyTextureInfo destInfo = {};
    destInfo.texture = wgpu->dummyTexture;
    WGPUTexelCopyBufferLayout layout = {};
    layout.bytesPerRow = 4;
    layout.rowsPerImage = 1;
    WGPUExtent3D extent = {1, 1, 1};
    wgpuQueueWriteTexture(wgpu->queue, &destInfo, white, 4, &layout, &extent);

    // Vertex buffer layout
    WGPUVertexAttribute vertexAttrs[2] = {};
    vertexAttrs[0].format = WGPUVertexFormat_Float32x2;
    vertexAttrs[0].offset = 0;
    vertexAttrs[0].shaderLocation = 0;
    vertexAttrs[1].format = WGPUVertexFormat_Float32x2;
    vertexAttrs[1].offset = sizeof(float) * 2;
    vertexAttrs[1].shaderLocation = 1;

    WGPUVertexBufferLayout vertexLayout = {};
    vertexLayout.arrayStride = sizeof(NVGvertex);
    vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
    vertexLayout.attributeCount = 2;
    vertexLayout.attributes = vertexAttrs;

    // Color target with blending
    WGPUBlendState blendState = {};
    blendState.color.srcFactor = WGPUBlendFactor_One;
    blendState.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    blendState.color.operation = WGPUBlendOperation_Add;
    blendState.alpha.srcFactor = WGPUBlendFactor_One;
    blendState.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    blendState.alpha.operation = WGPUBlendOperation_Add;

    WGPUColorTargetState colorTarget = {};
    colorTarget.format = wgpu->surfaceFormat;
    colorTarget.blend = &blendState;
    colorTarget.writeMask = WGPUColorWriteMask_All;

    WGPUFragmentState fragmentState = {};
    fragmentState.module = wgpu->shaderModule;
    fragmentState.entryPoint = toStringView("fs_main");
    fragmentState.targetCount = 1;
    fragmentState.targets = &colorTarget;

    // Fill pipeline (triangle list for converted triangle fans)
    WGPURenderPipelineDescriptor pipelineDesc = {};
    pipelineDesc.layout = wgpu->pipelineLayout;
    pipelineDesc.vertex.module = wgpu->shaderModule;
    pipelineDesc.vertex.entryPoint = toStringView("vs_main");
    pipelineDesc.vertex.bufferCount = 1;
    pipelineDesc.vertex.buffers = &vertexLayout;
    pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
    pipelineDesc.primitive.cullMode = WGPUCullMode_None;
    pipelineDesc.fragment = &fragmentState;
    pipelineDesc.multisample.count = 1;
    pipelineDesc.multisample.mask = ~0u;

    wgpu->fillPipeline = wgpuDeviceCreateRenderPipeline(wgpu->device, &pipelineDesc);

    // Stroke pipeline with anti-aliasing fragment shader
    WGPUFragmentState strokeFragmentState = fragmentState;
    strokeFragmentState.entryPoint = toStringView("fs_aa");
    pipelineDesc.fragment = &strokeFragmentState;
    pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleStrip;
    wgpu->strokePipeline = wgpuDeviceCreateRenderPipeline(wgpu->device, &pipelineDesc);

    // Triangles pipeline (triangle list topology, uses main fragment shader)
    pipelineDesc.fragment = &fragmentState;  // Use fs_main, not fs_aa
    pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    wgpu->trianglesPipeline = wgpuDeviceCreateRenderPipeline(wgpu->device, &pipelineDesc);

    // Create uniform buffer (will be resized as needed)
    wgpu->uniformBufferSize = 1024 * 1024;  // 1MB initial
    WGPUBufferDescriptor uniformBufDesc = {};
    uniformBufDesc.size = wgpu->uniformBufferSize;
    uniformBufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    wgpu->uniformBuffer = wgpuDeviceCreateBuffer(wgpu->device, &uniformBufDesc);

    // Create vertex buffer (will be resized as needed)
    wgpu->vertexBufferSize = 4 * 1024 * 1024;  // 4MB initial
    WGPUBufferDescriptor vertexBufDesc = {};
    vertexBufDesc.size = wgpu->vertexBufferSize;
    vertexBufDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
    wgpu->vertexBuffer = wgpuDeviceCreateBuffer(wgpu->device, &vertexBufDesc);

    // Create uniform bind group
    WGPUBindGroupEntry uniformBindEntries[2] = {};
    uniformBindEntries[0].binding = 0;
    uniformBindEntries[0].buffer = wgpu->uniformBuffer;
    uniformBindEntries[0].offset = 0;
    uniformBindEntries[0].size = 16;
    uniformBindEntries[1].binding = 1;
    uniformBindEntries[1].buffer = wgpu->uniformBuffer;
    uniformBindEntries[1].offset = 256;  // Start of frag uniforms (will use dynamic offset)
    uniformBindEntries[1].size = sizeof(WGPUNVGfragUniforms);

    WGPUBindGroupDescriptor uniformBindDesc = {};
    uniformBindDesc.layout = wgpu->uniformBindGroupLayout;
    uniformBindDesc.entryCount = 2;
    uniformBindDesc.entries = uniformBindEntries;
    wgpu->uniformBindGroup = wgpuDeviceCreateBindGroup(wgpu->device, &uniformBindDesc);

    return 1;
}

static int wgpunvg__renderCreateTexture(void* uptr, int type, int w, int h, int imageFlags, const unsigned char* data) {
    WGPUNVGcontext* wgpu = (WGPUNVGcontext*)uptr;
    WGPUNVGtexture* tex = wgpunvg__allocTexture(wgpu);
    if (tex == nullptr) return 0;

    tex->width = w;
    tex->height = h;
    tex->type = type;
    tex->flags = imageFlags;

    // Use linear format for all textures - NanoVG expects to work in sRGB space
    // and we pass through colors without conversion
    WGPUTextureFormat format = (type == NVG_TEXTURE_ALPHA) ? WGPUTextureFormat_R8Unorm : WGPUTextureFormat_RGBA8Unorm;

    WGPUTextureDescriptor texDesc = {};
    texDesc.size = {(uint32_t)w, (uint32_t)h, 1};
    texDesc.format = format;
    texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    texDesc.dimension = WGPUTextureDimension_2D;
    texDesc.mipLevelCount = 1;
    texDesc.sampleCount = 1;
    tex->texture = wgpuDeviceCreateTexture(wgpu->device, &texDesc);

    WGPUTextureViewDescriptor viewDesc = {};
    viewDesc.format = format;
    viewDesc.dimension = WGPUTextureViewDimension_2D;
    viewDesc.mipLevelCount = 1;
    viewDesc.arrayLayerCount = 1;
    tex->view = wgpuTextureCreateView(tex->texture, &viewDesc);

    // Create sampler
    WGPUSamplerDescriptor samplerDesc = {};
    if (imageFlags & NVG_IMAGE_REPEATX) {
        samplerDesc.addressModeU = WGPUAddressMode_Repeat;
    } else {
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
    }
    if (imageFlags & NVG_IMAGE_REPEATY) {
        samplerDesc.addressModeV = WGPUAddressMode_Repeat;
    } else {
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
    }
    if (imageFlags & NVG_IMAGE_NEAREST) {
        samplerDesc.magFilter = WGPUFilterMode_Nearest;
        samplerDesc.minFilter = WGPUFilterMode_Nearest;
    } else {
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
    }
    samplerDesc.maxAnisotropy = 1;
    tex->sampler = wgpuDeviceCreateSampler(wgpu->device, &samplerDesc);

    // Create bind group for this texture
    WGPUBindGroupEntry bindEntries[2] = {};
    bindEntries[0].binding = 0;
    bindEntries[0].sampler = tex->sampler;
    bindEntries[1].binding = 1;
    bindEntries[1].textureView = tex->view;

    WGPUBindGroupDescriptor bindDesc = {};
    bindDesc.layout = wgpu->textureBindGroupLayout;
    bindDesc.entryCount = 2;
    bindDesc.entries = bindEntries;
    tex->bindGroup = wgpuDeviceCreateBindGroup(wgpu->device, &bindDesc);

    // Upload data if provided
    if (data != nullptr) {
        int bytesPerPixel = (type == NVG_TEXTURE_ALPHA) ? 1 : 4;
        WGPUTexelCopyTextureInfo destInfo = {};
        destInfo.texture = tex->texture;
        WGPUTexelCopyBufferLayout layout = {};
        layout.bytesPerRow = w * bytesPerPixel;
        layout.rowsPerImage = h;
        WGPUExtent3D extent = {(uint32_t)w, (uint32_t)h, 1};
        wgpuQueueWriteTexture(wgpu->queue, &destInfo, data, w * h * bytesPerPixel, &layout, &extent);
    }

    return tex->id;
}

static int wgpunvg__renderDeleteTexture(void* uptr, int image) {
    WGPUNVGcontext* wgpu = (WGPUNVGcontext*)uptr;
    WGPUNVGtexture* tex = wgpunvg__findTexture(wgpu, image);
    if (tex == nullptr) return 0;

    if (tex->bindGroup) wgpuBindGroupRelease(tex->bindGroup);
    if (tex->sampler) wgpuSamplerRelease(tex->sampler);
    if (tex->view) wgpuTextureViewRelease(tex->view);
    if (tex->texture) wgpuTextureRelease(tex->texture);

    memset(tex, 0, sizeof(*tex));
    return 1;
}

static int wgpunvg__renderUpdateTexture(void* uptr, int image, int x, int y, int w, int h, const unsigned char* data) {
    WGPUNVGcontext* wgpu = (WGPUNVGcontext*)uptr;
    WGPUNVGtexture* tex = wgpunvg__findTexture(wgpu, image);
    if (tex == nullptr) return 0;

    int bytesPerPixel = (tex->type == NVG_TEXTURE_ALPHA) ? 1 : 4;
    int srcStride = tex->width * bytesPerPixel;
    int dstStride = w * bytesPerPixel;

    // Copy sub-region into tightly-packed buffer (WebGPU bytesPerRow must match source stride)
    std::vector<unsigned char> packedData(w * h * bytesPerPixel);
    for (int row = 0; row < h; row++) {
        const unsigned char* srcRow = data + (y + row) * srcStride + x * bytesPerPixel;
        memcpy(&packedData[row * dstStride], srcRow, dstStride);
    }

    WGPUTexelCopyTextureInfo destInfo = {};
    destInfo.texture = tex->texture;
    destInfo.origin = {(uint32_t)x, (uint32_t)y, 0};

    WGPUTexelCopyBufferLayout layout = {};
    layout.bytesPerRow = dstStride;
    layout.rowsPerImage = h;

    WGPUExtent3D extent = {(uint32_t)w, (uint32_t)h, 1};

    wgpuQueueWriteTexture(wgpu->queue, &destInfo, packedData.data(), packedData.size(), &layout, &extent);

    return 1;
}

static int wgpunvg__renderGetTextureSize(void* uptr, int image, int* w, int* h) {
    WGPUNVGcontext* wgpu = (WGPUNVGcontext*)uptr;
    WGPUNVGtexture* tex = wgpunvg__findTexture(wgpu, image);
    if (tex == nullptr) return 0;
    *w = tex->width;
    *h = tex->height;
    return 1;
}

static void wgpunvg__renderViewport(void* uptr, float width, float height, float devicePixelRatio) {
    WGPUNVGcontext* wgpu = (WGPUNVGcontext*)uptr;
    wgpu->viewWidth = width;
    wgpu->viewHeight = height;
    wgpu->devicePixelRatio = devicePixelRatio;
}

static void wgpunvg__renderCancel(void* uptr) {
    WGPUNVGcontext* wgpu = (WGPUNVGcontext*)uptr;
    wgpu->calls.clear();
    wgpu->paths.clear();
    wgpu->verts.clear();
    wgpu->uniforms.clear();
}

static void wgpunvg__renderFlush(void* uptr) {
    WGPUNVGcontext* wgpu = (WGPUNVGcontext*)uptr;

    if (wgpu->calls.empty() || wgpu->renderPass == nullptr) {
        wgpunvg__renderCancel(uptr);
        return;
    }

    // Upload vertices
    if (!wgpu->verts.empty()) {
        size_t vertSize = wgpu->verts.size() * sizeof(NVGvertex);
        if (vertSize > wgpu->vertexBufferSize) {
            // Resize buffer
            if (wgpu->vertexBuffer) wgpuBufferRelease(wgpu->vertexBuffer);
            wgpu->vertexBufferSize = vertSize * 2;
            WGPUBufferDescriptor bufDesc = {};
            bufDesc.size = wgpu->vertexBufferSize;
            bufDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
            wgpu->vertexBuffer = wgpuDeviceCreateBuffer(wgpu->device, &bufDesc);
        }
        wgpuQueueWriteBuffer(wgpu->queue, wgpu->vertexBuffer, 0, wgpu->verts.data(), vertSize);
    }

    // Upload uniforms
    // First 16 bytes: viewSize
    float viewUniforms[4] = { wgpu->viewWidth, wgpu->viewHeight, 0.0f, 0.0f };
    wgpuQueueWriteBuffer(wgpu->queue, wgpu->uniformBuffer, 0, viewUniforms, 16);

    // Fragment uniforms start at offset 256 (aligned)
    if (!wgpu->uniforms.empty()) {
        wgpuQueueWriteBuffer(wgpu->queue, wgpu->uniformBuffer, 256,
                             wgpu->uniforms.data(),
                             wgpu->uniforms.size() * sizeof(WGPUNVGfragUniforms));
    }

    // Execute draw calls
    for (const auto& call : wgpu->calls) {
        WGPUBindGroup texBindGroup = wgpu->dummyTextureBindGroup;
        if (call.image != 0) {
            WGPUNVGtexture* tex = wgpunvg__findTexture(wgpu, call.image);
            if (tex && tex->bindGroup) {
                texBindGroup = tex->bindGroup;
            }
        }

        // Calculate dynamic offset for fragment uniforms
        // Base offset (256) is already in bind group entry, so only add per-call offset
        uint32_t uniformOffset = call.uniformOffset * sizeof(WGPUNVGfragUniforms);

        wgpuRenderPassEncoderSetBindGroup(wgpu->renderPass, 0, wgpu->uniformBindGroup, 1, &uniformOffset);
        wgpuRenderPassEncoderSetBindGroup(wgpu->renderPass, 1, texBindGroup, 0, nullptr);

        if (call.type == 0) {
            // Fill
            wgpuRenderPassEncoderSetPipeline(wgpu->renderPass, wgpu->fillPipeline);
            for (int i = 0; i < call.pathCount; i++) {
                const WGPUNVGpath& path = wgpu->paths[call.pathOffset + i];
                if (path.fillCount > 0) {
                    wgpuRenderPassEncoderSetVertexBuffer(wgpu->renderPass, 0, wgpu->vertexBuffer,
                                                         path.fillOffset * sizeof(NVGvertex),
                                                         path.fillCount * sizeof(NVGvertex));
                    wgpuRenderPassEncoderDraw(wgpu->renderPass, path.fillCount, 1, 0, 0);
                }
            }
        } else if (call.type == 1) {
            // Stroke
            wgpuRenderPassEncoderSetPipeline(wgpu->renderPass, wgpu->strokePipeline);
            for (int i = 0; i < call.pathCount; i++) {
                const WGPUNVGpath& path = wgpu->paths[call.pathOffset + i];
                if (path.strokeCount > 0) {
                    wgpuRenderPassEncoderSetVertexBuffer(wgpu->renderPass, 0, wgpu->vertexBuffer,
                                                         path.strokeOffset * sizeof(NVGvertex),
                                                         path.strokeCount * sizeof(NVGvertex));
                    wgpuRenderPassEncoderDraw(wgpu->renderPass, path.strokeCount, 1, 0, 0);
                }
            }
        } else if (call.type == 2) {
            // Triangles
            wgpuRenderPassEncoderSetPipeline(wgpu->renderPass, wgpu->trianglesPipeline);
            wgpuRenderPassEncoderSetVertexBuffer(wgpu->renderPass, 0, wgpu->vertexBuffer,
                                                 call.triangleOffset * sizeof(NVGvertex),
                                                 call.triangleCount * sizeof(NVGvertex));
            wgpuRenderPassEncoderDraw(wgpu->renderPass, call.triangleCount, 1, 0, 0);
        }
    }

    wgpunvg__renderCancel(uptr);
}

static void wgpunvg__renderFill(void* uptr, NVGpaint* paint, NVGcompositeOperationState compositeOperation,
                                 NVGscissor* scissor, float fringe, const float* bounds, const NVGpath* paths, int npaths) {
    WGPUNVGcontext* wgpu = (WGPUNVGcontext*)uptr;
    (void)bounds;

    WGPUNVGcall call = {};
    call.type = 0;  // Fill
    call.image = paint->image;
    call.pathOffset = (int)wgpu->paths.size();
    call.pathCount = npaths;
    call.blendSrcRGB = wgpunvg__blendFactor(compositeOperation.srcRGB);
    call.blendDstRGB = wgpunvg__blendFactor(compositeOperation.dstRGB);
    call.blendSrcAlpha = wgpunvg__blendFactor(compositeOperation.srcAlpha);
    call.blendDstAlpha = wgpunvg__blendFactor(compositeOperation.dstAlpha);

    // Add paths - convert triangle fans to triangle lists for fills
    for (int i = 0; i < npaths; i++) {
        const NVGpath* path = &paths[i];
        WGPUNVGpath p = {};

        if (path->nfill > 2) {
            // Convert triangle fan to triangle list
            // Fan: v0 (center), v1, v2, v3, ... -> List: (v0,v1,v2), (v0,v2,v3), ...
            p.fillOffset = (int)wgpu->verts.size();
            int numTriangles = path->nfill - 2;
            p.fillCount = numTriangles * 3;
            for (int j = 0; j < numTriangles; j++) {
                wgpu->verts.push_back(path->fill[0]);       // Center vertex
                wgpu->verts.push_back(path->fill[j + 1]);   // Current edge vertex
                wgpu->verts.push_back(path->fill[j + 2]);   // Next edge vertex
            }
        }
        if (path->nstroke > 0) {
            p.strokeOffset = (int)wgpu->verts.size();
            p.strokeCount = path->nstroke;
            wgpu->verts.insert(wgpu->verts.end(), path->stroke, path->stroke + path->nstroke);
        }

        wgpu->paths.push_back(p);
    }

    // Add uniforms
    call.uniformOffset = (int)wgpu->uniforms.size();
    WGPUNVGfragUniforms uniforms;
    wgpunvg__convertPaint(wgpu, &uniforms, paint, scissor, fringe, fringe, -1.0f);
    wgpu->uniforms.push_back(uniforms);

    wgpu->calls.push_back(call);
}

static void wgpunvg__renderStroke(void* uptr, NVGpaint* paint, NVGcompositeOperationState compositeOperation,
                                   NVGscissor* scissor, float fringe, float strokeWidth, const NVGpath* paths, int npaths) {
    WGPUNVGcontext* wgpu = (WGPUNVGcontext*)uptr;

    WGPUNVGcall call = {};
    call.type = 1;  // Stroke
    call.image = paint->image;
    call.pathOffset = (int)wgpu->paths.size();
    call.pathCount = npaths;
    call.blendSrcRGB = wgpunvg__blendFactor(compositeOperation.srcRGB);
    call.blendDstRGB = wgpunvg__blendFactor(compositeOperation.dstRGB);
    call.blendSrcAlpha = wgpunvg__blendFactor(compositeOperation.srcAlpha);
    call.blendDstAlpha = wgpunvg__blendFactor(compositeOperation.dstAlpha);

    // Add paths
    for (int i = 0; i < npaths; i++) {
        const NVGpath* path = &paths[i];
        WGPUNVGpath p = {};

        if (path->nstroke > 0) {
            p.strokeOffset = (int)wgpu->verts.size();
            p.strokeCount = path->nstroke;
            wgpu->verts.insert(wgpu->verts.end(), path->stroke, path->stroke + path->nstroke);
        }

        wgpu->paths.push_back(p);
    }

    // Add uniforms
    call.uniformOffset = (int)wgpu->uniforms.size();
    WGPUNVGfragUniforms uniforms;
    wgpunvg__convertPaint(wgpu, &uniforms, paint, scissor, strokeWidth, fringe, -1.0f);
    wgpu->uniforms.push_back(uniforms);

    wgpu->calls.push_back(call);
}

static void wgpunvg__renderTriangles(void* uptr, NVGpaint* paint, NVGcompositeOperationState compositeOperation,
                                      NVGscissor* scissor, const NVGvertex* verts, int nverts, float fringe) {
    WGPUNVGcontext* wgpu = (WGPUNVGcontext*)uptr;

    WGPUNVGcall call = {};
    call.type = 2;  // Triangles
    call.image = paint->image;
    call.triangleOffset = (int)wgpu->verts.size();
    call.triangleCount = nverts;
    call.blendSrcRGB = wgpunvg__blendFactor(compositeOperation.srcRGB);
    call.blendDstRGB = wgpunvg__blendFactor(compositeOperation.dstRGB);
    call.blendSrcAlpha = wgpunvg__blendFactor(compositeOperation.srcAlpha);
    call.blendDstAlpha = wgpunvg__blendFactor(compositeOperation.dstAlpha);

    // Add vertices
    wgpu->verts.insert(wgpu->verts.end(), verts, verts + nverts);

    // Add uniforms
    call.uniformOffset = (int)wgpu->uniforms.size();
    WGPUNVGfragUniforms uniforms;
    wgpunvg__convertPaint(wgpu, &uniforms, paint, scissor, 1.0f, fringe, -1.0f);
    uniforms.type = NSVG_SHADER_IMG;
    wgpu->uniforms.push_back(uniforms);

    wgpu->calls.push_back(call);
}

static void wgpunvg__renderDelete(void* uptr) {
    WGPUNVGcontext* wgpu = (WGPUNVGcontext*)uptr;

    // Release textures
    for (auto& tex : wgpu->textures) {
        if (tex.bindGroup) wgpuBindGroupRelease(tex.bindGroup);
        if (tex.sampler) wgpuSamplerRelease(tex.sampler);
        if (tex.view) wgpuTextureViewRelease(tex.view);
        if (tex.texture) wgpuTextureRelease(tex.texture);
    }

    // Release pipelines
    if (wgpu->fillPipeline) wgpuRenderPipelineRelease(wgpu->fillPipeline);
    if (wgpu->strokePipeline) wgpuRenderPipelineRelease(wgpu->strokePipeline);
    if (wgpu->trianglesPipeline) wgpuRenderPipelineRelease(wgpu->trianglesPipeline);

    // Release layouts
    if (wgpu->pipelineLayout) wgpuPipelineLayoutRelease(wgpu->pipelineLayout);
    if (wgpu->uniformBindGroupLayout) wgpuBindGroupLayoutRelease(wgpu->uniformBindGroupLayout);
    if (wgpu->textureBindGroupLayout) wgpuBindGroupLayoutRelease(wgpu->textureBindGroupLayout);

    // Release buffers
    if (wgpu->vertexBuffer) wgpuBufferRelease(wgpu->vertexBuffer);
    if (wgpu->uniformBuffer) wgpuBufferRelease(wgpu->uniformBuffer);

    // Release bind groups
    if (wgpu->uniformBindGroup) wgpuBindGroupRelease(wgpu->uniformBindGroup);
    if (wgpu->dummyTextureBindGroup) wgpuBindGroupRelease(wgpu->dummyTextureBindGroup);

    // Release dummy texture resources
    if (wgpu->dummySampler) wgpuSamplerRelease(wgpu->dummySampler);
    if (wgpu->dummyTextureView) wgpuTextureViewRelease(wgpu->dummyTextureView);
    if (wgpu->dummyTexture) wgpuTextureRelease(wgpu->dummyTexture);

    // Release shader
    if (wgpu->shaderModule) wgpuShaderModuleRelease(wgpu->shaderModule);

    delete wgpu;
}

// Public API
NVGcontext* nvgCreateWGPU(WGPUDevice device, WGPUQueue queue, int flags) {
    NVGparams params;
    memset(&params, 0, sizeof(params));

    WGPUNVGcontext* wgpu = new WGPUNVGcontext();
    memset(wgpu, 0, sizeof(*wgpu));
    wgpu->device = device;
    wgpu->queue = queue;
    wgpu->flags = flags;
    wgpu->surfaceFormat = WGPUTextureFormat_BGRA8Unorm;

    params.renderCreate = wgpunvg__renderCreate;
    params.renderCreateTexture = wgpunvg__renderCreateTexture;
    params.renderDeleteTexture = wgpunvg__renderDeleteTexture;
    params.renderUpdateTexture = wgpunvg__renderUpdateTexture;
    params.renderGetTextureSize = wgpunvg__renderGetTextureSize;
    params.renderViewport = wgpunvg__renderViewport;
    params.renderCancel = wgpunvg__renderCancel;
    params.renderFlush = wgpunvg__renderFlush;
    params.renderFill = wgpunvg__renderFill;
    params.renderStroke = wgpunvg__renderStroke;
    params.renderTriangles = wgpunvg__renderTriangles;
    params.renderDelete = wgpunvg__renderDelete;
    params.userPtr = wgpu;
    params.edgeAntiAlias = (flags & NVG_ANTIALIAS) ? 1 : 0;

    wgpu->edgeAntiAlias = params.edgeAntiAlias;

    NVGcontext* ctx = nvgCreateInternal(&params);
    if (ctx == nullptr) {
        delete wgpu;
        return nullptr;
    }

    return ctx;
}

void nvgDeleteWGPU(NVGcontext* ctx) {
    nvgDeleteInternal(ctx);
}

void nvgSetSurfaceFormat(NVGcontext* ctx, WGPUTextureFormat format) {
    NVGparams* params = nvgInternalParams(ctx);
    WGPUNVGcontext* wgpu = (WGPUNVGcontext*)params->userPtr;
    wgpu->surfaceFormat = format;
}

void nvgBindRenderPass(NVGcontext* ctx, WGPURenderPassEncoder encoder) {
    NVGparams* params = nvgInternalParams(ctx);
    WGPUNVGcontext* wgpu = (WGPUNVGcontext*)params->userPtr;
    wgpu->renderPass = encoder;
}

#endif // NANOVG_WGPU_IMPLEMENTATION

#endif // NANOVG_WGPU_H
