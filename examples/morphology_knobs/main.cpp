#include "example_app.h"
#include "mgfx.h"
#include "mgfx_canvas.h"
#include "mgfx_widget.h"
#include "mgfx_widget_context.h"
#include "mgfx_controls_morphology.h"
#include "mgfx_controls_vector.h"
#include "mgfx_knob_morphology.h"
#include "mgfx_knob_material.h"

#include "include/core/SkCanvas.h"
#include <SDL3/SDL_keycode.h>
#include <algorithm>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

static constexpr float kKnobSize = 70.f;
static constexpr float kGap = 10.f;
static constexpr float kLabelHeight = 16.f;
static constexpr float kCellHeight = kKnobSize + kLabelHeight + kGap;
static constexpr float kCellWidth = kKnobSize + kGap;
static constexpr float kPanelWidth = 240.f;

namespace {

uint32_t colorFromFloat3(const float c[3])
{
    auto r = static_cast<uint8_t>(c[0] * 255.f);
    auto g = static_cast<uint8_t>(c[1] * 255.f);
    auto b = static_cast<uint8_t>(c[2] * 255.f);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

void float3FromColor(uint32_t argb, float out[3])
{
    out[0] = ((argb >> 16) & 0xFF) / 255.f;
    out[1] = ((argb >> 8) & 0xFF) / 255.f;
    out[2] = (argb & 0xFF) / 255.f;
}

mgfx::WidgetKey sdlToWidgetKey(int32_t keycode) {
    switch (keycode) {
        case SDLK_TAB: return mgfx::WidgetKey::Tab;
        case SDLK_RETURN: return mgfx::WidgetKey::Enter;
        case SDLK_SPACE: return mgfx::WidgetKey::Space;
        case SDLK_ESCAPE: return mgfx::WidgetKey::Escape;
        case SDLK_UP: return mgfx::WidgetKey::Up;
        case SDLK_DOWN: return mgfx::WidgetKey::Down;
        case SDLK_LEFT: return mgfx::WidgetKey::Left;
        case SDLK_RIGHT: return mgfx::WidgetKey::Right;
        case SDLK_HOME: return mgfx::WidgetKey::Home;
        case SDLK_END: return mgfx::WidgetKey::End;
        default: return mgfx::WidgetKey::Unknown;
    }
}

const char* kMaterialPresetNames[] = {
    "None (Flat)",
    "Dark Plastic",
    "Brushed Metal",
    "Chrome",
    "Soft Rubber",
    "Black Anodized",
    "Cream"
};
constexpr int kNumMaterialPresets = 7;

} // namespace

class MorphologyKnobDemo {
public:
    explicit MorphologyKnobDemo(mgfx::Context& ctx)
        : window_(ctx.windows()[0])
    {
        float3FromColor(0xFF3498DB, bodyColor_);
        float3FromColor(0xFFCCCCCC, detailColor_);
        float3FromColor(0xFF1A1A1A, faceColor_);
        float3FromColor(0xFF888888, trackColor_);
        float3FromColor(0xFFFFFFFF, indicatorColor_);

        widgetCtx_ = std::make_unique<mgfx::WidgetContext>(window_);
        createWidgets();

        window_->setSkiaRenderCallback([this](SkCanvas* canvas) {
            onRender(canvas);
        });
        window_->setEventCallback([this](const mgfx::Event& e) {
            onEvent(e);
        });
    }

    ~MorphologyKnobDemo() = default;

    void setInitialMaterial(int preset)
    {
        if (preset >= 0 && preset < kNumMaterialPresets) {
            materialPreset_ = preset;
            applyMaterialPreset();
            applyStyle();
        }
    }

