#include "widget_library_demo.h"
#include "example_app.h"
#include <filesystem>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    // Widget-specific args
    int widgetTag = -1;
    std::string widgetName;
    bool listWidgets = false;
    std::string captureAllDir;

    mgfx::ArgParser args("widget_library_demo", "MGFX Widget Library Demo");
    args.addWidgetArgs(&widgetTag, &widgetName, nullptr, &listWidgets);
    args.addString("capture-all", '\0', "Capture all named widgets to directory", &captureAllDir);

    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    // Apply theme before creating widgets
    args.applyTheme();

    // Start with --region from command line (if specified)
    mgfx::ScreenshotRegion region = args.region();

    mgfx::Config config;
    config.title = "MGFX Widget Library Demo";
    config.width = 1024;
    config.height = 768;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];

    // Create widget library demo
    WidgetLibraryDemo demo(*ctx);

    // Handle --list-widgets: print all widgets and exit
    if (listWidgets) {
        mgfx::listWidgets(demo.widgetContext());
        return 0;
    }

    // Set up screenshot with visual feedback
    mgfx::Screenshot screenshot(*ctx, window);
    mgfx::ScreenshotFeedback feedback;
    feedback.enabled = true;
    feedback.crosshairDurationMs = 500;  // Faster for batch
    feedback.flashDurationMs = 150;
    screenshot.setFeedback(feedback);

    // Resolve widget tag/name to region if specified
    if (widgetTag >= 0 || !widgetName.empty()) {
        region = mgfx::getWidgetRegion(demo.widgetContext(), widgetTag, widgetName);
    }

    // Store original Skia callback and wrap it to add overlay
    auto originalSkiaCallback = demo.getSkiaCallback();
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        if (originalSkiaCallback) {
            originalSkiaCallback(canvas);
        }
        screenshot.drawOverlay(canvas);
        screenshot.updateOverlay();
    });

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        demo.drawStylePanel();
    });
#endif

    // Handle --capture-all: capture all named widgets in sequence
    if (!captureAllDir.empty()) {
        std::filesystem::create_directories(captureAllDir);

        // Collect all named widgets
        std::vector<std::pair<std::string, mgfx::ScreenshotRegion>> namedWidgets;
        auto* widgetCtx = demo.widgetContext();
        std::function<void(mgfx::Widget*)> collectWidgets = [&](mgfx::Widget* w) {
            if (!w->name().empty()) {
                auto bounds = w->bounds();
                mgfx::ScreenshotRegion r;
                r.x = static_cast<int>(bounds.x());
                r.y = static_cast<int>(bounds.y());
                r.w = static_cast<int>(bounds.width());
                r.h = static_cast<int>(bounds.height());
                r.valid = true;
                namedWidgets.push_back(std::make_pair(std::string(w->name()), r));
            }
            // Recurse into children if this is a Container
            if (auto* container = dynamic_cast<mgfx::Container*>(w)) {
                container->forEachChild([&](mgfx::Widget* child) {
                    collectWidgets(child);
                });
            }
        };
        collectWidgets(widgetCtx->root());

        size_t currentWidget = 0;

        // Capture widgets one by one
        std::function<void()> captureNext = [&]() {
            if (currentWidget >= namedWidgets.size()) {
                window->close();
                return;
            }

            auto& [name, widgetRegion] = namedWidgets[currentWidget];
            std::string path = captureAllDir + "/" + name + ".jpg";
            printf("Capturing [%zu/%zu]: %s\n", currentWidget + 1, namedWidgets.size(), name.c_str());

            screenshot.setCompletionCallback([&]() {
                currentWidget++;
                captureNext();
            });
            screenshot.captureToFile(path, args.quality(), widgetRegion);
        };

        captureNext();

        mgfx::RunOptions opts = args.toRunOptions();
        opts.screenshotPath.clear();
        opts.maxFrames = 0;
        ctx->run(opts);

        printf("Done! Captured %zu widgets to %s\n", namedWidgets.size(), captureAllDir.c_str());
    }
    // Trigger single screenshot capture if requested
    else if (!args.screenshot().empty() && (region.valid || widgetTag >= 0 || !widgetName.empty())) {
        screenshot.setCompletionCallback([window]() {
            window->close();
        });
        screenshot.captureToFile(args.screenshot(), args.quality(), region);

        mgfx::RunOptions opts = args.toRunOptions();
        opts.screenshotPath.clear();
        opts.maxFrames = 0;
        ctx->run(opts);
    } else {
        ctx->run(args.toRunOptions());
    }

    return 0;
}
