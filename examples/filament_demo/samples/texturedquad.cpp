// texturedquad — port of Filament SDK's samples/texturedquad.cpp.
// Loads a PNG via stb_image, uploads it as an unlit texture, and zooms a
// fullscreen quad in/out via an orthographic camera.
//
// Substitutions vs upstream:
//   - matc-baked bakedTexture package → filamat compiling at runtime
//   - upstream's path: assets/textures/Moss_01/Moss_01_Color.png
//     → modules/filament/third_party/textures/Moss_01/Moss_01_Color.png
//     (relative to the working directory, same convention as other samples)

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
#include <filament/VertexBuffer.h>
#include <filament/View.h>
#include <filament/Viewport.h>

#include <filamat/MaterialBuilder.h>

#include <utils/EntityManager.h>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#include "stb_image.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>

using namespace filament;
using utils::Entity;
using utils::EntityManager;

namespace mgfx::filament_demo {

namespace {

struct Vertex {
    filament::math::float2 position;
    filament::math::float2 uv;
};

constexpr Vertex QUAD_VERTICES[4] = {
    {{-1.0f, -1.0f}, {0.0f, 0.0f}},
    {{ 1.0f, -1.0f}, {1.0f, 0.0f}},
    {{-1.0f,  1.0f}, {0.0f, 1.0f}},
    {{ 1.0f,  1.0f}, {1.0f, 1.0f}},
};

constexpr uint16_t QUAD_INDICES[6] = { 0, 1, 2, 3, 2, 1 };

filamat::Package compileBakedTextureMaterial(Engine* engine) {
    filamat::MaterialBuilder::init();
    filamat::Package pkg = filamat::MaterialBuilder()
        .name("BakedTexture")
        .targetApi(filamat::MaterialBuilder::TargetApi::METAL)
        .platform(filamat::MaterialBuilder::Platform::DESKTOP)
        .shading(Shading::UNLIT)
        .require(VertexAttribute::UV0)
        .parameter("albedo", filamat::MaterialBuilder::SamplerType::SAMPLER_2D)
        .material(R"(
            void material(inout MaterialInputs material) {
                prepareMaterial(material);
                material.baseColor.rgb = texture(materialParams_albedo, getUV0()).rgb;
            }
        )")
        .build(engine->getJobSystem());
    filamat::MaterialBuilder::shutdown();
    return pkg;
}

struct State {
    std::string texturePath = "modules/filament/third_party/textures/Moss_01/Moss_01_Color.png";

    VertexBuffer* vb = nullptr;
    IndexBuffer* ib = nullptr;
    Material* mat = nullptr;
    MaterialInstance* mi = nullptr;
    Skybox* skybox = nullptr;
    Texture* tex = nullptr;
    Entity renderable;
};

}  // namespace

SampleRegistration register_texturedquad_sample() {
    auto state = std::make_shared<State>();

    SampleRegistration reg;
    reg.name = "texturedquad";
    reg.description = "Unlit textured quad zooming in/out (orthographic)";
    reg.registerArgs = [state](mgfx::ArgParser& p) {
        p.addString("texture", '\0',
            "Path to PNG/JPG used by texturedquad. Default: Moss_01_Color.png",
            &state->texturePath);
    };

    reg.create = [state]() -> std::unique_ptr<Sample> {
        auto sample = std::make_unique<Sample>();
        sample->configOverrides.title = "filament_demo · texturedquad";
        sample->configOverrides.iblPrefix = "";
        sample->configOverrides.useOrbitCamera = false;

        sample->setup = [state](Engine* engine, View* view, Scene* scene) {
            // Load texture via stb_image. RGBA8 forced.
            int w = 0, h = 0, n = 0;
            unsigned char* pixels = stbi_load(state->texturePath.c_str(), &w, &h, &n, 4);
            if (!pixels) {
                std::fprintf(stderr,
                    "texturedquad: failed to load %s — check working dir or pass --texture <path>\n",
                    state->texturePath.c_str());
                return;
            }
            Texture::PixelBufferDescriptor buffer(pixels,
                size_t(w * h * 4), Texture::Format::RGBA, Texture::Type::UBYTE,
                (Texture::PixelBufferDescriptor::Callback)&stbi_image_free);
            state->tex = Texture::Builder()
                    .width((uint32_t)w).height((uint32_t)h).levels(1)
                    .sampler(Texture::Sampler::SAMPLER_2D)
                    .format(Texture::InternalFormat::RGBA8)
                    .build(*engine);
            state->tex->setImage(*engine, 0, std::move(buffer));

            state->skybox = Skybox::Builder().color({0.1f, 0.125f, 0.25f, 1.0f}).build(*engine);
            scene->setSkybox(state->skybox);
            view->setPostProcessingEnabled(false);

            static_assert(sizeof(Vertex) == 16, "Strange vertex size.");
            state->vb = VertexBuffer::Builder()
                    .vertexCount(4)
                    .bufferCount(1)
                    .attribute(VertexAttribute::POSITION, 0,
                               VertexBuffer::AttributeType::FLOAT2, 0, 16)
                    .attribute(VertexAttribute::UV0, 0,
                               VertexBuffer::AttributeType::FLOAT2, 8, 16)
                    .build(*engine);
            state->vb->setBufferAt(*engine, 0,
                VertexBuffer::BufferDescriptor(QUAD_VERTICES, 64, nullptr));

            state->ib = IndexBuffer::Builder()
                    .indexCount(6)
                    .bufferType(IndexBuffer::IndexType::USHORT)
                    .build(*engine);
            state->ib->setBuffer(*engine,
                IndexBuffer::BufferDescriptor(QUAD_INDICES, 12, nullptr));

            filamat::Package pkg = compileBakedTextureMaterial(engine);
            state->mat = Material::Builder()
                    .package(pkg.getData(), pkg.getSize())
                    .build(*engine);
            state->mi = state->mat->createInstance();
            TextureSampler sampler(TextureSampler::MinFilter::LINEAR,
                                   TextureSampler::MagFilter::LINEAR);
            state->mi->setParameter("albedo", state->tex, sampler);

            state->renderable = EntityManager::get().create();
            RenderableManager::Builder(1)
                    .boundingBox({{ -1, -1, -1 }, { 1, 1, 1 }})
                    .material(0, state->mi)
                    .geometry(0, RenderableManager::PrimitiveType::TRIANGLES,
                              state->vb, state->ib, 0, 6)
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
            engine->destroy(state->tex);
            engine->destroy(state->vb);
            engine->destroy(state->ib);
        };

        sample->animate = [](Engine*, View* view, double now) {
            const float zoom = 2.0f + 2.0f * std::sin((float)now);
            const float w = (float)view->getViewport().width;
            const float h = (float)view->getViewport().height;
            const float aspect = w / std::max(1.0f, h);
            Camera& cam = const_cast<Camera&>(view->getCamera());
            cam.setProjection(Camera::Projection::ORTHO,
                              -aspect * zoom, aspect * zoom,
                              -zoom, zoom, -1.0f, 1.0f);
        };
        return sample;
    };

    return reg;
}

}  // namespace mgfx::filament_demo