    void drawImGui()
    {
#ifdef MGFX_HAS_IMGUI
        float w = static_cast<float>(window_->width());
        ImGui::SetNextWindowPos(ImVec2(w - kPanelWidth - 10, 10), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(kPanelWidth, 580), ImGuiCond_FirstUseEver);

        if (ImGui::Begin("Knob Style")) {
            bool changed = false;

            if (ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen)) {
                if (ImGui::Combo("Preset", &materialPreset_, kMaterialPresetNames, kNumMaterialPresets)) {
                    applyMaterialPreset();
                    changed = true;
                }

                if (materialPreset_ > 0) {
                    ImGui::Separator();
                    changed |= ImGui::ColorEdit3("Base", matBaseColor_);
                    changed |= ImGui::ColorEdit3("Specular", matSpecColor_);
                    changed |= ImGui::SliderFloat("Metallic", &matMetallic_, 0.f, 1.f);
                    changed |= ImGui::SliderFloat("Roughness", &matRoughness_, 0.f, 1.f);
                    changed |= ImGui::SliderFloat("Bevel", &matBevelSize_, 0.f, 0.35f);
                    changed |= ImGui::SliderFloat("Light Angle", &matLightAngle_, -180.f, 180.f);
                    changed |= ImGui::SliderFloat("Light Elev.", &matLightElevation_, 10.f, 80.f);
                    changed |= ImGui::SliderFloat("Ambient", &matAmbient_, 0.05f, 0.6f);
                    changed |= ImGui::SliderFloat("Noise", &matNoise_, 0.f, 0.3f);
                    changed |= ImGui::SliderFloat("Rim Light", &matRimLight_, 0.f, 0.5f);
                }
            }

            if (ImGui::CollapsingHeader("Colors", ImGuiTreeNodeFlags_DefaultOpen)) {
                if (materialPreset_ == 0) {
                    changed |= ImGui::ColorEdit3("Body", bodyColor_);
                }
                changed |= ImGui::ColorEdit3("Detail", detailColor_);
                changed |= ImGui::ColorEdit3("Face", faceColor_);
                changed |= ImGui::ColorEdit3("Track", trackColor_);
                changed |= ImGui::ColorEdit3("Indicator", indicatorColor_);
            }

            if (ImGui::CollapsingHeader("Options", ImGuiTreeNodeFlags_DefaultOpen)) {
                changed |= ImGui::Checkbox("Show Value Arc", &showValueArc_);
                changed |= ImGui::Checkbox("Show Indicator", &showIndicator_);
                changed |= ImGui::Checkbox("Show Inner Face", &showInnerFace_);
                changed |= ImGui::SliderFloat("Track Radius", &trackRadius_, 0.f, 40.f, "%.1f");
                if (trackRadius_ == 0.f) ImGui::SameLine(), ImGui::TextDisabled("(auto)");
                changed |= ImGui::SliderFloat("Track Width", &trackWidth_, 1.f, 8.f, "%.1f");

                if (ImGui::SliderFloat("Knob Size", &knobSize_, 30.f, 150.f, "%.0f")) {
                    relayoutWidgets();
                    changed = true;
                }
            }

            if (changed) {
                applyStyle();
            }
        }
        ImGui::End();
#endif
    }

private:
    void createWidgets()
    {
        auto* root = widgetCtx_->root();
        int numPresets = mgfx::KnobMorphology::numPresets();

        float gridWidth = window_->width() - kPanelWidth - kGap;
        int cols = static_cast<int>((gridWidth - kGap) / kCellWidth);
        if (cols < 1) cols = 1;

        for (int i = 0; i < numPresets; ++i) {
            int col = i % cols;
            int row = i / cols;
            float x = kGap + col * kCellWidth;
            float y = kGap + row * kCellHeight;

            auto* knob = root->createChild<mgfx::MorphologyKnob>(
                mgfx::Rect::xywh(x, y, kKnobSize, kKnobSize));
            knob->setMorphology(static_cast<mgfx::KnobMorphologyPreset>(i));
            knob->setValue(0.3 + 0.4 * (static_cast<double>(i) / numPresets));

            auto* label = root->createChild<mgfx::VectorLabel>(
                mgfx::Rect::xywh(x, y + kKnobSize + 2, kKnobSize, kLabelHeight),
                mgfx::KnobMorphology::presetName(i));
            label->setFont("9px sans-serif");
            label->setTextAlign(mgfx::TextAlign::Center);
            label->style().textColor = 0xFFAAAAAA;

            knobs_.push_back(knob);
            labels_.push_back(label);
        }
    }

    void relayoutWidgets()
    {
        float cellW = knobSize_ + kGap;
        float cellH = knobSize_ + kLabelHeight + kGap;
        float gridWidth = window_->width() - kPanelWidth - kGap;
        int cols = std::max(1, static_cast<int>((gridWidth - kGap) / cellW));

        for (int i = 0; i < static_cast<int>(knobs_.size()); ++i) {
            int col = i % cols;
            int row = i / cols;
            float x = kGap + col * cellW;
            float y = kGap + row * cellH;

            knobs_[i]->setBounds(mgfx::Rect::xywh(x, y, knobSize_, knobSize_));
            knobs_[i]->setDirty();
            labels_[i]->setBounds(mgfx::Rect::xywh(x, y + knobSize_ + 2, knobSize_, kLabelHeight));
        }
    }

