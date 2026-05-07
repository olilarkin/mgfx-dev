// point_sprites — port of Filament SDK's samples/point_sprites.cpp.
//
// Substitutions vs upstream:
//   - matc-baked pointSprites package → filamat compiling at runtime
//   - image::ImageSampler-built Gaussian splat → inline exp(-r²/σ²) loop
//
// Renders a ring of additive splats with per-point sizes via the CUSTOM0
// vertex attribute, demonstrating Filament's PrimitiveType::POINTS path.

#include "../common/Sample.h"

#include <filament/Camera.h>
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
#include <filament/Viewport.h>

#include <filamat/MaterialBuilder.h>

#include <utils/EntityManager.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

using namespace filament;
using utils::Entity;
using utils::EntityManager;

namespace mgfx::filament_demo {

namespace {

constexpr int NUM_POINTS = 100;
constexpr int TEXTURE_SIZE = 128;
constexpr float MAX_POINT_SIZE = 128.0f;
constexpr float MIN_POINT_SIZE = 12.0f;

struct Vertex {
    filament::math::float2 position;
    uint32_t color;
};

filamat::Package compilePointSpritesMaterial(Engine* engine) {
    filamat::MaterialBuilder::init();
    filamat::Package pkg = filamat::MaterialBuilder()
        .name("PointSprites")
        .targetApi(filamat::MaterialBuilder::TargetApi::METAL)
        .platform(filamat::MaterialBuilder::Platform::DESKTOP)
        .shading(Shading::UNLIT)
        .blending(filamat::MaterialBuilder::BlendingMode::ADD)
        .require(VertexAttribute::CUSTOM0)
        .require(VertexAttribute::COLOR)
        .parameter("fade", filamat::MaterialBuilder::SamplerType::SAMPLER_2D)
        .materialVertex(R"(
            void materialVertex(inout MaterialVertexInputs material) {
                gl_PointSize = getCustom0().r;
            }
        )")
        .material(R"(
            void material(inout MaterialInputs material) {
                prepareMaterial(material);
                float L = texture(materialParams_fade, gl_PointCoord).r;
                material.baseColor = getColor() * vec4(L, L, L, 1);
            }
        )")
        .build(engine->getJobSystem());
    filamat::MaterialBuilder::shutdown();
    return pkg;
}

// Build a Gaussian splat as a single-channel float image. Sigma chosen so
// the splat tapers to ~0 at the texture edge.
std::vector<float> makeSplatTexture(int size) {
    std::vector<float> data((size_t)size * size, 0.0f);
    const float center = (size - 1) * 0.5f;
    const float sigma = size * 0.25f;
    const float twoSigmaSq = 2.0f * sigma * sigma;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float dx = x - center;
            const float dy = y - center;
            const float r2 = dx * dx + dy * dy;
            data[y * size + x] = std::exp(-r2 / twoSigmaSq);
        }
    }
    return data;
}

struct State {
    VertexBuffer* vb = nullptr;
    IndexBuffer* ib = nullptr;
    Material* mat = nullptr;
    MaterialInstance* mi = nullptr;
    Skybox* skybox = nullptr;
    Texture* tex = nullptr;
    Entity renderable;
};

}  // namespace

