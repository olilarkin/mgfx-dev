// hellopbr — port of Filament SDK's samples/hellopbr.cpp.
//
// Substitutions vs upstream:
//   - filamentapp/FilamentApp.h → MgfxFilamentApp.h
//   - matc-baked aiDefaultMat package → filamat compiling at runtime
//   - upstream loads suzanne.filamesh; we generate a UV sphere procedurally
//     so the sample stays self-contained (no asset pipeline needed).
//   - Sun light is built by MgfxFilamentApp via the IBL preset, so we just
//     tweak it; we don't add another sun.
//
// The point is to show one PBR primitive lit by IBL + a sun, with sliders
// for baseColor / metallic / roughness / reflectance.

#include "../common/Sample.h"
#include "../common/Primitives.h"

#include <filament/Engine.h>
#include <filament/IndexBuffer.h>
#include <filament/IndirectLight.h>
#include <filament/LightManager.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/RenderableManager.h>
#include <filament/Scene.h>
#include <filament/TransformManager.h>
#include <filament/VertexBuffer.h>
#include <filament/View.h>

#include <filamat/MaterialBuilder.h>

#include <utils/EntityManager.h>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

using namespace filament;
using utils::Entity;
using utils::EntityManager;

namespace mgfx::filament_demo {

namespace {

filamat::Package compileAiDefaultMat(Engine* engine) {
    filamat::MaterialBuilder::init();
    filamat::Package pkg = filamat::MaterialBuilder()
        .name("AssimpDefaultMat")
        .targetApi(filamat::MaterialBuilder::TargetApi::METAL)
        .platform(filamat::MaterialBuilder::Platform::DESKTOP)
        .shading(Shading::LIT)
        .parameter("baseColor", filamat::MaterialBuilder::UniformType::FLOAT3)
        .parameter("metallic", filamat::MaterialBuilder::UniformType::FLOAT)
        .parameter("roughness", filamat::MaterialBuilder::UniformType::FLOAT)
        .parameter("reflectance", filamat::MaterialBuilder::UniformType::FLOAT)
        .material(R"(
            void material(inout MaterialInputs material) {
                prepareMaterial(material);
                material.baseColor.rgb = materialParams.baseColor;
                material.metallic = materialParams.metallic;
                material.roughness = materialParams.roughness;
                material.reflectance = materialParams.reflectance;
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
    MaterialInstance* mi = nullptr;
    Entity renderable;

    float baseColor[3] = { 0.8f, 0.8f, 0.8f };
    float metallic = 1.0f;
    float roughness = 0.4f;
    float reflectance = 0.5f;
    bool spin = true;
};

}  // namespace

SampleRegistration register_hellopbr_sample() {
    auto state = std::make_shared<State>();

    SampleRegistration reg;
    reg.name = "hellopbr";
    reg.description = "Single PBR sphere with IBL — sliders for metal/rough/etc";
    reg.registerArgs = [](mgfx::ArgParser&) {};

    reg.create = [state]() -> std::unique_ptr<Sample> {
        auto sample = std::make_unique<Sample>();
        sample->configOverrides.title = "filament_demo · hellopbr";
        sample->configOverrides.iblPrefix = "examples/filament_demo/resources/ibl/ibl";

        sample->setup = [state](Engine* engine, View*, Scene* scene) {
            const LitMesh sphere = buildSphere(1.0f, 64, 32);
            state->vb = VertexBuffer::Builder()
                    .vertexCount((uint32_t)sphere.vertices.size())
                    .bufferCount(1)
                    .attribute(VertexAttribute::POSITION, 0,
                               VertexBuffer::AttributeType::FLOAT3,
                               offsetof(LitVertex, position), sizeof(LitVertex))
                    .attribute(VertexAttribute::TANGENTS, 0,
                               VertexBuffer::AttributeType::SHORT4,
                               offsetof(LitVertex, tangents), sizeof(LitVertex))
                    .normalized(VertexAttribute::TANGENTS)
                    .build(*engine);
            auto* vbBytes = new LitVertex[sphere.vertices.size()];
            std::copy(sphere.vertices.begin(), sphere.vertices.end(), vbBytes);
            state->vb->setBufferAt(*engine, 0,
                VertexBuffer::BufferDescriptor(vbBytes,
                    sphere.vertices.size() * sizeof(LitVertex),
                    [](void* p, size_t, void*) { delete[] (LitVertex*)p; }));

            state->ib = IndexBuffer::Builder()
                    .indexCount((uint32_t)sphere.indices.size())
                    .bufferType(IndexBuffer::IndexType::USHORT)
                    .build(*engine);
            auto* ibBytes = new uint16_t[sphere.indices.size()];
            std::copy(sphere.indices.begin(), sphere.indices.end(), ibBytes);
            state->ib->setBuffer(*engine,
                IndexBuffer::BufferDescriptor(ibBytes,
                    sphere.indices.size() * sizeof(uint16_t),
                    [](void* p, size_t, void*) { delete[] (uint16_t*)p; }));

            filamat::Package pkg = compileAiDefaultMat(engine);
            state->mat = Material::Builder()
                    .package(pkg.getData(), pkg.getSize())
                    .build(*engine);
            state->mi = state->mat->createInstance();
            state->mi->setParameter("baseColor", RgbType::LINEAR,
                filament::math::float3{ state->baseColor[0], state->baseColor[1], state->baseColor[2] });
            state->mi->setParameter("metallic", state->metallic);
            state->mi->setParameter("roughness", state->roughness);
            state->mi->setParameter("reflectance", state->reflectance);

            state->renderable = EntityManager::get().create();
            RenderableManager::Builder(1)
                    .boundingBox({{ -1.0f, -1.0f, -1.0f }, { 1.0f, 1.0f, 1.0f }})
                    .material(0, state->mi)
                    .geometry(0, RenderableManager::PrimitiveType::TRIANGLES,
                              state->vb, state->ib, 0, (uint32_t)sphere.indices.size())
                    .culling(true)
                    .receiveShadows(false)
                    .castShadows(false)
                    .build(*engine, state->renderable);
            scene->addEntity(state->renderable);
        };

        sample->cleanup = [state](Engine* engine, View*, Scene*) {
            engine->destroy(state->renderable);
            EntityManager::get().destroy(state->renderable);
            engine->destroy(state->mi);
            engine->destroy(state->mat);
            engine->destroy(state->vb);
            engine->destroy(state->ib);
        };

        sample->animate = [state](Engine* engine, View*, double now) {
            auto& tcm = engine->getTransformManager();
            auto ti = tcm.getInstance(state->renderable);
            const float angle = state->spin ? (float)now : 0.0f;
            tcm.setTransform(ti,
                filament::math::mat4f::rotation(angle,
                    filament::math::float3{ 0.0f, 1.0f, 0.0f }));
        };

#ifdef MGFX_HAS_IMGUI
        sample->imgui = [state](Engine*, View*) {
            if (ImGui::ColorEdit3("Base color", state->baseColor)) {
                state->mi->setParameter("baseColor", RgbType::LINEAR,
                    filament::math::float3{ state->baseColor[0], state->baseColor[1], state->baseColor[2] });
            }
            if (ImGui::SliderFloat("Metallic", &state->metallic, 0.0f, 1.0f)) {
                state->mi->setParameter("metallic", state->metallic);
            }
            if (ImGui::SliderFloat("Roughness", &state->roughness, 0.0f, 1.0f)) {
                state->mi->setParameter("roughness", state->roughness);
            }
            if (ImGui::SliderFloat("Reflectance", &state->reflectance, 0.0f, 1.0f)) {
                state->mi->setParameter("reflectance", state->reflectance);
            }
            ImGui::Checkbox("Spin", &state->spin);
        };
#endif
        return sample;
    };

    return reg;
}

}  // namespace mgfx::filament_demo
