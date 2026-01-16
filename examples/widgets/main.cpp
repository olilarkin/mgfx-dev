#include "widget_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    // Widget-specific args
    int widgetTag = -1;
    std::string widgetName;
    bool listWidgets = false;

    mgfx::ArgParser args("widget_demo", "Widget system demo");
    args.addWidgetArgs(&widgetTag, &widgetName, nullptr, &listWidgets);

    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    args.applyTheme();

    // Start with --region from command line (if specified)
    mgfx::ScreenshotRegion region = args.region();

    mgfx::Config config;
    config.title = "MGFX Widget Demo";
    config.width = 900;
    config.height = 520;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];

    // Create widget demo (sets up widgets with names and tags)
    WidgetDemo demo(*ctx);

    // Handle --list-widgets: print all widgets and exit
    if (listWidgets) {
        mgfx::listWidgets(demo.widgetContext());
        return 0;
    }

    // Set up screenshot with visual feedback
    mgfx::Screenshot screenshot(*ctx, window);

    // Configure visual feedback - longer duration so users can see it
    mgfx::ScreenshotFeedback feedback;
    feedback.enabled = true;
    feedback.crosshairDurationMs = 1000;  // 1 second for crosshairs
    feedback.flashDurationMs = 300;       // 300ms flash
    feedback.crosshairColor = 0xFFFF0000; // Red
    feedback.flashColor = 0xAAFFFFFF;     // Bright white flash
    screenshot.setFeedback(feedback);

    // Resolve widget tag/name to region if specified
    if (widgetTag >= 0 || !widgetName.empty()) {
        region = mgfx::getWidgetRegion(demo.widgetContext(), widgetTag, widgetName);
    }

    // Store original Skia callback and wrap it to add overlay
    auto originalSkiaCallback = demo.getSkiaCallback();
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        // Call original render
        if (originalSkiaCallback) {
            originalSkiaCallback(canvas);
        }

        // Draw screenshot overlay on top (crosshairs/flash)
        screenshot.drawOverlay(canvas);

        // Update overlay animation state
        screenshot.updateOverlay();
    });

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        ImGui::Begin("Widget Demo");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Text("Retained-mode widget system");
        ImGui::Separator();
        ImGui::Text("Controls:");
        ImGui::BulletText("Drag knobs/sliders");
        ImGui::BulletText("Click buttons/switches");
        ImGui::BulletText("Tab to change focus");
        ImGui::BulletText("Arrow keys to adjust");
        ImGui::End();
    });
#endif

    // Trigger screenshot capture if requested (with region or widget)
    if (!args.screenshot().empty() && (region.valid || widgetTag >= 0 || !widgetName.empty())) {
        // Set completion callback to close window when capture is done
        screenshot.setCompletionCallback([window]() {
            window->close();
        });

        // Use Screenshot class with visual feedback for region captures
        screenshot.captureToFile(args.screenshot(), args.quality(), region);

        // Run until window is closed by completion callback
        // The animation is time-based so we need real-time to pass
        mgfx::RunOptions opts = args.toRunOptions();
        opts.screenshotPath.clear();  // Don't use Context's built-in screenshot
        opts.maxFrames = 0;  // Run until window closes
        ctx->run(opts);
    } else {
        ctx->run(args.toRunOptions());
    }

    return 0;
}
