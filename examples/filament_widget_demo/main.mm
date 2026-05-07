// filament_widget_demo — 4×4 grid of Filament PBR knobs with ImGui controls.

#include "FilamentWidgetSystem.h"
#include "PBRKnob.h"

#include "mgfx.h"
#include "mgfx_canvas.h"
#include "mgfx_theme.h"
#include "mgfx_widget_context.h"

#include "example_app.h"

#include "include/core/SkCanvas.h"

#include <imgui.h>
#include <SDL3/SDL_keycode.h>

#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

namespace {

constexpr int kGridCols = 4;
constexpr int kGridRows = 4;
constexpr float kKnobSize = 120.0f;
constexpr float kKnobSpacing = 16.0f;
constexpr float kGridTopMargin = 20.0f;
constexpr float kGridLeftMargin = 280.0f;

struct MaterialPreset {
    const char* name;
    float r, g, b;
    float roughness;
    float metallic;
};

constexpr MaterialPreset kPresets[] = {
    {"Chrome",          0.95f, 0.95f, 0.95f,  0.05f, 1.0f},
    {"Brushed Steel",   0.75f, 0.75f, 0.78f,  0.35f, 1.0f},
    {"Gold",            0.95f, 0.85f, 0.40f,  0.25f, 1.0f},
    {"Copper",          0.95f, 0.64f, 0.54f,  0.30f, 1.0f},
    {"Gunmetal",        0.30f, 0.32f, 0.35f,  0.40f, 1.0f},
    {"Anodized Blue",   0.15f, 0.35f, 0.80f,  0.50f, 0.85f},
    {"Matte Black",     0.05f, 0.05f, 0.05f,  0.85f, 0.0f},
    {"Ivory Plastic",   0.90f, 0.88f, 0.82f,  0.70f, 0.0f},
    {"Red Bakelite",    0.65f, 0.12f, 0.10f,  0.60f, 0.0f},
    {"Jade",            0.30f, 0.70f, 0.45f,  0.45f, 0.1f},
};
constexpr int kPresetCount = sizeof(kPresets) / sizeof(kPresets[0]);

mgfx::WidgetKey sdlToWidgetKey(int32_t k) {
    switch (k) {
        case SDLK_TAB: return mgfx::WidgetKey::Tab;
        case SDLK_RETURN: return mgfx::WidgetKey::Enter;
        case SDLK_LEFT: return mgfx::WidgetKey::Left;
        case SDLK_RIGHT: return mgfx::WidgetKey::Right;
        case SDLK_UP: return mgfx::WidgetKey::Up;
        case SDLK_DOWN: return mgfx::WidgetKey::Down;
        default: return mgfx::WidgetKey::Unknown;
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    using namespace mgfx::filament_widget;

    mgfx::ArgParser args("filament_widget_demo",
        "4x4 grid of PBR knobs with ImGui material controls");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    const float gridW = kGridCols * kKnobSize + (kGridCols - 1) * kKnobSpacing;
    const float gridH = kGridRows * kKnobSize + (kGridRows - 1) * kKnobSpacing;

    mgfx::Config config;
    config.title = "filament_widget_demo · PBR knobs";
    config.width  = (int)(kGridLeftMargin + gridW + 20);
    config.height = (int)(kGridTopMargin + gridH + 20);
    config.enableImGui = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) {
        std::fprintf(stderr, "filament_widget_demo: Context::Create failed\n");
        return 1;
    }
    auto* window = ctx->windows()[0];

    auto widgetCtx = std::make_unique<mgfx::WidgetContext>(window);

    auto fil = std::make_unique<FilamentWidgetSystem>(window,
        "examples/filament_demo/resources/ibl/studio",
        /*intensity*/ 30000.0f);
    if (!fil->engine()) {
        std::fprintf(stderr, "filament_widget_demo: Filament engine creation failed\n");
        return 1;
    }

    auto* root = widgetCtx->root();
    std::vector<PBRKnob*> knobs;
    knobs.reserve(kGridCols * kGridRows);

    for (int row = 0; row < kGridRows; ++row) {
        for (int col = 0; col < kGridCols; ++col) {
            float x = kGridLeftMargin + col * (kKnobSize + kKnobSpacing);
            float y = kGridTopMargin  + row * (kKnobSize + kKnobSpacing);
            auto* k = root->createChild<PBRKnob>(
                mgfx::Rect(x, y, x + kKnobSize, y + kKnobSize), fil.get());
            k->setBaseColor(0.95f, 0.95f, 0.95f);
            k->setMetallic(1.0f);
            k->setRoughness(0.05f);
            k->setValue((double)(row * kGridCols + col) / (kGridCols * kGridRows - 1));
            knobs.push_back(k);
        }
    }

    // ─── Skia render callback ────────────────────────────────────────────
    window->setSkiaRenderCallback([&](SkCanvas* skCanvas) {
        const float displayScale = window->displayScale();
        const float actualRatio = (float)window->pixelWidth() / window->width();
        const float scale = (actualRatio > 1.01f) ? displayScale : 1.0f;
        skCanvas->save();
        skCanvas->scale(scale, scale);

        mgfx::Canvas2D canvas(skCanvas);
        const float w = (float)window->width();
        const float h = (float)window->height();

        canvas.setFillStyle(mgfx::theme::background());
        canvas.fillRect(0, 0, w, h);

        widgetCtx->drawAll(canvas);

        skCanvas->restore();
    });

    // ─── Event callback ──────────────────────────────────────────────────
    window->setEventCallback([&](const mgfx::Event& e) {
        switch (e.type) {
            case mgfx::Event::Type::MouseMotion: {
                mgfx::Modifiers mods;
                widgetCtx->dispatchMouseMove(e.motion.x, e.motion.y, mods);
                break;
            }
            case mgfx::Event::Type::MouseButtonDown: {
                mgfx::Modifiers mods;
                mods.shift = (e.key.mod & mgfx::KeyMod::Shift) != mgfx::KeyMod::None;
                widgetCtx->dispatchMouseDown(e.button.x, e.button.y,
                    static_cast<mgfx::MouseButton>(1 << (e.button.button - 1)), mods);
                break;
            }
            case mgfx::Event::Type::MouseButtonUp: {
                mgfx::Modifiers mods;
                widgetCtx->dispatchMouseUp(e.button.x, e.button.y,
                    static_cast<mgfx::MouseButton>(1 << (e.button.button - 1)), mods);
                break;
            }
            case mgfx::Event::Type::MouseWheel: {
                mgfx::Modifiers mods;
                widgetCtx->dispatchMouseWheel(e.wheel.mouseX, e.wheel.mouseY,
                    e.wheel.x, e.wheel.y, mods);
                break;
            }
            case mgfx::Event::Type::KeyDown: {
                mgfx::Modifiers mods;
                widgetCtx->dispatchKeyDown(sdlToWidgetKey(e.key.keycode), mods);
                break;
            }
            default: break;
        }
    });

    // ─── ImGui controls ──────────────────────────────────────────────────
    window->setImGuiCallback([&]() {
        ImGui::SetNextWindowPos({10, 10}, ImGuiCond_Once);
        ImGui::SetNextWindowSize({260, 0}, ImGuiCond_Once);
        ImGui::Begin("PBR Knob Controls");

        // ── Camera ──
        if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
            float elev = knobs[0]->cameraElevation();
            float azim = knobs[0]->cameraAzimuth();
            float dist = knobs[0]->cameraDistance();
            float fov  = knobs[0]->cameraFov();

            if (ImGui::SliderFloat("Elevation", &elev, -90.0f, 90.0f, "%.0f°"))
                for (auto* k : knobs) k->setCameraElevation(elev);
            if (ImGui::SliderFloat("Azimuth", &azim, -180.0f, 180.0f, "%.0f°"))
                for (auto* k : knobs) k->setCameraAzimuth(azim);
            if (ImGui::SliderFloat("Distance", &dist, 2.0f, 8.0f, "%.1f"))
                for (auto* k : knobs) k->setCameraDistance(dist);
            if (ImGui::SliderFloat("FOV", &fov, 10.0f, 60.0f, "%.0f°"))
                for (auto* k : knobs) k->setCameraFov(fov);
        }

        // ── Lighting ──
        if (ImGui::CollapsingHeader("Lighting", ImGuiTreeNodeFlags_DefaultOpen)) {
            float ibl = fil->iblIntensity();
            if (ImGui::SliderFloat("IBL", &ibl, 0.0f, 50000.0f, "%.0f", ImGuiSliderFlags_Logarithmic))
                fil->setIblIntensity(ibl);

            float iblRot = fil->iblRotation();
            if (ImGui::SliderFloat("IBL Rotation", &iblRot, -180.0f, 180.0f, "%.0f°"))
                fil->setIblRotation(iblRot);

            bool sun = fil->sunEnabled();
            if (ImGui::Checkbox("Sun Light", &sun))
                fil->setSunEnabled(sun);

            if (sun) {
                float sunInt = fil->sunIntensity();
                if (ImGui::SliderFloat("Sun Intensity", &sunInt, 1000.0f, 200000.0f, "%.0f", ImGuiSliderFlags_Logarithmic))
                    fil->setSunIntensity(sunInt);

                auto sd = fil->sunDirection();
                float sunDir[3] = { sd.x, sd.y, sd.z };
                if (ImGui::SliderFloat3("Sun Dir", sunDir, -1.0f, 1.0f, "%.2f"))
                    fil->setSunDirection({sunDir[0], sunDir[1], sunDir[2]});

                auto sc = fil->sunColor();
                float sunCol[3] = { sc.x, sc.y, sc.z };
                if (ImGui::ColorEdit3("Sun Color", sunCol))
                    fil->setSunColor({sunCol[0], sunCol[1], sunCol[2]});
            }

            ImGui::Separator();
            float ap = fil->exposureAperture();
            float sh = fil->exposureShutter();
            float se = fil->exposureSensitivity();
            bool expChanged = false;
            expChanged |= ImGui::SliderFloat("Aperture", &ap, 1.4f, 22.0f, "f/%.1f");
            expChanged |= ImGui::SliderFloat("Shutter", &sh, 1.0f/4000.0f, 1.0f, "%.4fs", ImGuiSliderFlags_Logarithmic);
            expChanged |= ImGui::SliderFloat("ISO", &se, 25.0f, 6400.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
            if (expChanged) fil->setExposure(ap, sh, se);
        }

        // ── Material ──
        if (ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Text("Presets:");
            for (int i = 0; i < kPresetCount; ++i) {
                if (i > 0 && i % 3 != 0) ImGui::SameLine();
                const auto& p = kPresets[i];
                ImVec4 btnCol(p.r, p.g, p.b, 1.0f);
                ImGui::PushStyleColor(ImGuiCol_Button, btnCol);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                    ImVec4(std::min(p.r + 0.15f, 1.0f),
                           std::min(p.g + 0.15f, 1.0f),
                           std::min(p.b + 0.15f, 1.0f), 1.0f));
                if (ImGui::Button(p.name, {75, 0})) {
                    for (auto* k : knobs) {
                        k->setBaseColor(p.r, p.g, p.b);
                        k->setRoughness(p.roughness);
                        k->setMetallic(p.metallic);
                    }
                }
                ImGui::PopStyleColor(2);
            }

            ImGui::Spacing();
            auto bc = knobs[0]->baseColor();
            float col[3] = { bc.x, bc.y, bc.z };
            if (ImGui::ColorEdit3("Base Color", col))
                for (auto* k : knobs) k->setBaseColor(col[0], col[1], col[2]);

            float rough = knobs[0]->roughness();
            if (ImGui::SliderFloat("Roughness", &rough, 0.0f, 1.0f))
                for (auto* k : knobs) k->setRoughness(rough);

            float met = knobs[0]->metallic();
            if (ImGui::SliderFloat("Metallic", &met, 0.0f, 1.0f))
                for (auto* k : knobs) k->setMetallic(met);
        }

        ImGui::End();
    });

    setvbuf(stdout, nullptr, _IONBF, 0);
    ctx->run(args.toRunOptions());

    widgetCtx.reset();
    fil.reset();
    return 0;
}
