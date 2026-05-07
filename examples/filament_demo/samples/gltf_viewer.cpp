// gltf_viewer — slimmed-down port of Filament's gltf_viewer.cpp (without
// the libviewer asset-tree property panel). Loads a single .glb/.gltf,
// applies IBL, exposes IBL/sun sliders.

#include "../common/Sample.h"

#include <filament/Engine.h>
#include <filament/IndirectLight.h>
#include <filament/LightManager.h>
#include <filament/Scene.h>
#include <filament/View.h>

#include <gltfio/AssetLoader.h>
#include <gltfio/FilamentAsset.h>
#include <gltfio/MaterialProvider.h>
#include <gltfio/ResourceLoader.h>
#include <gltfio/TextureProvider.h>
#include <gltfio/materials/uberarchive.h>

#include <utils/EntityManager.h>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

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
        std::fprintf(stderr, "gltf_viewer: failed to open %s\n", path.c_str());
        return false;
    }
    auto size = f.tellg();
    f.seekg(0);
    out.resize((size_t)size);
    f.read(reinterpret_cast<char*>(out.data()), size);
    return true;
}

struct State {
    // Args (filled by ArgParser).
    std::string gltfPath;
    std::string iblPrefix = "examples/filament_demo/resources/ibl/ibl";

    // Loaded blob (read in create(), used in setup()).
    std::vector<uint8_t> gltfBytes;

    // Filament objects.
    gltfio::MaterialProvider* materials = nullptr;
    gltfio::AssetLoader* assetLoader = nullptr;
    gltfio::FilamentAsset* asset = nullptr;
    gltfio::TextureProvider* stbProvider = nullptr;
    gltfio::TextureProvider* ktx2Provider = nullptr;
    Entity sun = {};

    float sunIntensity = 110000.0f;
    float iblIntensity = 30000.0f;
};

}  // namespace

SampleRegistration register_gltf_viewer_sample() {
    auto state = std::make_shared<State>();

    SampleRegistration reg;
    reg.name = "gltf_viewer";
    reg.description = "PBR glTF + IBL (default: bundled Suzanne)";

    reg.registerArgs = [state](mgfx::ArgParser& p) {
        p.addString("gltf", 'g',
            "Path to .glb/.gltf (default: examples/filament_demo/resources/suzanne/suzanne.glb)",
            &state->gltfPath);
        p.addString("ibl", 'i',
            "IBL prefix; expects <prefix>_{ibl,skybox}.ktx",
            &state->iblPrefix);
    };

    reg.create = [state]() -> std::unique_ptr<Sample> {
        if (state->gltfPath.empty()) {
            state->gltfPath = "examples/filament_demo/resources/suzanne/suzanne.glb";
        }
        if (!readFileToBuffer(state->gltfPath, state->gltfBytes)) {
            std::fprintf(stderr,
                "gltf_viewer: failed to load %s. Tip: gltfio supports "
                "image/jpeg, image/png, image/ktx2 — .basis-only gltfs "
                "render as black silhouettes.\n", state->gltfPath.c_str());
            return nullptr;
        }

        auto sample = std::make_unique<Sample>();
        sample->configOverrides.title = "filament_demo · gltf_viewer";
        sample->configOverrides.iblPrefix = state->iblPrefix;
        sample->configOverrides.iblIntensity = state->iblIntensity;

        sample->setup = [state](Engine* engine, View*, Scene* scene) {
            state->sun = EntityManager::get().create();
            LightManager::Builder(LightManager::Type::SUN)
                .color({1.0f, 0.95f, 0.85f}).intensity(state->sunIntensity)
                .direction({0.6f, -1.0f, -0.8f}).castShadows(false)
                .build(*engine, state->sun);
            scene->addEntity(state->sun);

            state->materials = gltfio::createUbershaderProvider(
                engine, UBERARCHIVE_DEFAULT_DATA, UBERARCHIVE_DEFAULT_SIZE);
            state->assetLoader = gltfio::AssetLoader::create({engine, state->materials});
            state->asset = state->assetLoader->createAsset(
                state->gltfBytes.data(), (uint32_t)state->gltfBytes.size());
            if (!state->asset) {
                std::fprintf(stderr, "gltf_viewer: AssetLoader rejected %s\n",
                             state->gltfPath.c_str());
                return;
            }
            gltfio::ResourceConfiguration rc{
                .engine = engine,
                .gltfPath = state->gltfPath.c_str(),
                .normalizeSkinningWeights = true,
            };
            gltfio::ResourceLoader resourceLoader(rc);
            state->stbProvider = gltfio::createStbProvider(engine);
            state->ktx2Provider = gltfio::createKtx2Provider(engine);
            resourceLoader.addTextureProvider("image/jpeg", state->stbProvider);
            resourceLoader.addTextureProvider("image/png", state->stbProvider);
            resourceLoader.addTextureProvider("image/ktx2", state->ktx2Provider);
            if (!resourceLoader.loadResources(state->asset)) {
                std::fprintf(stderr, "gltf_viewer: resource load failed\n");
                return;
            }
            state->asset->releaseSourceData();
            scene->addEntities(state->asset->getEntities(), state->asset->getEntityCount());
        };

        sample->cleanup = [state](Engine* engine, View*, Scene*) {
            if (state->asset && state->assetLoader) {
                state->assetLoader->destroyAsset(state->asset);
            }
            if (state->assetLoader) gltfio::AssetLoader::destroy(&state->assetLoader);
            if (state->materials) delete state->materials;
            if (state->stbProvider) delete state->stbProvider;
            if (state->ktx2Provider) delete state->ktx2Provider;
            if (state->sun) {
                engine->getLightManager().destroy(state->sun);
                EntityManager::get().destroy(state->sun);
            }
        };

#ifdef MGFX_HAS_IMGUI
        sample->imgui = [state](Engine* engine, View*) {
            if (auto* ibl = FilamentApp::get().getIndirectLight()) {
                if (ImGui::SliderFloat("IBL", &state->iblIntensity,
                                       0.0f, 100000.0f, "%.0f")) {
                    ibl->setIntensity(state->iblIntensity);
                }
            }
            if (state->sun) {
                auto& lm = engine->getLightManager();
                auto inst = lm.getInstance(state->sun);
                if (inst.isValid() &&
                    ImGui::SliderFloat("Sun", &state->sunIntensity,
                                       0.0f, 200000.0f, "%.0f lux")) {
                    lm.setIntensity(inst, state->sunIntensity);
                }
            }
        };
#endif
        return sample;
    };

    return reg;
}

}  // namespace mgfx::filament_demo
