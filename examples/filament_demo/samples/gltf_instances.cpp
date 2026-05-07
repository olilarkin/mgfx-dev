// gltf_instances — port of Filament SDK's samples/gltf_instances.cpp,
// without libviewer's animation/transform UI.
//
// Demonstrates Filament's instancing API: one parsed asset (=one set of
// VertexBuffers / IndexBuffers / Materials) is shared by many FilamentInstance
// objects, each with its own root transform. Cheap to clone, cheap to layout.
//
// Substitutions vs upstream:
//   - filamentapp/FilamentApp.h → MgfxFilamentApp.h
//   - viewer/ViewerGui dropped — we just lay instances out in a circle and
//     spin them; per-instance animation tracks aren't supported here.

#include "../common/Sample.h"

#include <filament/Engine.h>
#include <filament/IndirectLight.h>
#include <filament/LightManager.h>
#include <filament/Scene.h>
#include <filament/TransformManager.h>
#include <filament/View.h>

#include <gltfio/AssetLoader.h>
#include <gltfio/FilamentAsset.h>
#include <gltfio/FilamentInstance.h>
#include <gltfio/MaterialProvider.h>
#include <gltfio/ResourceLoader.h>
#include <gltfio/TextureProvider.h>
#include <gltfio/materials/uberarchive.h>

#include <utils/EntityManager.h>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace filament;
using utils::Entity;
using utils::EntityManager;

namespace mgfx::filament_demo {

namespace {

bool readFileToBuffer(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) {
        std::fprintf(stderr, "gltf_instances: failed to open %s\n", path.c_str());
        return false;
    }
    auto size = f.tellg();
    f.seekg(0);
    out.resize((size_t)size);
    f.read(reinterpret_cast<char*>(out.data()), size);
    return true;
}

struct State {
    std::string gltfPath;
    int initialInstanceCount = 4;
    int maxInstanceCount = 32;

    std::vector<uint8_t> gltfBytes;
    gltfio::MaterialProvider* materials = nullptr;
    gltfio::AssetLoader* assetLoader = nullptr;
    gltfio::FilamentAsset* asset = nullptr;
    gltfio::TextureProvider* stb = nullptr;
    gltfio::TextureProvider* ktx2 = nullptr;
    std::vector<gltfio::FilamentInstance*> instances;
    Entity sun = {};

    // Cached so animate() and imgui() (which only receive Engine/View) can
    // attach newly-created instances to the scene without main keeping a
    // separate handle.
    Scene* scene = nullptr;

    bool autoAdd = true;
    double lastAddTime = 0.0;
    bool spin = true;
};

void arrangeInCircle(Engine* engine, State& s) {
    auto& tcm = engine->getTransformManager();
    auto extent = s.asset->getBoundingBox().extent();
    const float maxExtent = std::max({ extent.x, extent.y, extent.z });
    // Radius scales with the instance count so the ring doesn't get more
    // cramped as we add. ~maxExtent of clear space per slice.
    const float minSpacing = maxExtent * 1.4f;
    const size_t n = std::max<size_t>(1, s.instances.size());
    const float r = std::max(maxExtent * 2.0f,
                             minSpacing / std::max(0.01f, std::sin((float)M_PI / n)));
    for (size_t i = 0; i < s.instances.size(); ++i) {
        const float theta = (float)i * 2.0f * (float)M_PI / std::max<size_t>(1, s.instances.size());
        auto t = tcm.getInstance(s.instances[i]->getRoot());
        // Place around the +Y axis at radius r so the camera (looking down -Z)
        // sees them spread horizontally.
        tcm.setTransform(t,
            filament::math::mat4f::rotation(theta,
                filament::math::float3{ 0.0f, 1.0f, 0.0f }) *
            filament::math::mat4f::translation(filament::math::float3{ r, 0.0f, 0.0f }));
    }
}

}  // namespace

