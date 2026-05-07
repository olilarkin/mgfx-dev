// heightfield — port of Filament SDK's samples/heightfield.cpp.
//
// Generates a 256×256 plane and a 512×512 R8 height texture. Each frame the
// texture is repopulated from stb_perlin (perlin / ridge / fbm / turbulence)
// and the material's vertex stage displaces +Y by the texture sample.
//
// Substitutions vs upstream:
//   - matc-baked heightfield package → filamat compiling at runtime
//   - JobSystem parallel_for noise generation → single-threaded loop (the
//     wrapper hands rendering to Filament's render thread; populating a 512²
//     texture with stb_perlin is fast enough on one core)
//   - Drops the R32F / RGB8 texture-format toggle and sub-region update —
//     those were upstream's plumbing tests, not what makes this look cool.

#include "../common/Sample.h"

#include <filament/Engine.h>
#include <filament/IndexBuffer.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/RenderableManager.h>
#include <filament/Scene.h>
#include <filament/Skybox.h>
#include <filament/Texture.h>
#include <filament/TextureSampler.h>
#include <filament/TransformManager.h>
#include <filament/VertexBuffer.h>
#include <filament/View.h>

#include <filamat/MaterialBuilder.h>

#include <utils/EntityManager.h>

#define STB_PERLIN_IMPLEMENTATION
#include "stb_perlin.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>

using namespace filament;
using utils::Entity;
using utils::EntityManager;

namespace mgfx::filament_demo {

namespace {

constexpr int TEXTURE_SIZE = 512;
constexpr int GRID_SIZE = 256;  // vertex grid (GRID_SIZE × GRID_SIZE)

struct Vertex {
    filament::math::float3 position;
    filament::math::float2 uv;
};

// filamat::Package's copy ctor is deleted, so we can't return-by-value cleanly
// from a helper. The caller passes a Package&& slot we move into.
void compileHeightfieldMaterial(Engine* engine, filamat::Package& outPkg) {
    filamat::MaterialBuilder::init();
    outPkg = filamat::MaterialBuilder()
        .name("Heightfield")
        .targetApi(filamat::MaterialBuilder::TargetApi::METAL)
        .platform(filamat::MaterialBuilder::Platform::DESKTOP)
        .shading(Shading::UNLIT)
        .doubleSided(true)
        .require(VertexAttribute::UV0)
        .parameter("height", filamat::MaterialBuilder::SamplerType::SAMPLER_2D)
        .variable(filamat::MaterialBuilder::Variable::CUSTOM0, "color")
        .materialVertex(R"(
            // h is in [0,1]; remap to [-0.4, 0.4] so the heightfield sits
            // symmetrically around y=0 (the orbit-camera target). Without this
            // the surface would clip the upper half of the frame.
            void materialVertex(inout MaterialVertexInputs material) {
                float h = texture(materialParams_height, material.uv0).r;
                material.worldPosition.y = (h - 0.5) * 0.8 - getWorldOffset().y;
                material.color.r = h;
            }
        )")
        .material(R"(
            // Gradient ramp: deep blue valleys → green slopes → snow peaks.
            void material(inout MaterialInputs material) {
                prepareMaterial(material);
                float h = variable_color.r;
                vec3 deep  = vec3(0.04, 0.08, 0.20);
                vec3 mid   = vec3(0.10, 0.45, 0.18);
                vec3 high  = vec3(0.95, 0.95, 0.98);
                vec3 c = mix(deep, mid, smoothstep(0.30, 0.55, h));
                c      = mix(c,    high, smoothstep(0.60, 0.85, h));
                material.baseColor.rgb = c;
            }
        )")
        .build(engine->getJobSystem());
    filamat::MaterialBuilder::shutdown();
}

enum NoiseType { PERLIN = 0, RIDGE = 1, FBM = 2, TURBULENCE = 3 };

struct State {
    Skybox* skybox = nullptr;
    VertexBuffer* vb = nullptr;
    IndexBuffer* ib = nullptr;
    Material* mat = nullptr;
    MaterialInstance* mi = nullptr;
    Texture* heightTex = nullptr;
    Entity renderable;

