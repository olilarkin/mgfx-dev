// lightbulb — slimmed port of Filament SDK's samples/lightbulb.cpp.
//
// Upstream depends on filamentapp's MeshAssimp/Cube/Sphere/IcoSphere helpers
// (and on assimp for OBJ loading) which we don't bundle. This port keeps the
// *light* setup faithful — sun + colored points/spots and the disco-ball mode
// — and substitutes a procedural sphere + ground plane for the assimp-loaded
// mesh.
//
// Toggles via ImGui:
//   - Spotlight ring (5 colored point/spot lights)
//   - Disco ball (rotating ico-sphere of focused spots)
//   - Ground plane (shadow receiver, demonstrates contact shadows)

#include "../common/Sample.h"
#include "../common/Primitives.h"

#include <filament/Color.h>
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

filamat::Package compileLitMaterial(Engine* engine) {
    filamat::MaterialBuilder::init();
    filamat::Package pkg = filamat::MaterialBuilder()
        .name("LightbulbLit")
        .targetApi(filamat::MaterialBuilder::TargetApi::METAL)
        .platform(filamat::MaterialBuilder::Platform::DESKTOP)
        .shading(Shading::LIT)
        .parameter("baseColor", filamat::MaterialBuilder::UniformType::FLOAT3)
        .parameter("metallic", filamat::MaterialBuilder::UniformType::FLOAT)
        .parameter("roughness", filamat::MaterialBuilder::UniformType::FLOAT)
        .material(R"(
            void material(inout MaterialInputs material) {
                prepareMaterial(material);
                material.baseColor.rgb = materialParams.baseColor;
                material.metallic = materialParams.metallic;
                material.roughness = materialParams.roughness;
            }
        )")
        .build(engine->getJobSystem());
    filamat::MaterialBuilder::shutdown();
    return pkg;
}

// Build a renderable from a LitMesh using a single material instance.
// Takes ownership of vbBytes/ibBytes via the buffer descriptors.
Entity makeRenderableFromMesh(Engine* engine, const LitMesh& mesh,
                              MaterialInstance* mi, bool castShadows,
                              bool receiveShadows) {
    auto* vb = VertexBuffer::Builder()
            .vertexCount((uint32_t)mesh.vertices.size())
            .bufferCount(1)
            .attribute(VertexAttribute::POSITION, 0,
                       VertexBuffer::AttributeType::FLOAT3,
                       offsetof(LitVertex, position), sizeof(LitVertex))
            .attribute(VertexAttribute::TANGENTS, 0,
                       VertexBuffer::AttributeType::SHORT4,
                       offsetof(LitVertex, tangents), sizeof(LitVertex))
            .normalized(VertexAttribute::TANGENTS)
            .build(*engine);
    auto* vbBytes = new LitVertex[mesh.vertices.size()];
    std::copy(mesh.vertices.begin(), mesh.vertices.end(), vbBytes);
    vb->setBufferAt(*engine, 0,
        VertexBuffer::BufferDescriptor(vbBytes,
            mesh.vertices.size() * sizeof(LitVertex),
            [](void* p, size_t, void*) { delete[] (LitVertex*)p; }));

    auto* ib = IndexBuffer::Builder()
            .indexCount((uint32_t)mesh.indices.size())
            .bufferType(IndexBuffer::IndexType::USHORT)
            .build(*engine);
    auto* ibBytes = new uint16_t[mesh.indices.size()];
    std::copy(mesh.indices.begin(), mesh.indices.end(), ibBytes);
    ib->setBuffer(*engine,
        IndexBuffer::BufferDescriptor(ibBytes,
            mesh.indices.size() * sizeof(uint16_t),
            [](void* p, size_t, void*) { delete[] (uint16_t*)p; }));

    Entity e = EntityManager::get().create();
    RenderableManager::Builder(1)
            .boundingBox({{-100, -100, -100}, {100, 100, 100}})
            .material(0, mi)
            .geometry(0, RenderableManager::PrimitiveType::TRIANGLES,
                      vb, ib, 0, (uint32_t)mesh.indices.size())
            .culling(true)
            .receiveShadows(receiveShadows)
            .castShadows(castShadows)
            .build(*engine, e);
    return e;
}

struct State {
    Material* mat = nullptr;
    MaterialInstance* sphereMi = nullptr;
    MaterialInstance* planeMi = nullptr;
    Entity sphere;
    Entity plane;

    Entity sun;
    std::vector<Entity> extraLights;     // spotlight ring
    std::vector<Entity> discoLights;     // focused spots in ico-sphere
    Entity discoBallMesh;