SampleRegistration register_gltf_instances_sample() {
    auto state = std::make_shared<State>();

    SampleRegistration reg;
    reg.name = "gltf_instances";
    reg.description = "Many cheap clones of one parsed asset via FilamentInstance";

    reg.registerArgs = [state](mgfx::ArgParser& p) {
        p.addString("gltf", 'g',
            "glTF/glb to instance (default: bundled Suzanne)",
            &state->gltfPath);
    };

    reg.create = [state]() -> std::unique_ptr<Sample> {
        if (state->gltfPath.empty()) {
            state->gltfPath = "examples/filament_demo/resources/suzanne/suzanne.glb";
        }
        if (!readFileToBuffer(state->gltfPath, state->gltfBytes)) {
            return nullptr;
        }

        auto sample = std::make_unique<Sample>();
        sample->configOverrides.title = "filament_demo · gltf_instances";
        sample->configOverrides.iblPrefix = "examples/filament_demo/resources/ibl/ibl";
        sample->configOverrides.cameraHomeZ = 16.0f;
        sample->configOverrides.cameraFar = 500.0f;

        sample->setup = [state](Engine* engine, View*, Scene* scene) {
            state->scene = scene;
            state->sun = EntityManager::get().create();
            LightManager::Builder(LightManager::Type::SUN)
                .color({1.0f, 0.95f, 0.85f}).intensity(110000.0f)
                .direction({0.6f, -1.0f, -0.8f}).castShadows(false)
                .build(*engine, state->sun);
            scene->addEntity(state->sun);

            state->materials = gltfio::createUbershaderProvider(
                engine, UBERARCHIVE_DEFAULT_DATA, UBERARCHIVE_DEFAULT_SIZE);
            state->assetLoader = gltfio::AssetLoader::create({engine, state->materials});

            // Pre-allocate a slot per initial instance — gltfio fills these in.
            state->instances.assign(state->initialInstanceCount, nullptr);
            state->asset = state->assetLoader->createInstancedAsset(
                state->gltfBytes.data(), (uint32_t)state->gltfBytes.size(),
                state->instances.data(), state->instances.size());
            if (!state->asset) {
                std::fprintf(stderr, "gltf_instances: AssetLoader rejected %s\n",
                             state->gltfPath.c_str());
                return;
            }

            gltfio::ResourceConfiguration rc{
                .engine = engine,
                .gltfPath = state->gltfPath.c_str(),
                .normalizeSkinningWeights = true,
            };
            gltfio::ResourceLoader resourceLoader(rc);
            state->stb = gltfio::createStbProvider(engine);
            state->ktx2 = gltfio::createKtx2Provider(engine);
            resourceLoader.addTextureProvider("image/jpeg", state->stb);
            resourceLoader.addTextureProvider("image/png", state->stb);
            resourceLoader.addTextureProvider("image/ktx2", state->ktx2);
            if (!resourceLoader.loadResources(state->asset)) {
                std::fprintf(stderr, "gltf_instances: resource load failed\n");
                return;
            }
            // NOT calling releaseSourceData(): we need the source preserved
            // so AssetLoader::createInstance() can spawn additional instances
            // at runtime (gltfio only retains the parser/cgltf data while
            // source data is alive).

            // Add every renderable entity from every instance to the scene.
            for (auto* inst : state->instances) {
                if (!inst) continue;
                scene->addEntities(inst->getEntities(), inst->getEntityCount());
            }
            arrangeInCircle(engine, *state);
        };

        sample->cleanup = [state](Engine* engine, View*, Scene*) {
            if (state->sun) {
                engine->getLightManager().destroy(state->sun);
                EntityManager::get().destroy(state->sun);
            }
            if (state->asset && state->assetLoader) {
                state->assetLoader->destroyAsset(state->asset);
            }
            if (state->assetLoader) gltfio::AssetLoader::destroy(&state->assetLoader);
            if (state->materials) delete state->materials;
            if (state->stb) delete state->stb;
            if (state->ktx2) delete state->ktx2;
        };

        sample->animate = [state](Engine* engine, View*, double now) {
            // Optionally add a new instance every second up to maxInstanceCount.
            if (state->autoAdd && state->asset && state->assetLoader && state->scene) {
                if (now - state->lastAddTime > 1.0 &&
                    (int)state->instances.size() < state->maxInstanceCount) {
                    auto* inst = state->assetLoader->createInstance(state->asset);
                    if (inst) {
                        state->instances.push_back(inst);
                        state->scene->addEntities(inst->getEntities(), inst->getEntityCount());
                        arrangeInCircle(engine, *state);
                    }
                    state->lastAddTime = now;
                }
            }

            if (state->spin) {
                auto& tcm = engine->getTransformManager();
                auto root = state->asset ? state->asset->getRoot() : Entity{};
                if (root) {
                    tcm.setTransform(tcm.getInstance(root),
                        filament::math::mat4f::rotation((float)now * 0.3f,
                            filament::math::float3{ 0.0f, 1.0f, 0.0f }));
                }
            }
        };

#ifdef MGFX_HAS_IMGUI
        sample->imgui = [state](Engine* engine, View*) {
            ImGui::Text("Instances: %zu / %d", state->instances.size(), state->maxInstanceCount);
            ImGui::Checkbox("Auto-add 1 per sec", &state->autoAdd);
            ImGui::Checkbox("Spin", &state->spin);
            ImGui::SliderInt("Cap", &state->maxInstanceCount, 1, 128);
            if (ImGui::Button("Add one") &&
                state->asset && state->assetLoader && state->scene &&
                (int)state->instances.size() < state->maxInstanceCount) {
                if (auto* inst = state->assetLoader->createInstance(state->asset)) {
                    state->instances.push_back(inst);
                    state->scene->addEntities(inst->getEntities(), inst->getEntityCount());
                    arrangeInCircle(engine, *state);
                }
            }
        };
#endif
        return sample;
    };

    return reg;
}

}  // namespace mgfx::filament_demo
