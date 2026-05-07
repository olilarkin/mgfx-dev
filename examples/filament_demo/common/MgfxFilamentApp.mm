#include "MgfxFilamentApp.h"

#ifdef __APPLE__

#include "mgfx.h"
#include "example_app.h"

#include <filament/LightManager.h>

#include <image/Ktx1Bundle.h>
#include <ktxreader/Ktx1Reader.h>

#include <utils/EntityManager.h>

#include "include/core/SkCanvas.h"
#include "include/core/SkImage.h"
#include "include/core/SkSamplingOptions.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <vector>

using namespace filament;
using utils::Entity;
using utils::EntityManager;
using CameraManipulator = filament::camutils::Manipulator<float>;

namespace mgfx::filament_demo {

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

FilamentApp& FilamentApp::get() {
    static FilamentApp instance;
    return instance;
}

FilamentApp::~FilamentApp() = default;

void FilamentApp::requestSwitch(SwitchRequest req) {
    mPendingSwitch = std::move(req);
}

void FilamentApp::run(const Config& cfg, SetupCallback setup, CleanupCallback cleanup,
                     ImGuiCallback imgui) {
    mgfx::Config mcfg;
    mcfg.title = cfg.title;
    mcfg.width = cfg.width;
    mcfg.height = cfg.height;
    mcfg.resizable = cfg.resizable;
#ifdef MGFX_HAS_IMGUI
    mcfg.enableImGui = cfg.enableImGui;
#endif

    auto ctx = mgfx::Context::Create(mcfg);
    if (!ctx) {
        std::fprintf(stderr, "MgfxFilamentApp: Context::Create failed\n");
        return;
    }
    auto* window = ctx->windows()[0];

    Engine* engine = Engine::Builder().backend(Engine::Backend::METAL).build();
    if (!engine) {
        std::fprintf(stderr, "MgfxFilamentApp: Filament Engine creation failed\n");
        return;
    }

    int pixelW = window->pixelWidth();
    int pixelH = window->pixelHeight();

    auto bridge = mgfx::IOSurfaceTexture::Create(window->device(), pixelW, pixelH);
    if (!bridge) {
        std::fprintf(stderr, "MgfxFilamentApp: IOSurfaceTexture::Create failed\n");
        return;
    }

    SwapChain* swapChain = engine->createSwapChain(
        bridge->cvPixelBuffer(), SwapChain::CONFIG_APPLE_CVPIXELBUFFER);

    Renderer* renderer = engine->createRenderer();
    Scene* scene = engine->createScene();

    Entity cameraEntity = EntityManager::get().create();
    mCamera = engine->createCamera(cameraEntity);

    View* view = engine->createView();
    view->setCamera(mCamera);
    view->setScene(scene);
    view->setViewport({0, 0, (uint32_t)pixelW, (uint32_t)pixelH});

    // Track the live config so the resize handler / sample switches can
    // read up-to-date FOV/orbit/post-process values.
    Config currentCfg = cfg;

    // ----- Helpers shared between initial setup and runtime sample switches -----

    // Loads cmgen-deployed KTX pair into mIndirectLight + mSkybox. Releases
    // any previously-loaded IBL/skybox first. Caller decides when to call.
    auto loadIblFromConfig = [&](const Config& c) {
        if (mIndirectLight) {
            scene->setIndirectLight(nullptr);
            engine->destroy(mIndirectLight);
            mIndirectLight = nullptr;
        }
        if (mSkybox) {
            scene->setSkybox(nullptr);
            engine->destroy(mSkybox);
            mSkybox = nullptr;
        }
        if (c.iblPrefix.empty()) return;
        image::Ktx1Bundle* iblKtx = loadKtx(c.iblPrefix + "_ibl.ktx");
        image::Ktx1Bundle* skyKtx = loadKtx(c.iblPrefix + "_skybox.ktx");
        if (iblKtx && skyKtx) {
            filament::math::float3 shBands[9] = {};
            bool hasSh = iblKtx->getSphericalHarmonics(shBands);
            Texture* iblTex = ktxreader::Ktx1Reader::createTexture(engine, iblKtx, false);
            Texture* skyTex = ktxreader::Ktx1Reader::createTexture(engine, skyKtx, false);
            auto b = IndirectLight::Builder().reflections(iblTex).intensity(c.iblIntensity);
            if (hasSh) b.irradiance(3, shBands);
            mIndirectLight = b.build(*engine);
            scene->setIndirectLight(mIndirectLight);
            mSkybox = Skybox::Builder().environment(skyTex).build(*engine);
            scene->setSkybox(mSkybox);
        } else {
            std::fprintf(stderr,
                "MgfxFilamentApp: IBL not found at '%s_{ibl,skybox}.ktx'\n",
                c.iblPrefix.c_str());
            delete iblKtx;
            delete skyKtx;
        }
    };

    // Build/destroy orbit camera manipulator according to cfg.useOrbitCamera.
    // When switching to a non-orbit sample, also reset the camera to the
    // identity view (eye at origin, looking down -Z) — otherwise the camera
    // keeps the previous orbit's lookAt and orthographic samples (whose
    // projection assumes camera-at-origin) end up clipped.
    auto rebuildManip = [&](const Config& c, int w, int h) {
        if (!c.useOrbitCamera) {
            mManip.reset();
            mCamera->lookAt({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f});
            return;
        }
        mManip = std::unique_ptr<CameraManipulator>(
            CameraManipulator::Builder()
                .targetPosition(0.0f, 0.0f, 0.0f)
                .upVector(0.0f, 1.0f, 0.0f)
                .orbitHomePosition(c.cameraHomeX, c.cameraHomeY, c.cameraHomeZ)
                .orbitSpeed(0.005f, 0.005f)
                .zoomSpeed(0.05f)
                .viewport(w, h)
                .build(filament::camutils::Mode::ORBIT));
    };

    auto applyDefaultProjection = [&](const Config& c, int w, int h) {
        if (!c.useOrbitCamera || c.cameraFovDegrees <= 0.0f) return;
        const double aspect = (double)w / std::max(1, h);
        mCamera->setProjection(c.cameraFovDegrees, aspect,
                               c.cameraNear, c.cameraFar,
                               filament::Camera::Fov::VERTICAL);
    };

    // ----- Initial sample bring-up -----

    view->setPostProcessingEnabled(currentCfg.postProcessing);
    loadIblFromConfig(currentCfg);
    rebuildManip(currentCfg, pixelW, pixelH);
    applyDefaultProjection(currentCfg, pixelW, pixelH);

    setup(engine, view, scene);
    mCurrentCleanup = std::move(cleanup);
    mImgui = std::move(imgui);

    // Camera controls. ImGui-aware: don't grab mouse when pointer is on a panel.
    // Always installed (even if the current sample has no manipulator) — runtime
    // sample switching can swap mManip in or out, so we re-check per event.
    window->setEventCallback([&](const mgfx::Event& e) {
#ifdef MGFX_HAS_IMGUI
        if (cfg.enableImGui && ImGui::GetIO().WantCaptureMouse) return;
#endif
        if (!mManip) return;
        switch (e.type) {
            case mgfx::Event::Type::MouseButtonDown:
                if (e.button.button == 1) {
                    mManip->grabBegin((int)e.button.x, (int)e.button.y, false);
                }
                break;
            case mgfx::Event::Type::MouseButtonUp:
                if (e.button.button == 1) mManip->grabEnd();
                break;
            case mgfx::Event::Type::MouseMotion:
                mManip->grabUpdate((int)e.motion.x, (int)e.motion.y);
                break;
            case mgfx::Event::Type::MouseWheel:
                mManip->scroll(0, 0, (float)e.wheel.y);
                break;
            default: break;
        }
    });

    auto startTime = std::chrono::steady_clock::now();

    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        // Drain any queued sample switch BEFORE we touch the scene this frame.
        // The switch tears down all sample-owned entities via the previous
        // cleanup, then brings up a fresh sample whose setup() runs against
        // the same Engine/Scene/View.
        if (mPendingSwitch) {
            SwitchRequest req = std::move(*mPendingSwitch);
            mPendingSwitch.reset();
            if (mCurrentCleanup) mCurrentCleanup(engine, view, scene);
            mCurrentCleanup = {};

            currentCfg = req.config;
            view->setPostProcessingEnabled(currentCfg.postProcessing);
            // Default view options that lightbulb turns on — reset every
            // switch so other samples aren't surprised by them.
            view->setAmbientOcclusionOptions({});
            view->setBloomOptions({});

            loadIblFromConfig(currentCfg);

            const int w = window->pixelWidth();
            const int h = window->pixelHeight();
            rebuildManip(currentCfg, w, h);
            applyDefaultProjection(currentCfg, w, h);

            if (req.setup) req.setup(engine, view, scene);
            mCurrentCleanup = std::move(req.cleanup);
            mAnimate = std::move(req.animate);
            mImgui = std::move(req.imgui);
        }

        const int curW = window->pixelWidth();
        const int curH = window->pixelHeight();
        if (curW != bridge->width() || curH != bridge->height()) {
            engine->destroy(swapChain);
            if (!bridge->resize(curW, curH)) return;
            swapChain = engine->createSwapChain(
                bridge->cvPixelBuffer(), SwapChain::CONFIG_APPLE_CVPIXELBUFFER);
            view->setViewport({0, 0, (uint32_t)curW, (uint32_t)curH});
            if (mManip) mManip->setViewport(curW, curH);
            applyDefaultProjection(currentCfg, curW, curH);
        }

        // Apply current orbit camera transform from the manipulator. Skipped
        // when useOrbitCamera=false so samples can drive the camera directly.
        if (mManip) {
            filament::math::float3 eye, target, up;
            mManip->getLookAt(&eye, &target, &up);
            mCamera->lookAt(eye, target, up);
        }

        if (mAnimate) {
            const double now = std::chrono::duration<double>(
                std::chrono::steady_clock::now() - startTime).count();
            mAnimate(engine, view, now);
        }

        if (renderer->beginFrame(swapChain)) {
            renderer->render(view);
            renderer->endFrame();
        }
        engine->flushAndWait();

        if (bridge->beginAccess()) {
            if (auto img = bridge->makeImage(window->graphiteRecorder())) {
                canvas->drawImage(img, 0, 0, SkSamplingOptions(SkFilterMode::kLinear));
            }
        }
    });

    window->setRawWgpuRenderCallback([&](WGPUTextureView, WGPUCommandEncoder) {
        bridge->endAccess();
    });

#ifdef MGFX_HAS_IMGUI
    if (cfg.enableImGui) {
        // Single ImGui shim that calls whatever sample's imgui callback is
        // currently installed. Sample switching swaps mImgui in-place; the
        // window only sees this one closure.
        window->setImGuiCallback([&]() {
            if (mImgui) mImgui(engine, view);
        });
    }
#endif

    setvbuf(stdout, nullptr, _IONBF, 0);

    ctx->run(cfg.runOptions);

    if (mCurrentCleanup) mCurrentCleanup(engine, view, scene);
    mCurrentCleanup = {};
    mAnimate = {};
    mImgui = {};

    // Filament/IOSurface teardown is intentionally minimal for prototype work
    // — the destroy ordering across MGFX teardown, Filament's threaded engine,
    // and Skia/Graphite has been racy. Caller cleanup runs before this return.
    mIndirectLight = nullptr;
    mSkybox = nullptr;
    mCamera = nullptr;
    mManip.reset();
}

}  // namespace mgfx::filament_demo

#endif  // __APPLE__