    void applyMaterialPreset()
    {
        if (materialPreset_ == 0) {
            mat_ = {};
            for (auto* knob : knobs_) {
                knob->clearMaterial();
            }
            loadMaterialParams(mgfx::KnobMaterial::DarkPlastic());
            return;
        }

        mgfx::KnobMaterial m;
        switch (materialPreset_) {
            case 1: m = mgfx::KnobMaterial::DarkPlastic(); break;
            case 2: m = mgfx::KnobMaterial::BrushedMetal(); break;
            case 3: m = mgfx::KnobMaterial::Chrome(); break;
            case 4: m = mgfx::KnobMaterial::SoftRubber(); break;
            case 5: m = mgfx::KnobMaterial::BlackAnodized(); break;
            case 6: m = mgfx::KnobMaterial::Cream(); break;
            default: break;
        }
        mat_ = m;
        loadMaterialParams(m);
        for (auto* knob : knobs_) {
            knob->setMaterial(m);
        }
    }

    void loadMaterialParams(const mgfx::KnobMaterial& m)
    {
        float3FromColor(m.baseColor, matBaseColor_);
        float3FromColor(m.specularColor, matSpecColor_);
        matMetallic_ = m.metallic;
        matRoughness_ = m.roughness;
        matBevelSize_ = m.bevelSize;
        matLightAngle_ = m.lightAngle;
        matLightElevation_ = m.lightElevation;
        matAmbient_ = m.ambientStrength;
        matNoise_ = m.noiseAmount;
        matRimLight_ = m.rimLight;
    }

    void applyStyle()
    {
        uint32_t body = colorFromFloat3(bodyColor_);
        uint32_t face = colorFromFloat3(faceColor_);
        uint32_t track = colorFromFloat3(trackColor_);
        uint32_t indicator = colorFromFloat3(indicatorColor_);

        if (materialPreset_ > 0) {
            mat_.baseColor = colorFromFloat3(matBaseColor_);
            mat_.specularColor = colorFromFloat3(matSpecColor_);
            mat_.metallic = matMetallic_;
            mat_.roughness = matRoughness_;
            mat_.bevelSize = matBevelSize_;
            mat_.lightAngle = matLightAngle_;
            mat_.lightElevation = matLightElevation_;
            mat_.ambientStrength = matAmbient_;
            mat_.noiseAmount = matNoise_;
            mat_.rimLight = matRimLight_;
        }

        uint32_t detail = colorFromFloat3(detailColor_);

        for (auto* knob : knobs_) {
            if (materialPreset_ > 0) {
                knob->setMaterial(mat_);
            } else {
                knob->setBodyColor(body);
            }
            knob->setDetailColor(detail);
            knob->setInnerFaceColor(face);
            knob->setTrackRadius(trackRadius_);
            knob->style().knobTrackWidth = trackWidth_;
            knob->style().fgColor = body;
            knob->style().frameColor = track;
            knob->style().textColor = indicator;
            knob->setShowValueArc(showValueArc_);
            knob->setShowIndicator(showIndicator_);
            knob->setShowInnerFace(showInnerFace_);
            knob->setDirty();
        }
    }

    void onRender(SkCanvas* skCanvas)
    {
        float displayScale = window_->displayScale();
        float actualRatio = static_cast<float>(window_->pixelWidth()) / window_->width();
        float scale = (actualRatio > 1.01f) ? displayScale : 1.0f;
        skCanvas->save();
        skCanvas->scale(scale, scale);

        mgfx::Canvas2D ctx(skCanvas);
        float w = static_cast<float>(window_->width());
        float h = static_cast<float>(window_->height());

        ctx.setFillStyle(0xFF1E1E1E);
        ctx.fillRect(0, 0, w, h);

        if (widgetCtx_) {
            widgetCtx_->drawAll(ctx);
        }

        skCanvas->restore();
    }