    bool moreLights = true;
    bool discoBall = false;
    bool shadowPlane = true;
    float discoAngle = 0.0f;
    double lastTime = 0.0;
};

}  // namespace

SampleRegistration register_lightbulb_sample() {
    auto state = std::make_shared<State>();

    SampleRegistration reg;
    reg.name = "lightbulb";
    reg.description = "PBR sphere lit by sun + colored points/spots (toggleable)";
    reg.registerArgs = [](mgfx::ArgParser&) {};

    reg.create = [state]() -> std::unique_ptr<Sample> {
        auto sample = std::make_unique<Sample>();
        sample->configOverrides.title = "filament_demo · lightbulb";
        sample->configOverrides.iblPrefix = "examples/filament_demo/resources/ibl/ibl";
        sample->configOverrides.iblIntensity = 5000.0f;  // dim — we want the lights to dominate

        sample->setup = [state](Engine* engine, View* view, Scene* scene) {
            // Material shared by sphere + plane.
            filamat::Package pkg = compileLitMaterial(engine);
            state->mat = Material::Builder()
                    .package(pkg.getData(), pkg.getSize())
                    .build(*engine);

            state->sphereMi = state->mat->createInstance();
            state->sphereMi->setParameter("baseColor", RgbType::LINEAR,
                filament::math::float3{ 0.8f, 0.8f, 0.8f });
            state->sphereMi->setParameter("metallic", 0.0f);
            state->sphereMi->setParameter("roughness", 0.5f);

            state->sphere = makeRenderableFromMesh(engine,
                buildSphere(0.5f, 48, 24), state->sphereMi,
                /*castShadows*/ true, /*receiveShadows*/ true);
            scene->addEntity(state->sphere);

            if (state->shadowPlane) {
                state->planeMi = state->mat->createInstance();
                state->planeMi->setParameter("baseColor", RgbType::LINEAR,
                    filament::math::float3{ 0.5f, 0.5f, 0.5f });
                state->planeMi->setParameter("metallic", 0.0f);
                state->planeMi->setParameter("roughness", 1.0f);
                state->plane = makeRenderableFromMesh(engine,
                    buildPlane(5.0f), state->planeMi,
                    /*castShadows*/ false, /*receiveShadows*/ true);
                auto& tcm = engine->getTransformManager();
                tcm.setTransform(tcm.getInstance(state->plane),
                    filament::math::mat4f::translation(filament::math::float3{ 0, -0.55f, 0 }));
                scene->addEntity(state->plane);
            }

            // Sun.
            auto& em = EntityManager::get();
            state->sun = em.create();
            LightManager::Builder(LightManager::Type::SUN)
                    .color(Color::toLinear<ACCURATE>(sRGBColor(0.98f, 0.92f, 0.89f)))
                    .intensity(110000.0f)
                    .direction({ 0.7f, -1.0f, -0.8f })
                    .sunAngularRadius(1.9f)
                    .castShadows(true)
                    .build(*engine, state->sun);
            scene->addEntity(state->sun);
            engine->getLightManager().setShadowOptions(
                engine->getLightManager().getInstance(state->sun),
                { .screenSpaceContactShadows = true });

            view->setAmbientOcclusionOptions({ .enabled = true });
            view->setBloomOptions({ .enabled = true });

            if (state->moreLights) {
                struct LightSpec {
                    LightManager::Type type;
                    filament::math::float3 color;
                    filament::math::float3 position;
                    filament::math::float3 direction;
                    float intensity;
                    float falloff;
                };
                const LightSpec specs[] = {
                    { LightManager::Type::POINT,         {0.98f, 0.92f, 0.89f}, { 0.0f, -0.2f, 0.0f},  {0,0,0}, 1000.0f, 4.0f},
                    { LightManager::Type::FOCUSED_SPOT,  {0.98f, 0.12f, 0.19f}, { 0.6f,  0.6f, 0.0f},  {-1,0,0}, 2000.0f, 4.0f},
                    { LightManager::Type::POINT,         {0.18f, 0.12f, 0.89f}, {-0.6f,  0.3f, 0.0f},  {0,0,0}, 1000.0f, 2.0f},
                    { LightManager::Type::POINT,         {0.88f, 0.82f, 0.29f}, { 0.0f,  1.5f, 0.0f},  {0,0,0}, 1000.0f, 2.0f},
                    { LightManager::Type::FOCUSED_SPOT,  {0.12f, 0.98f, 0.19f}, { 0.0f,  0.6f, 0.0f},  {1,0,0}, 2000.0f, 4.0f},
                };
                for (const auto& s : specs) {
                    Entity e = em.create();
                    LightManager::Builder builder(s.type);
                    builder.color(Color::toLinear<ACCURATE>(sRGBColor(s.color.r, s.color.g, s.color.b)))
                           .intensity(s.intensity, LightManager::EFFICIENCY_LED)
                           .position(s.position)
                           .falloff(s.falloff);
                    if (s.type == LightManager::Type::FOCUSED_SPOT) {
                        builder.direction(s.direction)
                               .spotLightCone((float)(M_PI / 8), (float)((M_PI / 8) * 1.1));
                    }
                    builder.build(*engine, e);
                    scene->addEntity(e);
                    state->extraLights.push_back(e);
                }
            }

            if (state->discoBall) {
                // Ico-sphere of focused spots, parented to a transform we spin.
                // Simple icosahedron vertex set; refine=2 gives 162 verts, here
                // we use the 12 unrefined vertices to keep it cheap.
                static const filament::math::float3 ico[] = {
                    { 0,  1,  0}, { 0, -1,  0},
                    { 1,  0,  0}, {-1,  0,  0},
                    { 0,  0,  1}, { 0,  0, -1},
                    { 0.7236f,  0.4472f,  0.5257f},
                    {-0.7236f,  0.4472f,  0.5257f},
                    { 0.7236f, -0.4472f, -0.5257f},
                    {-0.7236f, -0.4472f, -0.5257f},
                    { 0.2764f,  0.4472f, -0.8506f},
                    {-0.2764f, -0.4472f,  0.8506f},
                };

                Entity discoBallEntity = em.create();
                auto& tcm = engine->getTransformManager();
                tcm.create(discoBallEntity, {},
                    filament::math::mat4f::translation(filament::math::float3{ 0, 2.5f, 0 }));
                auto parent = tcm.getInstance(discoBallEntity);
                state->discoBallMesh = discoBallEntity;

                for (auto& dir : ico) {
                    Entity e = em.create();
                    LightManager::Builder(LightManager::Type::FOCUSED_SPOT)
                            .color(filament::math::float3{ std::abs(dir.x), std::abs(dir.y), std::abs(dir.z) })
                            .intensity(1000.0f, LightManager::EFFICIENCY_HALOGEN)
                            .direction(dir)
                            .spotLightCone(0.0174f * 0.5f, 0.0174f * 2.0f)
                            .falloff(20.0f)
                            .build(*engine, e);
                    tcm.create(e, parent);
                    scene->addEntity(e);
                    state->discoLights.push_back(e);
                }
            }
        };

        sample->cleanup = [state](Engine* engine, View*, Scene*) {
            auto& em = EntityManager::get();

            if (state->sphere) { engine->destroy(state->sphere); em.destroy(state->sphere); }
            if (state->plane)  { engine->destroy(state->plane);  em.destroy(state->plane);  }
            if (state->sphereMi) engine->destroy(state->sphereMi);
            if (state->planeMi)  engine->destroy(state->planeMi);
            if (state->mat)      engine->destroy(state->mat);

            auto destroyLight = [&](Entity e) {
                if (e) {
                    engine->getLightManager().destroy(e);
                    em.destroy(e);
                }
            };
            destroyLight(state->sun);
            for (auto e : state->extraLights) destroyLight(e);
            for (auto e : state->discoLights) destroyLight(e);
            if (state->discoBallMesh) em.destroy(state->discoBallMesh);
        };

        sample->animate = [state](Engine* engine, View*, double now) {
            if (state->discoBallMesh) {
                auto& tcm = engine->getTransformManager();
                if (state->lastTime != 0.0) {
                    state->discoAngle += 0.25f * (float)M_PI * (float)(now - state->lastTime);
                }
                tcm.setTransform(tcm.getInstance(state->discoBallMesh),
                    filament::math::mat4f::translation(filament::math::float3{ 0, 2.5f, 0 }) *
                    filament::math::mat4f::rotation(state->discoAngle,
                        filament::math::float3{ 0.0f, 1.0f, 0.0f }));
            }
            state->lastTime = now;
        };

#ifdef MGFX_HAS_IMGUI
        sample->imgui = [state](Engine*, View*) {
            ImGui::TextWrapped("Toggles take effect on relaunch (Filament objects "
                               "are created in setup()).");
            ImGui::Checkbox("Extra lights", &state->moreLights);
            ImGui::Checkbox("Disco ball",   &state->discoBall);
            ImGui::Checkbox("Ground plane", &state->shadowPlane);
        };
#endif
        return sample;
    };

    return reg;
}

}  // namespace mgfx::filament_demo