SampleRegistration register_point_sprites_sample() {
    auto state = std::make_shared<State>();

    SampleRegistration reg;
    reg.name = "point_sprites";
    reg.description = "Additive Gaussian splats via PrimitiveType::POINTS";
    reg.registerArgs = [](mgfx::ArgParser&) {};

    reg.create = [state]() -> std::unique_ptr<Sample> {
        auto sample = std::make_unique<Sample>();
        sample->configOverrides.title = "filament_demo · point_sprites";
        sample->configOverrides.iblPrefix = "";
        sample->configOverrides.useOrbitCamera = false;

        sample->setup = [state](Engine* engine, View*, Scene* scene) {
            auto* splat = new std::vector<float>(makeSplatTexture(TEXTURE_SIZE));
            state->tex = Texture::Builder()
                    .width(TEXTURE_SIZE).height(TEXTURE_SIZE).levels(1)
                    .sampler(Texture::Sampler::SAMPLER_2D)
                    .format(Texture::InternalFormat::R32F)
                    .build(*engine);
            state->tex->setImage(*engine, 0,
                Texture::PixelBufferDescriptor(splat->data(),
                    splat->size() * sizeof(float),
                    Texture::Format::R, Texture::Type::FLOAT,
                    [](void*, size_t, void* user) {
                        delete static_cast<std::vector<float>*>(user);
                    },
                    splat));

            auto* vertices = new Vertex[NUM_POINTS];
            auto* sizes = new float[NUM_POINTS];
            auto* indices = new uint16_t[NUM_POINTS];
            constexpr float dtheta = (float)(M_PI * 2.0 / NUM_POINTS);
            constexpr float dsize = MAX_POINT_SIZE / NUM_POINTS;
            constexpr float dcolor = 256.0f / NUM_POINTS;
            for (int i = 0; i < NUM_POINTS; ++i) {
                const float theta = dtheta * i;
                const uint32_t c = (uint32_t)(dcolor * i);
                vertices[i].position.x = std::cos(theta);
                vertices[i].position.y = std::sin(theta);
                vertices[i].color = 0xff000000u | c | (c << 8u) | (c << 16u);
                sizes[i] = MIN_POINT_SIZE + dsize * i;
                indices[i] = (uint16_t)i;
            }

            state->vb = VertexBuffer::Builder()
                    .vertexCount(NUM_POINTS)
                    .bufferCount(2)
                    .attribute(VertexAttribute::POSITION, 0,
                               VertexBuffer::AttributeType::FLOAT2, 0, sizeof(Vertex))
                    .attribute(VertexAttribute::COLOR, 0,
                               VertexBuffer::AttributeType::UBYTE4,
                               sizeof(filament::math::float2), sizeof(Vertex))
                    .normalized(VertexAttribute::COLOR)
                    .attribute(VertexAttribute::CUSTOM0, 1,
                               VertexBuffer::AttributeType::FLOAT, 0, sizeof(float))
                    .build(*engine);
            state->vb->setBufferAt(*engine, 0,
                VertexBuffer::BufferDescriptor(vertices, NUM_POINTS * sizeof(Vertex),
                    [](void* p, size_t, void*) { delete[] (Vertex*)p; }));
            state->vb->setBufferAt(*engine, 1,
                VertexBuffer::BufferDescriptor(sizes, NUM_POINTS * sizeof(float),
                    [](void* p, size_t, void*) { delete[] (float*)p; }));

            state->ib = IndexBuffer::Builder()
                    .indexCount(NUM_POINTS)
                    .bufferType(IndexBuffer::IndexType::USHORT)
                    .build(*engine);
            state->ib->setBuffer(*engine,
                IndexBuffer::BufferDescriptor(indices, NUM_POINTS * sizeof(uint16_t),
                    [](void* p, size_t, void*) { delete[] (uint16_t*)p; }));

            filamat::Package pkg = compilePointSpritesMaterial(engine);
            state->mat = Material::Builder()
                    .package(pkg.getData(), pkg.getSize())
                    .build(*engine);
            state->mi = state->mat->createInstance();
            state->mi->setParameter("fade", state->tex,
                TextureSampler(TextureSampler::MinFilter::LINEAR,
                               TextureSampler::MagFilter::LINEAR));

            state->renderable = EntityManager::get().create();
            RenderableManager::Builder(1)
                    .boundingBox({{ -1, -1, -1 }, { 1, 1, 1 }})
                    .material(0, state->mi)
                    .geometry(0, RenderableManager::PrimitiveType::POINTS,
                              state->vb, state->ib, 0, NUM_POINTS)
                    .culling(false)
                    .receiveShadows(false)
                    .castShadows(false)
                    .build(*engine, state->renderable);
            scene->addEntity(state->renderable);

            state->skybox = Skybox::Builder().color({0.1f, 0.125f, 0.25f, 1.0f}).build(*engine);
            scene->setSkybox(state->skybox);
        };

        sample->cleanup = [state](Engine* engine, View*, Scene*) {
            engine->destroy(state->renderable);
            EntityManager::get().destroy(state->renderable);
            engine->destroy(state->skybox);
            engine->destroy(state->mi);
            engine->destroy(state->mat);
            engine->destroy(state->tex);
            engine->destroy(state->vb);
            engine->destroy(state->ib);
        };

        sample->animate = [state](Engine* engine, View* view, double now) {
            constexpr float ZOOM = 1.5f;
            const float w = (float)view->getViewport().width;
            const float h = (float)view->getViewport().height;
            const float aspect = w / std::max(1.0f, h);
            Camera& cam = const_cast<Camera&>(view->getCamera());
            cam.setProjection(Camera::Projection::ORTHO,
                              -aspect * ZOOM, aspect * ZOOM,
                              -ZOOM, ZOOM, 0.0f, 1.0f);
            auto& tcm = engine->getTransformManager();
            tcm.setTransform(tcm.getInstance(state->renderable),
                filament::math::mat4f::rotation((float)now,
                    filament::math::float3{ 0.0f, 0.0f, 1.0f }));
        };
        return sample;
    };

    return reg;
}

}  // namespace mgfx::filament_demo
