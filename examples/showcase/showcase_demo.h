#pragma once

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_shader.h>
#include <mgfx/mgfx_resources.h>
#include <mgfx/mgfx_postprocess.h>
#include <mgfx/mgfx_offscreen3d.h>

#include <functional>
#include <unordered_map>
#include <vector>
#include <string>
#include <memory>

class SkCanvas;
class SkFont;

// Showcase demo that cycles through impressive visual features
// Designed for video recording without any UI overlays
class ShowcaseDemo {
public:
    ShowcaseDemo(mgfx::Context& ctx, mgfx::ResourceManager& resources);
    ~ShowcaseDemo();

    bool shouldClose() const { return shouldClose_; }

private:
    // Scene definition
    struct Scene {
        std::string name;
        std::string title;      // Title overlay text
        std::string subtitle;   // Subtitle overlay text
        float startTime;
        float duration;
        std::function<void(SkCanvas*, float, float)> render; // canvas, localTime, alpha
    };

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);

    void setupScenes();
    void loadShader(const std::string& name, const std::string& path);

    // Shader rendering helpers
    void renderShader(SkCanvas* canvas, mgfx::RuntimeShader& shader,
                      float time, float alpha);

    // Scene rendering functions
    void renderCanvas2D(SkCanvas* canvas, float time, float alpha);
    void render3DScene(SkCanvas* canvas, float time, float alpha);
    void renderRichText(SkCanvas* canvas, float time, float alpha);
    void renderWidgets(SkCanvas* canvas, float time, float alpha);
    void renderFinale(SkCanvas* canvas, float time, float alpha);

    // Title overlay rendering
    void drawSceneTitle(SkCanvas* canvas, const std::string& title,
                        const std::string& subtitle, float alpha, float localTime);

    mgfx::Context& ctx_;
    mgfx::Window* window_ = nullptr;
    mgfx::ResourceManager& resources_;

    std::vector<Scene> scenes_;
    std::unordered_map<std::string, mgfx::RuntimeShader> shaders_;
    std::unique_ptr<mgfx::PostProcessPipeline> pipeline_;

    // 3D rendering
    class CubeRenderer;
    std::unique_ptr<CubeRenderer> cubeRenderer_;
    std::unique_ptr<mgfx::Offscreen3DTexture> offscreen3D_;

    float time_ = 0.0f;
    float fadeTime_ = 0.5f;  // Crossfade duration in seconds
    bool shouldClose_ = false;
};
