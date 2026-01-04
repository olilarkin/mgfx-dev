// JavaScript Canvas Example
// Demonstrates QuickJS JavaScript integration with Canvas API bindings

#include <mgfx.h>

#ifdef MGFX_HAS_JS
#include <mgfx_js.h>
#include <mgfx_canvas.h>
#include <mgfx_resources.h>
#include <include/core/SkCanvas.h>
#endif

#include <iostream>
#include <filesystem>
#include <chrono>
#include <cstring>

void printUsage(const char* progName) {
    std::cerr << "Usage: " << progName << " [options] [script.js]\n";
    std::cerr << "\nOptions:\n";
    std::cerr << "  -s, --screenshot <path>  Save screenshot to file (PNG or JPG)\n";
    std::cerr << "  -f, --frame <N>          Capture frame N (default: 1)\n";
    std::cerr << "  -q, --quality <N>        JPEG quality 1-100 (default: 90)\n";
    std::cerr << "  -w, --width <N>          Window width (default: 800)\n";
    std::cerr << "  -h, --height <N>         Window height (default: 600)\n";
    std::cerr << "  --help                   Show this help message\n";
    std::cerr << "\nExamples:\n";
    std::cerr << "  " << progName << " scripts/main.js\n";
    std::cerr << "  " << progName << " -s output.png scripts/demo.js\n";
    std::cerr << "  " << progName << " -s output.jpg -f 60 -q 95 scripts/animation.js\n";
}

int main(int argc, char* argv[]) {
#ifndef MGFX_HAS_JS
    std::cerr << "This example requires MGFX_ENABLE_JS to be enabled.\n";
    std::cerr << "Reconfigure with: cmake -B build -DMGFX_ENABLE_JS=ON\n";
    return 1;
#else
    // Parse command line arguments
    std::filesystem::path scriptPath = "scripts/main.js";
    mgfx::RunOptions runOptions;
    int windowWidth = 800;
    int windowHeight = 600;

    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];

        if (arg == "--help") {
            printUsage(argv[0]);
            return 0;
        } else if ((arg == "-s" || arg == "--screenshot") && i + 1 < argc) {
            runOptions.screenshotPath = argv[++i];
        } else if ((arg == "-f" || arg == "--frame") && i + 1 < argc) {
            runOptions.screenshotFrame = std::atoi(argv[++i]);
        } else if ((arg == "-q" || arg == "--quality") && i + 1 < argc) {
            runOptions.jpegQuality = std::atoi(argv[++i]);
        } else if ((arg == "-w" || arg == "--width") && i + 1 < argc) {
            windowWidth = std::atoi(argv[++i]);
        } else if ((arg == "-h" || arg == "--height") && i + 1 < argc) {
            windowHeight = std::atoi(argv[++i]);
        } else if (arg[0] != '-') {
            scriptPath = arg;
        } else {
            std::cerr << "Unknown option: " << arg << "\n";
            printUsage(argv[0]);
            return 1;
        }
    }

    // Auto-exit after screenshot
    if (!runOptions.screenshotPath.empty()) {
        runOptions.maxFrames = runOptions.screenshotFrame + 1;
    }

    // Create MGFX context and window
    mgfx::Config config;
    config.title = "MGFX JS Canvas Demo";
    config.width = windowWidth;
    config.height = windowHeight;
    config.resizable = true;

    mgfx::Context ctx(config);
    auto* window = ctx.windows()[0];

    // Create JavaScript context for this window
    auto jsCtx = std::make_unique<mgfx::JsContext>(window);

    // Resolve the script path and set base path for module resolution
    auto absoluteScriptPath = std::filesystem::absolute(scriptPath);
    auto basePath = absoluteScriptPath.parent_path();
    jsCtx->setBasePath(basePath);

    // Create resource manager for loading images from JavaScript
    // Uses the script's directory as the base path for "res://" paths
    mgfx::ResourceManager resources(basePath.string());
    jsCtx->setResourceManager(&resources);

    // Set error callback for JavaScript errors
    jsCtx->setErrorCallback([](const std::string& message, const std::string& stack) {
        std::cerr << "\n[JS Error] " << message << "\n";
        if (!stack.empty()) {
            std::cerr << stack << "\n";
        }
    });

    // Load the main module (use just the filename since basePath is already set)
    if (!jsCtx->loadModule(absoluteScriptPath.filename().string())) {
        std::cerr << "Failed to load JavaScript module: " << scriptPath << "\n";
        return 1;
    }

    std::cout << "Loaded: " << scriptPath << "\n";
    if (runOptions.screenshotPath.empty()) {
        std::cout << "Press Ctrl+R (or Cmd+R on Mac) to reload the script.\n";
    } else {
        std::cout << "Screenshot mode: capturing frame " << runOptions.screenshotFrame
                  << " to " << runOptions.screenshotPath << "\n";
    }

    // Set up event handling
    window->setEventCallback([&](const mgfx::Event& event) {
        // Pass events to JavaScript
        jsCtx->dispatchEvent(event);

        // Hot reload on Ctrl+R or Cmd+R
        bool hasCtrlOrCmd = !!(event.key.mod & mgfx::KeyMod::Ctrl) || !!(event.key.mod & mgfx::KeyMod::Gui);
        if (event.type == mgfx::Event::Type::KeyDown && event.key.keycode == 'r' && hasCtrlOrCmd) {
            std::cout << "Reloading JavaScript...\n";
            jsCtx->reload();
            if (!jsCtx->loadModule(absoluteScriptPath.filename().string())) {
                std::cerr << "Reload failed!\n";
            } else {
                std::cout << "Reload successful.\n";
            }
        }
    });

    // Track animation time
    static auto startTime = std::chrono::steady_clock::now();

#ifdef MGFX_HAS_GRAPHITE
    // Set up Skia Canvas rendering callback
    window->setSkiaRenderCallback([&](SkCanvas* skCanvas) {
        // Apply HiDPI scaling so JS works in logical pixels
        float scale = window->displayScale();
        skCanvas->save();
        skCanvas->scale(scale, scale);

        // Create Canvas2D wrapper
        mgfx::Canvas2D canvas(skCanvas);

        // Set the canvas for JS to use
        jsCtx->setCurrentCanvas(&canvas);

        // Get current timestamp in milliseconds
        auto now = std::chrono::steady_clock::now();
        double timestamp = std::chrono::duration<double, std::milli>(now - startTime).count();

        // Process timers (setTimeout, setInterval)
        jsCtx->processTimers();

        // Call requestAnimationFrame callbacks
        jsCtx->processAnimationFrame(timestamp);

        // Clear canvas reference
        jsCtx->setCurrentCanvas(nullptr);

        // Restore canvas state (undo HiDPI scaling)
        skCanvas->restore();
    });
#else
    std::cerr << "Warning: MGFX_HAS_GRAPHITE not defined, Canvas2D rendering unavailable.\n";
#endif

    // Run the event loop
    ctx.run(runOptions);

    return 0;
#endif
}
