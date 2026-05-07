// hellotriangle — port of Filament SDK's samples/hellotriangle.cpp.
// Substitutions vs upstream:
//   - filamentapp/FilamentApp.h → MgfxFilamentApp.h
//   - matc-baked RESOURCES_BAKEDCOLOR_DATA → filamat compiling at runtime
//   - useOrbitCamera = false (sample drives its own orthographic camera)

#include "../common/Sample.h"

#include <filament/Camera.h>
#include <filament/Engine.h>
#include <filament/IndexBuffer.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/RenderableManager.h>
#include <filament/Scene.h>
#include <filament/Skybox.h>
#include <filament/TransformManager.h>
#include <filament/VertexBuffer.h>
#include <filament/View.h>
#include <filament/Viewport.h>

#include <filamat/MaterialBuilder.h>

#include <utils/EntityManager.h>

#include <cmath>
#include <cstdint>
#include <memory>

using namespace filament;
using utils::Entity;
using utils::EntityManager;

namespace mgfx::filament_demo {

namespace {

struct Vertex {
    filament::math::float2 position;
    uint32_t color;
};

const Vertex TRIANGLE_VERTICES[3] = {
    {{1.0f, 0.0f}, 0xffff0000u},
    {{(float)std::cos(M_PI * 2.0 / 3.0), (float)std::sin(M_PI * 2.0 / 3.0)}, 0xff00ff00u},
    {{(float)std::cos(M_PI * 4.0 / 3.0), (float)std::sin(M_PI * 4.0 / 3.0)}, 0xff0000ffu},
};

constexpr uint16_t TRIANGLE_INDICES[3] = { 0, 1, 2 };

// Equivalent of Filament's `samples/materials/bakedColor.mat`, compiled at
// runtime via filamat. Reads the per-vertex COLOR attribute (interpolated)
// and writes it to baseColor.
filamat::Package compileBakedColorMaterial(Engine* engine) {
    filamat::MaterialBuilder::init();
    filamat::Package pkg = filamat::MaterialBuilder()
        .name("bakedColor")
        .targetApi(filamat::MaterialBuilder::TargetApi::METAL)
        .platform(filamat::MaterialBuilder::Platform::DESKTOP)
        .shading(Shading::UNLIT)
        .require(VertexAttribute::COLOR)
        .material(R"(
            void material(inout MaterialInputs material) {
                prepareMaterial(material);
                material.baseColor = vec4(getColor().rgb, 1.0);
            }
        )")
        .build(engine->getJobSystem());
    filamat::MaterialBuilder::shutdown();
    return pkg;
}

struct State {
    VertexBuffer* vb = nullptr;
    IndexBuffer* ib = nullptr;
    Material* mat = nullptr;
    Skybox* skybox = nullptr;
    Entity renderable;
};

}  // namespace

SampleRegistration register_hellotriangle_sample() {
    auto state = std::make_shared<State>();

    SampleRegistration reg;
    reg.name = "hellotriangle";
    reg.description = "Spinning RGB triangle, runtime-compiled unlit material";

    reg.registerArgs = [](mgfx::ArgParser&) {};  // no flags

    reg.create = [state]() -> std::unique_ptr<Sample> {
        auto sample = std::make_unique<Sample>();
        sample->configOverrides.title = "filament_demo · hellotriangle";
        sample->configOverrides.iblPrefix = "";  // No IBL — sample uses a flat skybox.
        sample->configOverrides.useOrbitCamera = false;

        sample->setup = [state](Engine* engine, View* view, Scene* scene) {
            state->skybox = Skybox::Builder().color({0.1f, 0.125f, 0.25f, 1.0f}).build(*engine);
            scene->setSkybox(state->skybox);
            view->setPostProcessingEnabled(false);

            static_assert(sizeof(Vertex) == 12, "Strange vertex size.");
            state->vb = VertexBuffer::Builder()
                    .vertexCount(3)
                    .bufferCount(1)
                    .attribute(VertexAttribute::POSITION, 0, VertexBuffer::AttributeType::FLOAT2, 0, 12)
                    .attribute(VertexAttribute::COLOR, 0, VertexBuffer::AttributeType::UBYTE4, 8, 12)
                    .normalized(VertexAttribute::COLOR)
                    .build(*engine);
            state->vb->setBufferAt(*engine, 0,
                VertexBuffer::BufferDescriptor(TRIANGLE_VERTICES, 36, nullptr));

            state->ib = IndexBuffer::Builder()
                    .indexCount(3)
                    .bufferType(IndexBuffer::IndexType::USHORT)
                    .build(*engine);
            state->ib->setBuffer(*engine,
                IndexBuffer::BufferDescriptor(TRIANGLE_INDICES, 6, nullptr));

            filamat::Package pkg = compileBakedColorMaterial(engine);
            state->mat = Material::Builder()
                    .package(pkg.getData(), pkg.getSize())
                    .build(*engine);

            state->renderable = EntityManager::get().create();
            RenderableManager::Builder(1)
                    .boundingBox({{ -1.0f, -1.0f, -1.0f }, { 1.0f, 1.0f, 1.0f }})
                    .material(0, state->mat->getDefaultInstance())
                    .geometry(0, RenderableManager::PrimitiveType::TRIANGLES,
                              state->vb, state->ib, 0, 3)
                    .culling(false)
                    .receiveShadows(false)
                    .castShadows(false)
                    .build(*engine, state->renderable);
            scene->addEntity(state->renderable);
        };

        sample->cleanup = [state](Engine* engine, View*, Scene*) {
            engine->destroy(state->skybox);
            engine->destroy(state->renderable);
            engine->destroy(state->mat);
            engine->destroy(state->vb);
            engine->destroy(state->ib);
        };

        sample->animate = [state](Engine* engine, View* view, double now) {
            Camera& cam = const_cast<Camera&>(view->getCamera());
            constexpr float ZOOM = 1.5f;
            const float w = (float)view->getViewport().width;
            const float h = (float)view->getViewport().height;
            const float aspect = w / std::max(1.0f, h);
            cam.setProjection(Camera::Projection::ORTHO,
                              -aspect * ZOOM, aspect * ZOOM,
                              -ZOOM, ZOOM, 0.0f, 1.0f);

            auto& tcm = engine->getTransformManager();
            tcm.setTransform(tcm.getInstance(state->renderable),
                filament::math::mat4f::rotation((float)now,
                    filament::math::float3{0.0f, 0.0f, 1.0f}));
        };

        return sample;
    };

    return reg;
}

}  // namespace mgfx::filament_demo