    void onEvent(const mgfx::Event& event)
    {
        if (!widgetCtx_) return;

        switch (event.type) {
            case mgfx::Event::Type::MouseMotion: {
                mgfx::Modifiers mods;
                widgetCtx_->dispatchMouseMove(event.motion.x, event.motion.y, mods);
                break;
            }
            case mgfx::Event::Type::MouseButtonDown: {
                mgfx::Modifiers mods;
                mods.shift = (event.key.mod & mgfx::KeyMod::Shift) != mgfx::KeyMod::None;
                mods.ctrl = (event.key.mod & mgfx::KeyMod::Ctrl) != mgfx::KeyMod::None;
                mods.alt = (event.key.mod & mgfx::KeyMod::Alt) != mgfx::KeyMod::None;
                mods.gui = (event.key.mod & mgfx::KeyMod::Gui) != mgfx::KeyMod::None;
                widgetCtx_->dispatchMouseDown(
                    event.button.x, event.button.y,
                    static_cast<mgfx::MouseButton>(1 << (event.button.button - 1)), mods);
                break;
            }
            case mgfx::Event::Type::MouseButtonUp: {
                mgfx::Modifiers mods;
                mods.shift = (event.key.mod & mgfx::KeyMod::Shift) != mgfx::KeyMod::None;
                mods.ctrl = (event.key.mod & mgfx::KeyMod::Ctrl) != mgfx::KeyMod::None;
                mods.alt = (event.key.mod & mgfx::KeyMod::Alt) != mgfx::KeyMod::None;
                mods.gui = (event.key.mod & mgfx::KeyMod::Gui) != mgfx::KeyMod::None;
                widgetCtx_->dispatchMouseUp(
                    event.button.x, event.button.y,
                    static_cast<mgfx::MouseButton>(1 << (event.button.button - 1)), mods);
                break;
            }
            case mgfx::Event::Type::KeyDown: {
                mgfx::Modifiers mods;
                mods.shift = (event.key.mod & mgfx::KeyMod::Shift) != mgfx::KeyMod::None;
                mods.ctrl = (event.key.mod & mgfx::KeyMod::Ctrl) != mgfx::KeyMod::None;
                mods.alt = (event.key.mod & mgfx::KeyMod::Alt) != mgfx::KeyMod::None;
                mods.gui = (event.key.mod & mgfx::KeyMod::Gui) != mgfx::KeyMod::None;
                widgetCtx_->dispatchKeyDown(sdlToWidgetKey(event.key.keycode), mods);
                break;
            }
            case mgfx::Event::Type::KeyUp: {
                mgfx::Modifiers mods;
                mods.shift = (event.key.mod & mgfx::KeyMod::Shift) != mgfx::KeyMod::None;
                mods.ctrl = (event.key.mod & mgfx::KeyMod::Ctrl) != mgfx::KeyMod::None;
                mods.alt = (event.key.mod & mgfx::KeyMod::Alt) != mgfx::KeyMod::None;
                mods.gui = (event.key.mod & mgfx::KeyMod::Gui) != mgfx::KeyMod::None;
                widgetCtx_->dispatchKeyUp(sdlToWidgetKey(event.key.keycode), mods);
                break;
            }
            case mgfx::Event::Type::MouseWheel: {
                mgfx::Modifiers mods;
                widgetCtx_->dispatchMouseWheel(
                    event.wheel.mouseX, event.wheel.mouseY,
                    event.wheel.x, event.wheel.y, mods);
                break;
            }
            default:
                break;
        }
    }

    mgfx::Window* window_;
    std::unique_ptr<mgfx::WidgetContext> widgetCtx_;
    std::vector<mgfx::MorphologyKnob*> knobs_;
    std::vector<mgfx::VectorLabel*> labels_;

    float bodyColor_[3]{};
    float detailColor_[3]{};
    float faceColor_[3]{};
    float trackColor_[3]{};
    float indicatorColor_[3]{};
    float trackRadius_ = 0.f;
    float trackWidth_ = 2.f;
    float knobSize_ = kKnobSize;
    bool showValueArc_ = true;
    bool showIndicator_ = false;
    bool showInnerFace_ = false;

    int materialPreset_ = 0;
    mgfx::KnobMaterial mat_;
    float matBaseColor_[3]{0.1f, 0.1f, 0.1f};
    float matSpecColor_[3]{1.f, 1.f, 1.f};
    float matMetallic_ = 0.f;
    float matRoughness_ = 0.5f;
    float matBevelSize_ = 0.15f;
    float matLightAngle_ = -45.f;
    float matLightElevation_ = 45.f;
    float matAmbient_ = 0.3f;
    float matNoise_ = 0.f;
    float matRimLight_ = 0.1f;
};

int main(int argc, char* argv[])
{
    mgfx::ArgParser args("morphology_knob_demo", "Knob morphology showcase");
    int materialIdx = 0;
    args.addInt("material", 'm', "Material preset (0=none, 1=dark plastic, 2=brushed metal, 3=chrome, 4=soft rubber, 5=black anodized, 6=cream)", &materialIdx);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    args.startTracing();

    int numPresets = mgfx::KnobMorphology::numPresets();
    int cols = 10;
    int rows = (numPresets + cols - 1) / cols;

    mgfx::Config config;
    config.title = "Knob Morphologies";
    config.width = static_cast<int>(kGap + cols * kCellWidth + kPanelWidth + kGap);
    config.height = static_cast<int>(kGap + rows * kCellHeight + kGap);
    config.resizable = false;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    MorphologyKnobDemo demo(*ctx);
    if (materialIdx > 0) demo.setInitialMaterial(materialIdx);

#ifdef MGFX_HAS_IMGUI
    ctx->windows()[0]->setImGuiCallback([&]() {
        demo.drawImGui();
    });
#endif

    ctx->run(args.toRunOptions());
    args.stopTracing();
    return 0;
}