    int noiseType = (int)RIDGE;
    float lacunarity = 2.0f;
    float gain = 0.5f;
    int octaves = 4;
    float speed = 0.3f;
};

inline uint8_t packUnorm8(float f) {
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    return (uint8_t)(f * 255.0f + 0.5f);
}

void populateHeightTexture(Engine* engine, Texture* tex, double now, State& s) {
    constexpr int N = TEXTURE_SIZE;
    auto* image = (uint8_t*)std::malloc(N * N);
    const float t = (float)(now * s.speed);

    for (int r = 0; r < N; ++r) {
        const float y = (float)r / N;
        for (int c = 0; c < N; ++c) {
            const float x = (float)c / N;
            float v = 0.0f;
            switch (s.noiseType) {
                case PERLIN:
                    v = stb_perlin_noise3(x * 4.0f, y * 4.0f, t, 0, 0, 0);
                    break;
                case RIDGE:
                    v = stb_perlin_ridge_noise3(x * 4.0f, y * 4.0f, t,
                            s.lacunarity, s.gain, 1.0f, s.octaves);
                    break;
                case FBM:
                    v = stb_perlin_fbm_noise3(x * 4.0f, y * 4.0f, t,
                            s.lacunarity, s.gain, s.octaves);
                    break;
                case TURBULENCE:
                    v = stb_perlin_turbulence_noise3(x * 4.0f, y * 4.0f, t,
                            s.lacunarity, s.gain, s.octaves);
                    break;
            }
            // Most of these noise functions return values around [-1, 1] or
            // [0, 1.5]; remap to [0, 1] for unorm8 packing.
            v = 0.5f + 0.5f * v;
            image[r * N + c] = packUnorm8(v);
        }
    }

    Texture::PixelBufferDescriptor pixels(image, (size_t)N * N,
            Texture::Format::R, Texture::Type::UBYTE,
            [](void* p, size_t, void*) { std::free(p); });
    tex->setImage(*engine, 0, std::move(pixels));
}

}  // namespace

SampleRegistration register_heightfield_sample() {
    auto state = std::make_shared<State>();

    SampleRegistration reg;
    reg.name = "heightfield";
    reg.description = "Animated stb_perlin heightmap displaced in vertex shader";
    reg.registerArgs = [](mgfx::ArgParser&) {};

    reg.create = [state]() -> std::unique_ptr<Sample> {
        auto sample = std::make_unique<Sample>();
        sample->configOverrides.title = "filament_demo · heightfield";
        sample->configOverrides.iblPrefix = "";  // bare skybox color
        // Camera lives slightly above the ground plane and angled in for a
        // landscape-like view of the [-1,1] terrain.
        sample->configOverrides.cameraHomeY = 0.8f;
        sample->configOverrides.cameraHomeZ = 2.2f;

        sample->setup = [state](Engine* engine, View* view, Scene* scene) {
            state->skybox = Skybox::Builder().color({0.03f, 0.04f, 0.36f, 1.0f}).build(*engine);
            scene->setSkybox(state->skybox);
            view->setPostProcessingEnabled(false);

            state->heightTex = Texture::Builder()
                    .width(TEXTURE_SIZE).height(TEXTURE_SIZE).levels(1)
                    .sampler(Texture::Sampler::SAMPLER_2D)
                    .format(Texture::InternalFormat::R8)
                    .build(*engine);

            // Vertex grid in XZ plane, range [-1, 1].
            const int N = GRID_SIZE;
            auto* vertices = new Vertex[N * N];
            for (int r = 0; r < N; ++r) {
                for (int c = 0; c < N; ++c) {
                    const float x = (float)c / (N - 1) * 2.0f - 1.0f;
                    const float z = (float)r / (N - 1) * 2.0f - 1.0f;
                    vertices[r * N + c].position = { x, 0.0f, z };
                    vertices[r * N + c].uv = { (float)c / (N - 1), (float)r / (N - 1) };
                }
            }
            const int indexCount = (N - 1) * (N - 1) * 6;
            auto* indices = new uint16_t[indexCount];
            int i = 0;
            for (int r = 0; r < N - 1; ++r) {
                for (int c = 0; c < N - 1; ++c) {
                    const uint16_t q = (uint16_t)(r * N + c);
                    indices[i++] = q;
                    indices[i++] = q + 1;
                    indices[i++] = (uint16_t)(q + N);
                    indices[i++] = (uint16_t)(q + N + 1);
                    indices[i++] = (uint16_t)(q + N);
                    indices[i++] = q + 1;
                }
            }

            state->vb = VertexBuffer::Builder()
                    .vertexCount(N * N)
                    .bufferCount(1)
                    .attribute(VertexAttribute::POSITION, 0,
                               VertexBuffer::AttributeType::FLOAT3, 0, sizeof(Vertex))
                    .attribute(VertexAttribute::UV0, 0,
                               VertexBuffer::AttributeType::FLOAT2, 12, sizeof(Vertex))
                    .build(*engine);
            state->vb->setBufferAt(*engine, 0,
                VertexBuffer::BufferDescriptor(vertices, sizeof(Vertex) * N * N,
                    [](void* p, size_t, void*) { delete[] (Vertex*)p; }));

            state->ib = IndexBuffer::Builder()
                    .indexCount(indexCount)
                    .bufferType(IndexBuffer::IndexType::USHORT)
                    .build(*engine);
            state->ib->setBuffer(*engine,
                IndexBuffer::BufferDescriptor(indices, sizeof(uint16_t) * indexCount,
                    [](void* p, size_t, void*) { delete[] (uint16_t*)p; }));

            filamat::Package pkg;
            compileHeightfieldMaterial(engine, pkg);
            state->mat = Material::Builder()
                    .package(pkg.getData(), pkg.getSize())
                    .build(*engine);
            state->mi = state->mat->createInstance();
            state->mi->setParameter("height", state->heightTex,
                TextureSampler(TextureSampler::MinFilter::LINEAR,
                               TextureSampler::MagFilter::LINEAR));

            state->renderable = EntityManager::get().create();
            RenderableManager::Builder(1)
                    .boundingBox({{0, 0, 0}, {1, 0.5f, 1}})  // half-extents after centering
                    .material(0, state->mi)
                    .geometry(0, RenderableManager::PrimitiveType::TRIANGLES,
                              state->vb, state->ib, 0, indexCount)
                    .culling(false)
                    .receiveShadows(false)
                    .castShadows(false)
                    .build(*engine, state->renderable);
            scene->addEntity(state->renderable);
        };

        sample->cleanup = [state](Engine* engine, View*, Scene*) {
            engine->destroy(state->renderable);
            EntityManager::get().destroy(state->renderable);
            engine->destroy(state->skybox);
            engine->destroy(state->mi);
            engine->destroy(state->mat);
            engine->destroy(state->heightTex);
            engine->destroy(state->vb);
            engine->destroy(state->ib);
        };

        sample->animate = [state](Engine* engine, View*, double now) {
            populateHeightTexture(engine, state->heightTex, now, *state);
        };

#ifdef MGFX_HAS_IMGUI
        sample->imgui = [state](Engine*, View*) {
            ImGui::Combo("Noise", &state->noiseType,
                "perlin\0ridge\0fbm\0turbulence\0\0");
            if (state->noiseType != PERLIN) {
                ImGui::SliderFloat("Lacunarity", &state->lacunarity, 0.0f, 5.0f);
                ImGui::SliderFloat("Gain", &state->gain, 0.0f, 1.0f);
                ImGui::SliderInt("Octaves", &state->octaves, 1, 10);
            }
            ImGui::SliderFloat("Speed", &state->speed, 0.0f, 5.0f);
        };
#endif
        return sample;
    };

    return reg;
}

}  // namespace mgfx::filament_demo
