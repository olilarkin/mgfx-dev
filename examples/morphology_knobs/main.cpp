#include "example_app.h"
#include "mgfx.h"
#include "mgfx_canvas.h"
#include "mgfx_widget.h"
#include "mgfx_widget_context.h"
#include "mgfx_controls_morphology.h"
#include "mgfx_controls_vector.h"
#include "mgfx_knob_morphology.h"

#include "include/core/SkCanvas.h"
#include <SDL3/SDL_keycode.h>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

static constexpr float kKnobSize = 70.f;
static constexpr float kGap = 10.f;
static constexpr float kLabelHeight = 16.f;
static constexpr float kCellHeight = kKnobSize + kLabelHeight + kGap;
static constexpr float kCellWidth = kKnobSize + kGap;
static constexpr float kPanelWidth = 220.f;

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

} // namespace

class MorphologyKnobDemo {
public:
    explicit MorphologyKnobDemo(mgfx::Context& ctx)
        : window_(ctx.windows()[0])
    {
        float3FromColor(0xFF3498DB, bodyColor_);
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

    void drawImGui()
    {
#ifdef MGFX_HAS_IMGUI
        float w = static_cast<float>(window_->width());
        ImGui::SetNextWindowPos(ImVec2(w - kPanelWidth - 10, 10), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(kPanelWidth, 300), ImGuiCond_FirstUseEver);

        if (ImGui::Begin("Knob Style")) {
            bool changed = false;

            if (ImGui::CollapsingHeader("Colors", ImGuiTreeNodeFlags_DefaultOpen)) {
                changed |= ImGui::ColorEdit3("Body", bodyColor_);
                changed |= ImGui::ColorEdit3("Face", faceColor_);
                changed |= ImGui::ColorEdit3("Track", trackColor_);
                changed |= ImGui::ColorEdit3("Indicator", indicatorColor_);
            }

            if (ImGui::CollapsingHeader("Options", ImGuiTreeNodeFlags_DefaultOpen)) {
                changed |= ImGui::Checkbox("Show Value Arc", &showValueArc_);
                changed |= ImGui::Checkbox("Show Indicator", &showIndicator_);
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
        }
    }

    void applyStyle()
    {
        uint32_t body = colorFromFloat3(bodyColor_);
        uint32_t face = colorFromFloat3(faceColor_);
        uint32_t track = colorFromFloat3(trackColor_);
        uint32_t indicator = colorFromFloat3(indicatorColor_);

        for (auto* knob : knobs_) {
            knob->setBodyColor(body);
            knob->setInnerFaceColor(face);
            knob->style().fgColor = body;
            knob->style().frameColor = track;
            knob->style().textColor = indicator;
            knob->setShowValueArc(showValueArc_);
            knob->setShowIndicator(showIndicator_);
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

    float bodyColor_[3]{};
    float faceColor_[3]{};
    float trackColor_[3]{};
    float indicatorColor_[3]{};
    bool showValueArc_ = true;
    bool showIndicator_ = true;
};

int main(int argc, char* argv[])
{
    mgfx::ArgParser args("morphology_knob_demo", "Knob morphology showcase");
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

#ifdef MGFX_HAS_IMGUI
    ctx->windows()[0]->setImGuiCallback([&]() {
        demo.drawImGui();
    });
#endif

    ctx->run(args.toRunOptions());
    args.stopTracing();
    return 0;
}
