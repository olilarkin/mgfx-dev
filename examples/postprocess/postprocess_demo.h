#pragma once

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_postprocess.h>
#include <mgfx/mgfx_postprocess_effects.h>

class SkCanvas;

class PostProcessDemo {
public:
    explicit PostProcessDemo(mgfx::Context& ctx);
    ~PostProcessDemo();

    // Non-copyable
    PostProcessDemo(const PostProcessDemo&) = delete;
    PostProcessDemo& operator=(const PostProcessDemo&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

#ifdef MGFX_HAS_IMGUI
    void onImGui();
#endif

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    std::unique_ptr<mgfx::PostProcessPipeline> pipeline_;
    bool shouldClose_ = false;
    float animationTime_ = 0.0f;

    // Scene settings
    bool animateScene_ = true;
    float sceneSpeed_ = 1.0f;

    // Track which effects are enabled for ImGui
    struct EffectState {
        bool enabled = false;
        std::string name;
    };
    std::vector<EffectState> effectStates_;

    void initEffects();
    void drawScene(SkCanvas* canvas);
};
