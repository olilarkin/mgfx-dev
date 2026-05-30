#include "example_app.h"
#include "mgfx.h"
#include "mgfx_canvas.h"
#include "mgfx_widget.h"
#include "mgfx_widget_context.h"
#include "mgfx_controls_morphology.h"
#include "mgfx_controls_vector.h"
#include "mgfx_knob_morphology.h"
#include "mgfx_knob_material.h"
#include "mgfx_knob_procedural.h"

#include "include/core/SkCanvas.h"
#include <SDL3/SDL_keycode.h>
#include <algorithm>
#include <string>
#include <vector>
#include <regex>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

static constexpr float kDefaultKnobSize = 300.f;
static constexpr float kPanelWidth = 260.f;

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

struct MorphologyGroup {
    std::string brand;
    std::vector<int> indices;
};

std::string extractBrand(const char* name)
{
    std::string s(name);
    auto pos = s.find_first_of("0123456789");
    if (pos != std::string::npos && pos > 0)
        return s.substr(0, pos);
    if (s.size() > 2 && s.substr(s.size() - 3) == "Big")
        return s.substr(0, s.size() - 3);
    return s;
}

std::vector<MorphologyGroup> buildMorphologyGroups()
{
    int n = mgfx::KnobMorphology::numPresets();
    std::vector<MorphologyGroup> groups;
    std::string lastBrand;
    for (int i = 0; i < n; ++i) {
        std::string brand = extractBrand(mgfx::KnobMorphology::presetName(i));
        if (brand != lastBrand) {
            groups.push_back({brand, {}});
            lastBrand = brand;
        }
        groups.back().indices.push_back(i);
    }
    return groups;
}

} // namespace

