// JSON-Driven Showcase Demo
// Loads slide configuration from JSON, supporting shaders, JavaScript, markdown, and images

#include "showcase_player.h"
#include "../common/example_app.h"

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_graphite.h>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#include <cstdio>
#include <filesystem>
#include <iostream>

int main(int argc, char* argv[]) {
    // Parse command line arguments
    mgfx::ArgParser args("showcase_json_demo", "JSON-driven showcase player");

    std::string configPath = "res://showcase.json";  // Default embedded config

    args.addString("config", 'c', "Path to showcase JSON config", &configPath);

    if (!args.parse(argc, argv)) {
        return args.help() ? 0 : 1;
    }

    // Check for positional argument
    if (!args.positionalArgs().empty()) {
        configPath = args.positionalArgs()[0];
    }

    // Create MGFX context
    mgfx::Config config;
    config.title = "MGFX Showcase";
    config.width = 1280;
    config.height = 720;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) {
        std::cerr << "Failed to create MGFX context\n";
        return 1;
    }

    auto* window = ctx->windows()[0];

    // Create showcase player
    mgfx::ShowcasePlayer player(*ctx, window);

    // Load the showcase
    if (!player.load(configPath)) {
        std::cerr << "Failed to load showcase: " << configPath << "\n";
        return 1;
    }

    // Update window title
    std::string title = "MGFX Showcase - " + player.config().title;
    window->setTitle(title.c_str());

    // Set up event handling
    window->setEventCallback([&](const mgfx::Event& event) {
        player.onEvent(event);
    });

#ifdef MGFX_HAS_GRAPHITE
    // Set up Skia render callback
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        player.render(canvas);
    });
#endif

#ifdef MGFX_HAS_IMGUI
    // Set up ImGui callback for debug overlay
    window->setImGuiCallback([&]() {
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
        ImGui::Begin("Showcase", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

        // Playback info
        ImGui::Text("Slide: %zu / %zu", player.currentSlideIndex() + 1, player.slideCount());
        ImGui::Text("Time: %.1f / %.1f", player.currentTime(), player.totalDuration());

        // Current slide info
        if (player.currentSlideIndex() < player.config().slides.size()) {
            const auto& slide = player.config().slides[player.currentSlideIndex()];
            ImGui::Text("ID: %s", slide.id.c_str());
            ImGui::Text("Type: %s", mgfx::slideTypeToString(slide.type));
        }

        ImGui::Separator();

        // Playback controls
        if (player.isPaused()) {
            if (ImGui::Button("Play")) player.resume();
        } else {
            if (ImGui::Button("Pause")) player.pause();
        }
        ImGui::SameLine();
        if (ImGui::Button("<<")) player.previousSlide();
        ImGui::SameLine();
        if (ImGui::Button(">>")) player.nextSlide();

        // Timeline scrubber
        float time = player.currentTime();
        if (ImGui::SliderFloat("##time", &time, 0.0f, player.totalDuration(), "%.1f s")) {
            player.setTime(time);
        }

        ImGui::Separator();

        // Reload button
        if (ImGui::Button("Reload (Ctrl+R)")) {
            player.reload();
        }

        // Keyboard shortcuts help
        ImGui::Separator();
        ImGui::TextDisabled("Space: Play/Pause");
        ImGui::TextDisabled("Arrows: Navigate");
        ImGui::TextDisabled("Ctrl+R: Reload");

        ImGui::Separator();
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);

        ImGui::End();
    });
#endif

    // Run the event loop
    ctx->run(args.toRunOptions());

    return 0;
}
