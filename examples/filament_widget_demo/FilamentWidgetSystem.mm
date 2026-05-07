#include "FilamentWidgetSystem.h"

#ifdef __APPLE__

#include "mgfx.h"

#include <filamat/MaterialBuilder.h>
#include <filament/MaterialEnums.h>
#include <filament/Viewport.h>
#include <image/Ktx1Bundle.h>
#include <ktxreader/Ktx1Reader.h>
#include <utils/EntityManager.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <vector>

using namespace filament;
using utils::Entity;
using utils::EntityManager;

namespace mgfx::filament_widget {

namespace {

bool readFileToBuffer(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    auto size = f.tellg();
    f.seekg(0);
    out.resize((size_t)size);
    f.read(reinterpret_cast<char*>(out.data()), size);
    return true;
}

image::Ktx1Bundle* loadKtx(const std::string& path) {
    std::vector<uint8_t> bytes;
    if (!readFileToBuffer(path, bytes)) return nullptr;
    return new image::Ktx1Bundle(bytes.data(), (uint32_t)bytes.size());
}

}  // namespace

FilamentWidgetSystem::FilamentWidgetSystem(mgfx::Window* window,
                                           const std::string& iblPrefix,
                                           float iblIntensity)
        : mWindow(window), mIblIntensity(iblIntensity) {
    mEngine = Engine::Builder().backend(Engine::Backend::METAL).build();
    if (!mEngine) {
        std::fprintf(stderr, "FilamentWidgetSystem: Engine creation failed\n");
        return;
    }

    compileSphereMaterial();
    loadIbl(iblPrefix, iblIntensity);

    mSunEntity = EntityManager::get().create();
    LightManager::Builder(LightManager::Type::DIRECTIONAL)
        .color({mSunColor.x, mSunColor.y, mSunColor.z})
        .intensity(mSunIntensity)
        .direction(mSunDir)
        .castShadows(false)
        .build(*mEngine, mSunEntity);

    mWindow->setRawWgpuRenderCallback([this](WGPUTextureView, WGPUCommandEncoder) {
        for (Slot* s : mActiveThisFrame) {
            if (s && s->bridge) s->bridge->endAccess();
        }
        mActiveThisFrame.clear();
    });
}

FilamentWidgetSystem::~FilamentWidgetSystem() {
    if (!mEngine) return;
    if (mSunEntity) {
        mEngine->destroy(mSunEntity);
        EntityManager::get().destroy(mSunEntity);
    }
    if (mIndirectLight) mEngine->destroy(mIndirectLight);
    if (mSkybox) mEngine->destroy(mSkybox);
    if (mSphereMaterial) mEngine->destroy(mSphereMaterial);
    Engine::destroy(&mEngine);
}

void FilamentWidgetSystem::loadIbl(const std::string& prefix, float intensity) {
    if (prefix.empty()) return;
    image::Ktx1Bundle* iblKtx = loadKtx(prefix + "_ibl.ktx");
    image::Ktx1Bundle* skyKtx = loadKtx(prefix + "_skybox.ktx");
    if (!iblKtx || !skyKtx) {
        std::fprintf(stderr,
            "FilamentWidgetSystem: IBL not found at '%s_{ibl,skybox}.ktx'\n",
            prefix.c_str());
        delete iblKtx;
        delete skyKtx;
        return;
    }
    filament::math::float3 shBands[9] = {};
    bool hasSh = iblKtx->getSphericalHarmonics(shBands);
    Texture* iblTex = ktxreader::Ktx1Reader::createTexture(mEngine, iblKtx, false);
    Texture* skyTex = ktxreader::Ktx1Reader::createTexture(mEngine, skyKtx, false);
    auto b = IndirectLight::Builder().reflections(iblTex).intensity(intensity);
    if (hasSh) b.irradiance(3, shBands);
    mIndirectLight = b.build(*mEngine);
    mSkybox = Skybox::Builder().environment(skyTex).build(*mEngine);
}

void FilamentWidgetSystem::compileSphereMaterial() {
    filamat::MaterialBuilder::init();
    filamat::Package pkg = filamat::MaterialBuilder()
        .name("PBRKnob")
        .targetApi(filamat::MaterialBuilder::TargetApi::METAL)
        .platform(filamat::MaterialBuilder::Platform::DESKTOP)
        .shading(Shading::LIT)
        .require(VertexAttribute::TANGENTS)
        .parameter("baseColor", filamat::MaterialBuilder::UniformType::FLOAT4)
        .parameter("roughness", filamat::MaterialBuilder::UniformType::FLOAT)
        .parameter("metallic",  filamat::MaterialBuilder::UniformType::FLOAT)
        .material(R"(
            void material(inout MaterialInputs material) {
                prepareMaterial(material);
                material.baseColor = materialParams.baseColor;
                material.roughness = materialParams.roughness;
                material.metallic  = materialParams.metallic;
            }
        )")
        .build(mEngine->getJobSystem());
    filamat::MaterialBuilder::shutdown();
    mSphereMaterial = Material::Builder()
        .package(pkg.getData(), pkg.getSize())
        .build(*mEngine);
}

std::unique_ptr<Slot> FilamentWidgetSystem::createSlot(int pixelW, int pixelH) {
    if (!mEngine) return nullptr;
    if (pixelW < 1) pixelW = 1;
    if (pixelH < 1) pixelH = 1;

    auto slot = std::make_unique<Slot>();
    slot->bridge = mgfx::IOSurfaceTexture::Create(mWindow->device(), pixelW, pixelH);
    if (!slot->bridge) return nullptr;
    slot->swapChain = mEngine->createSwapChain(
        slot->bridge->cvPixelBuffer(), SwapChain::CONFIG_APPLE_CVPIXELBUFFER);
    slot->renderer = mEngine->createRenderer();
    slot->scene = mEngine->createScene();
    slot->cameraEntity = EntityManager::get().create();
    slot->camera = mEngine->createCamera(slot->cameraEntity);
    slot->view = mEngine->createView();
    slot->view->setCamera(slot->camera);
    slot->view->setScene(slot->scene);
    slot->view->setViewport({0, 0, (uint32_t)pixelW, (uint32_t)pixelH});

    slot->view->setBlendMode(View::BlendMode::TRANSLUCENT);
    {
        Renderer::ClearOptions co{};
        co.clear = true;
        co.discard = true;
        co.clearColor = {0.0f, 0.0f, 0.0f, 0.0f};
        slot->renderer->setClearOptions(co);
    }

    slot->view->setPostProcessingEnabled(false);
    slot->view->setSampleCount(4);
    slot->camera->setExposure(mAperture, mShutter, mSensitivity);

    if (mIndirectLight) slot->scene->setIndirectLight(mIndirectLight);
    if (mSunEnabled) slot->scene->addEntity(mSunEntity);

    mAllSlots.push_back(slot.get());
    return slot;
}

void FilamentWidgetSystem::destroySlot(std::unique_ptr<Slot> slot) {
    if (!slot || !mEngine) return;
    mAllSlots.erase(
        std::remove(mAllSlots.begin(), mAllSlots.end(), slot.get()),
        mAllSlots.end());
    if (slot->scene) {
        slot->scene->setIndirectLight(nullptr);
        slot->scene->setSkybox(nullptr);
        slot->scene->remove(mSunEntity);
    }
    if (slot->view) mEngine->destroy(slot->view);
    if (slot->camera) mEngine->destroyCameraComponent(slot->cameraEntity);
    if (slot->cameraEntity) EntityManager::get().destroy(slot->cameraEntity);
    if (slot->scene) mEngine->destroy(slot->scene);
    if (slot->renderer) mEngine->destroy(slot->renderer);
    if (slot->swapChain) mEngine->destroy(slot->swapChain);
}

void FilamentWidgetSystem::registerActive(Slot* slot) {
    if (slot) mActiveThisFrame.push_back(slot);
}

void FilamentWidgetSystem::setIblIntensity(float intensity) {
    mIblIntensity = intensity;
    if (mIndirectLight) mIndirectLight->setIntensity(intensity);
}

void FilamentWidgetSystem::setIblRotation(float degrees) {
    mIblRotationDeg = degrees;
    if (!mIndirectLight) return;
    const float rad = degrees * (float)M_PI / 180.0f;
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    mIndirectLight->setRotation(filament::math::mat3f{
        c, 0.0f, s,
        0.0f, 1.0f, 0.0f,
        -s, 0.0f, c
    });
}

void FilamentWidgetSystem::setSunEnabled(bool enabled) {
    if (mSunEnabled == enabled) return;
    mSunEnabled = enabled;
    for (auto* s : mAllSlots) {
        if (enabled) s->scene->addEntity(mSunEntity);
        else         s->scene->remove(mSunEntity);
    }
}

void FilamentWidgetSystem::setSunIntensity(float intensity) {
    mSunIntensity = intensity;
    auto& lm = mEngine->getLightManager();
    auto inst = lm.getInstance(mSunEntity);
    if (inst) lm.setIntensity(inst, intensity);
}

void FilamentWidgetSystem::setSunDirection(filament::math::float3 dir) {
    mSunDir = dir;
    auto& lm = mEngine->getLightManager();
    auto inst = lm.getInstance(mSunEntity);
    if (inst) lm.setDirection(inst, dir);
}

void FilamentWidgetSystem::setSunColor(filament::math::float3 color) {
    mSunColor = color;
    auto& lm = mEngine->getLightManager();
    auto inst = lm.getInstance(mSunEntity);
    if (inst) lm.setColor(inst, {color.x, color.y, color.z});
}

void FilamentWidgetSystem::setExposure(float aperture, float shutterSpeed, float sensitivity) {
    mAperture = aperture;
    mShutter = shutterSpeed;
    mSensitivity = sensitivity;
    for (auto* s : mAllSlots) {
        s->camera->setExposure(aperture, shutterSpeed, sensitivity);
    }
}

}  // namespace mgfx::filament_widget

#endif  // __APPLE__