class MorphologyKnobDemo {
public:
    explicit MorphologyKnobDemo(mgfx::Context& ctx)
        : window_(ctx.windows()[0])
    {
        float3FromColor(0xFF3498DB, bodyColor_);
        float3FromColor(0xFFCCCCCC, detailColor_);
        float3FromColor(0xFF555555, arcTrackColor_);
        float3FromColor(0xFF3498DB, arcValueColor_);

        groups_ = buildMorphologyGroups();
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

    mgfx::WidgetContext* widgetContext() { return widgetCtx_.get(); }

    void setKnobSize(float s)
    {
        knobSize_ = s;
        layoutKnob();
        applyStyle();
    }

    void setBackgroundColor(uint32_t c)
    {
        float3FromColor(c, bgColor_);
    }

    void setMorphologyIndex(int i)
    {
        morphologyIdx_ = std::clamp(i, -1, mgfx::KnobMorphology::numPresets() - 1);
        if (morphologyIdx_ < 0) {
            applyProcedural();
        } else {
            knob_->setMorphology(static_cast<mgfx::KnobMorphologyPreset>(morphologyIdx_));
            knob_->setName(mgfx::KnobMorphology::presetName(morphologyIdx_));
            knob_->setTag(morphologyIdx_);
        }
        applyStyle();
    }

    void applyProcedural()
    {
        auto morph = mgfx::buildProceduralKnob(procParams_);
        knob_->setMorphology(morph);
        knob_->setName("Procedural");
        knob_->setTag(-1);
    }

    void drawImGui()
    {
#ifdef MGFX_HAS_IMGUI
        float w = static_cast<float>(window_->width());
        float h = static_cast<float>(window_->height());
        ImGui::SetNextWindowPos(ImVec2(w - kPanelWidth, 0), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(kPanelWidth, h), ImGuiCond_Always);

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize
            | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar;
        if (ImGui::Begin("Knob Style", nullptr, flags)) {
            bool changed = false;

            if (ImGui::CollapsingHeader("Morphology", ImGuiTreeNodeFlags_DefaultOpen)) {
                const char* currentName = morphologyIdx_ < 0
                    ? "Procedural" : mgfx::KnobMorphology::presetName(morphologyIdx_);
                if (ImGui::BeginCombo("Shape", currentName)) {
                    ImGui::SeparatorText("Procedural");
                    bool procSelected = (morphologyIdx_ < 0);
                    if (ImGui::Selectable("Procedural", procSelected)) {
                        setMorphologyIndex(-1);
                    }
                    if (procSelected) ImGui::SetItemDefaultFocus();

                    for (auto& group : groups_) {
                        ImGui::SeparatorText(group.brand.c_str());
                        for (int idx : group.indices) {
                            const char* name = mgfx::KnobMorphology::presetName(idx);
                            bool selected = (idx == morphologyIdx_);
                            if (ImGui::Selectable(name, selected)) {
                                setMorphologyIndex(idx);
                            }
                            if (selected) ImGui::SetItemDefaultFocus();
                        }
                    }
                    ImGui::EndCombo();
                }

                if (morphologyIdx_ < 0) {
                    bool procChanged = false;
                    procChanged |= ImGui::SliderInt("Teeth", &procParams_.numTeeth, 0, 64);
                    if (procParams_.numTeeth > 0) {
                        procChanged |= ImGui::SliderFloat("Depth", &procParams_.toothDepth, 0.01f, 0.4f, "%.2f");
                        procChanged |= ImGui::SliderFloat("Duty", &procParams_.toothDuty, 0.1f, 0.9f, "%.2f");
                        const char* shapeNames[] = { "Rectangular", "Rounded", "Triangular", "Sinusoidal" };
                        int shape = static_cast<int>(procParams_.toothShape);
                        if (ImGui::Combo("Shape##tooth", &shape, shapeNames, 4)) {
                            procParams_.toothShape = static_cast<mgfx::EdgeFeatureShape>(shape);
                            procChanged = true;
                        }
                    }
                    ImGui::Separator();
                    const char* ptrNames[] = { "None", "Notch", "Line", "Dot", "Arrow" };
                    int ptr = static_cast<int>(procParams_.pointer);
                    if (ImGui::Combo("Pointer", &ptr, ptrNames, 5)) {
                        procParams_.pointer = static_cast<mgfx::PointerStyle>(ptr);
                        procChanged = true;
                    }
                    if (procParams_.pointer != mgfx::PointerStyle::None) {
                        procChanged |= ImGui::SliderFloat("Ptr Size", &procParams_.pointerSize, 0.05f, 0.4f, "%.2f");
                        procChanged |= ImGui::SliderFloat("Ptr Width", &procParams_.pointerWidth, 0.02f, 0.3f, "%.2f");
                    }
                    procChanged |= ImGui::SliderFloat("Corner R", &procParams_.cornerRadius, 0.f, 0.15f, "%.3f");
                    ImGui::Separator();
                    procChanged |= ImGui::Checkbox("Skirt", &procParams_.hasSkirt);
                    if (procParams_.hasSkirt) {
                        procChanged |= ImGui::SliderFloat("Skirt Width", &procParams_.skirtWidth, 0.05f, 0.3f, "%.2f");
                    }
                    procChanged |= ImGui::SliderFloat("Inner Ratio", &procParams_.innerRadiusRatio, 0.4f, 0.95f, "%.2f");
                    if (procChanged) {
                        applyProcedural();
                        changed = true;
                    }
                }

                if (ImGui::SliderFloat("Knob Size", &knobSize_, 50.f, 500.f, "%.0f")) {
                    layoutKnob();
                    changed = true;
                }
            }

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
                    changed |= ImGui::SliderFloat("Bevel Size", &matBevelSize_, 0.f, 0.35f);
                    changed |= ImGui::SliderFloat("Bevel Depth", &matBevelDepth_, 0.5f, 3.f);
                    changed |= ImGui::SliderFloat("Bevel Profile", &matBevelProfile_, -1.f, 1.f, "%.2f");
                    changed |= ImGui::SliderFloat("Dome Height", &matDomeHeight_, 0.f, 1.f);
                    changed |= ImGui::SliderFloat("Cap Size", &matCapSize_, 0.f, 1.f);

                    const char* techniqueNames[] = { "Smooth", "Chisel Hard", "Chisel Soft" };
                    int technique = matBevelTechnique_;
                    if (ImGui::Combo("Technique", &technique, techniqueNames, 3)) {
                        matBevelTechnique_ = technique;
                        changed = true;
                    }

                    changed |= ImGui::SliderFloat("Light Angle", &matLightAngle_, -180.f, 180.f);
                    changed |= ImGui::SliderFloat("Light Elev.", &matLightElevation_, 10.f, 80.f);
                    changed |= ImGui::SliderFloat("Ambient", &matAmbient_, 0.05f, 0.6f);
                    changed |= ImGui::SliderFloat("Noise", &matNoise_, 0.f, 0.3f);
                    changed |= ImGui::SliderFloat("Rim Light", &matRimLight_, 0.f, 0.5f);
                    ImGui::Separator();
                    changed |= ImGui::SliderFloat("Shadow Opacity", &matShadowOpacity_, 0.f, 1.f);
                    changed |= ImGui::SliderFloat("Shadow Blur", &matShadowBlur_, 0.f, 20.f, "%.1f");
                    changed |= ImGui::SliderFloat("Shadow Dist.", &matShadowDistance_, 0.f, 15.f, "%.1f");
                }
            }

            if (materialPreset_ > 0 && ImGui::CollapsingHeader("Detail Material")) {
                if (ImGui::Checkbox("Use Detail Material", &useDetailMaterial_)) {
                    changed = true;
                    if (useDetailMaterial_ && detailMaterialPreset_ == 0)
                        detailMaterialPreset_ = 3;
                }

                if (useDetailMaterial_) {
                    if (ImGui::Combo("Detail Preset", &detailMaterialPreset_, kMaterialPresetNames + 1, kNumMaterialPresets - 1)) {
                        applyDetailMaterialPreset();
                        changed = true;
                    }
                    ImGui::Separator();
                    changed |= ImGui::ColorEdit3("Detail Base", detMatBaseColor_);
                    changed |= ImGui::ColorEdit3("Detail Spec", detMatSpecColor_);
                    changed |= ImGui::SliderFloat("Det. Metallic", &detMatMetallic_, 0.f, 1.f);
                    changed |= ImGui::SliderFloat("Det. Roughness", &detMatRoughness_, 0.f, 1.f);
                }
            }

            if (ImGui::CollapsingHeader("Colors")) {
                ImGui::ColorEdit3("Background", bgColor_);
                if (materialPreset_ == 0) {
                    changed |= ImGui::ColorEdit3("Body", bodyColor_);
                }
                if (!useDetailMaterial_) {
                    changed |= ImGui::ColorEdit3("Detail", detailColor_);
                }
                changed |= ImGui::ColorEdit3("Arc Track", arcTrackColor_);
                changed |= ImGui::ColorEdit3("Arc Value", arcValueColor_);
            }

            if (ImGui::CollapsingHeader("Options")) {
                changed |= ImGui::Checkbox("Show Value Arc", &showValueArc_);
                changed |= ImGui::Checkbox("Show Detail", &showDetail_);
                changed |= ImGui::Checkbox("Show Focus Ring", &showFocusRing_);
                changed |= ImGui::SliderFloat("Body Scale", &bodyScale_, 0.5f, 1.f, "%.2f");
                changed |= ImGui::SliderFloat("Track Radius", &trackRadius_, 0.f, 1.f, "%.2f");
                if (trackRadius_ == 0.f) ImGui::SameLine(), ImGui::TextDisabled("(auto)");
                changed |= ImGui::SliderFloat("Track Width", &trackWidth_, 1.f, 8.f, "%.1f");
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
        knob_ = root->createChild<mgfx::MorphologyKnob>(
            mgfx::Rect::xywh(0, 0, knobSize_, knobSize_));
        knob_->setValue(0.65);

        const char* initName = "Procedural";
        if (morphologyIdx_ >= 0) {
            knob_->setMorphology(static_cast<mgfx::KnobMorphologyPreset>(morphologyIdx_));
            initName = mgfx::KnobMorphology::presetName(morphologyIdx_);
        } else {
            applyProcedural();
        }
        knob_->setTag(morphologyIdx_);
        knob_->setName(initName);

        label_ = root->createChild<mgfx::VectorLabel>(
            mgfx::Rect::xywh(0, 0, knobSize_, 20), initName);
        label_->setFont("12px sans-serif");
        label_->setTextAlign(mgfx::TextAlign::Center);
        label_->style().textColor = 0xFF555555;

        layoutKnob();
        applyMaterialPreset();
        applyStyle();
    }

    void layoutKnob()
    {
        float areaW = window_->width() - kPanelWidth;
        float areaH = static_cast<float>(window_->height());
        float cx = areaW * 0.5f;
        float cy = areaH * 0.5f - 10.f;

        knob_->setBounds(mgfx::Rect::xywh(cx - knobSize_ * 0.5f, cy - knobSize_ * 0.5f, knobSize_, knobSize_));
        knob_->setDirty();
        label_->setBounds(mgfx::Rect::xywh(cx - knobSize_ * 0.5f, cy + knobSize_ * 0.5f + 4, knobSize_, 20));
    }

    void applyMaterialPreset()
    {
        if (materialPreset_ == 0) {
            mat_ = {};
            knob_->clearMaterial();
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
        knob_->setMaterial(m);
    }

    void applyDetailMaterialPreset()
    {
        mgfx::KnobMaterial m;
        switch (detailMaterialPreset_) {
            case 0: m = mgfx::KnobMaterial::DarkPlastic(); break;
            case 1: m = mgfx::KnobMaterial::BrushedMetal(); break;
            case 2: m = mgfx::KnobMaterial::Chrome(); break;
            case 3: m = mgfx::KnobMaterial::SoftRubber(); break;
            case 4: m = mgfx::KnobMaterial::BlackAnodized(); break;
            case 5: m = mgfx::KnobMaterial::Cream(); break;
            default: break;
        }
        detMat_ = m;
        float3FromColor(m.baseColor, detMatBaseColor_);
        float3FromColor(m.specularColor, detMatSpecColor_);
        detMatMetallic_ = m.metallic;
        detMatRoughness_ = m.roughness;
    }

    void loadMaterialParams(const mgfx::KnobMaterial& m)
    {
        float3FromColor(m.baseColor, matBaseColor_);
        float3FromColor(m.specularColor, matSpecColor_);
        matMetallic_ = m.metallic;
        matRoughness_ = m.roughness;
        matBevelSize_ = m.bevelSize;
        matBevelDepth_ = m.bevelDepth;
        matBevelProfile_ = m.bevelProfile;
        matBevelTechnique_ = static_cast<int>(m.bevelTechnique);
        matDomeHeight_ = m.domeHeight;
        matCapSize_ = m.capSize;
        matLightAngle_ = m.lightAngle;
        matLightElevation_ = m.lightElevation;
        matAmbient_ = m.ambientStrength;
        matNoise_ = m.noiseAmount;
        matRimLight_ = m.rimLight;
        matShadowOpacity_ = m.shadowOpacity;
        matShadowBlur_ = m.shadowBlur;
        matShadowDistance_ = m.shadowDistance;
    }

    void applyStyle()
    {
        uint32_t body = colorFromFloat3(bodyColor_);
        uint32_t arcTrack = colorFromFloat3(arcTrackColor_);
        uint32_t arcValue = colorFromFloat3(arcValueColor_);

        if (useDetailMaterial_ && materialPreset_ > 0) {
            detMat_.baseColor = colorFromFloat3(detMatBaseColor_);
            detMat_.specularColor = colorFromFloat3(detMatSpecColor_);
            detMat_.metallic = detMatMetallic_;
            detMat_.roughness = detMatRoughness_;
            detMat_.lightAngle = matLightAngle_;
            detMat_.lightElevation = matLightElevation_;
            detMat_.ambientStrength = matAmbient_;
        }

        if (materialPreset_ > 0) {
            mat_.baseColor = colorFromFloat3(matBaseColor_);
            mat_.specularColor = colorFromFloat3(matSpecColor_);
            mat_.metallic = matMetallic_;
            mat_.roughness = matRoughness_;
            mat_.bevelSize = matBevelSize_;
            mat_.bevelDepth = matBevelDepth_;
            mat_.bevelProfile = matBevelProfile_;
            mat_.bevelTechnique = static_cast<mgfx::BevelTechnique>(matBevelTechnique_);
            mat_.domeHeight = matDomeHeight_;
            mat_.capSize = matCapSize_;
            mat_.lightAngle = matLightAngle_;
            mat_.lightElevation = matLightElevation_;
            mat_.ambientStrength = matAmbient_;
            mat_.noiseAmount = matNoise_;
            mat_.rimLight = matRimLight_;
            mat_.shadowOpacity = matShadowOpacity_;
            mat_.shadowBlur = matShadowBlur_;
            mat_.shadowDistance = matShadowDistance_;
        }

        uint32_t detail = colorFromFloat3(detailColor_);

        if (materialPreset_ > 0) {
            knob_->setMaterial(mat_);
            if (useDetailMaterial_) {
                knob_->setDetailMaterial(detMat_);
            } else {
                knob_->clearDetailMaterial();
            }
        } else {
            knob_->setBodyColor(body);
            knob_->clearDetailMaterial();
        }
        knob_->setShowDetail(showDetail_);
        knob_->setDetailColor(detail);
        knob_->setBodyScale(bodyScale_);
        knob_->setTrackRadius(trackRadius_);
        knob_->style().knobTrackWidth = trackWidth_;
        knob_->style().fgColor = arcValue;
        knob_->style().frameColor = arcTrack;
        knob_->setShowValueArc(showValueArc_);
        knob_->setShowIndicator(false);
        knob_->setShowInnerFace(false);
        knob_->setShowFocusRing(showFocusRing_);
        knob_->setDirty();

        label_->setText(morphologyIdx_ < 0 ? "Procedural" : mgfx::KnobMorphology::presetName(morphologyIdx_));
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

        ctx.setFillStyle(colorFromFloat3(bgColor_));
        ctx.fillRect(0, 0, w, h);

        layoutKnob();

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
    mgfx::MorphologyKnob* knob_ = nullptr;
    mgfx::VectorLabel* label_ = nullptr;
    std::vector<MorphologyGroup> groups_;

    int morphologyIdx_ = -1;
    float knobSize_ = kDefaultKnobSize;
    mgfx::ProceduralKnobParams procParams_;

    float bgColor_[3]{1.f, 1.f, 1.f};
    float bodyColor_[3]{};
    float detailColor_[3]{};
    float arcTrackColor_[3]{};
    float arcValueColor_[3]{};
    float bodyScale_ = 1.f;
    float trackRadius_ = 0.f;
    float trackWidth_ = 2.f;
    bool showDetail_ = false;
    bool showValueArc_ = false;
    bool showFocusRing_ = false;

    int materialPreset_ = 1;
    mgfx::KnobMaterial mat_;
    float matBaseColor_[3]{0.1f, 0.1f, 0.1f};
    float matSpecColor_[3]{1.f, 1.f, 1.f};
    float matMetallic_ = 0.f;
    float matRoughness_ = 0.5f;
    float matBevelSize_ = 0.15f;
    float matBevelDepth_ = 1.f;
    float matBevelProfile_ = 0.f;
    int matBevelTechnique_ = 0;
    float matDomeHeight_ = 1.f;
    float matCapSize_ = 0.f;
    float matLightAngle_ = -45.f;
    float matLightElevation_ = 45.f;
    float matAmbient_ = 0.3f;
    float matNoise_ = 0.f;
    float matRimLight_ = 0.1f;
    float matShadowOpacity_ = 0.6f;
    float matShadowBlur_ = 12.f;
    float matShadowDistance_ = 8.f;

    bool useDetailMaterial_ = false;
    int detailMaterialPreset_ = 0;
    mgfx::KnobMaterial detMat_;
    float detMatBaseColor_[3]{0.7f, 0.7f, 0.7f};
    float detMatSpecColor_[3]{1.f, 1.f, 1.f};
    float detMatMetallic_ = 1.f;
    float detMatRoughness_ = 0.05f;
};

int main(int argc, char* argv[])
{
    mgfx::ArgParser args("morphology_knob_demo", "Knob morphology showcase");
    int materialIdx = 0;
    int morphologyIdx = -1;
    int knobSize = 0;
    int widgetTag = -1;
    std::string widgetName;
    std::string bgColorStr;
    bool doListWidgets = false;
    args.addInt("material", 'm', "Material preset (0=none, 1-6)", &materialIdx);
    args.addInt("morphology", 'p', "Morphology preset index", &morphologyIdx);
    args.addInt("knob-size", 'k', "Knob size in pixels", &knobSize);
    args.addString("bg-color", 'b', "Background color (hex, e.g. 555555)", &bgColorStr);
    args.addWidgetArgs(&widgetTag, &widgetName, nullptr, &doListWidgets);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    args.startTracing();

    mgfx::Config config;
    config.title = "Knob Morphologies";
    config.width = 800;
    config.height = 600;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    MorphologyKnobDemo demo(*ctx);
    if (materialIdx > 0) demo.setInitialMaterial(materialIdx);
    if (args.wasProvided("morphology")) demo.setMorphologyIndex(morphologyIdx);
    if (knobSize > 0) demo.setKnobSize(static_cast<float>(knobSize));
    if (!bgColorStr.empty()) {
        auto val = std::strtoul(bgColorStr.c_str(), nullptr, 16);
        demo.setBackgroundColor(0xFF000000u | static_cast<uint32_t>(val));
    }

    if (doListWidgets) {
        mgfx::listWidgets(demo.widgetContext());
        return 0;
    }

#ifdef MGFX_HAS_IMGUI
    ctx->windows()[0]->setImGuiCallback([&]() {
        demo.drawImGui();
    });
#endif

    if (!args.screenshot().empty() && (widgetTag >= 0 || !widgetName.empty())) {
        auto region = mgfx::getWidgetRegion(demo.widgetContext(), widgetTag, widgetName);
        if (region.valid) {
            auto* window = ctx->windows()[0];
            mgfx::Screenshot screenshot(*ctx, window);
            screenshot.setCompletionCallback([window]() { window->close(); });
            screenshot.captureToFile(args.screenshot(), args.quality(), region);
            mgfx::RunOptions opts = args.toRunOptions();
            opts.screenshotPath.clear();
            opts.maxFrames = 0;
            ctx->run(opts);
        }
    } else {
        ctx->run(args.toRunOptions());
    }

    args.stopTracing();
    return 0;
}
