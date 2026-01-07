// JavaScript Canvas Example
// Demonstrates QuickJS JavaScript integration with Canvas API bindings

#include <mgfx.h>

#ifdef MGFX_HAS_JS
#include <mgfx_js.h>
#include <mgfx_canvas.h>
#include <mgfx_resources.h>
#include <mgfx_widget_context.h>
#include <mgfx_controls_vector.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMgr.h>
#include <include/core/SkPathEffect.h>
#include <include/effects/SkDashPathEffect.h>
#ifdef __APPLE__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wimport-preprocessor-directive-pedantic"
#include <include/ports/SkFontMgr_mac_ct.h>
#pragma clang diagnostic pop
#elif defined(_WIN32)
#include <include/ports/SkFontMgr_directwrite.h>
#elif defined(__linux__)
#include <include/ports/SkFontMgr_fontconfig.h>
#else
#include <include/ports/SkFontMgr_empty.h>
#endif
#endif

#include <iostream>
#include <filesystem>
#include <chrono>
#include <cstring>
#include <functional>
#include <algorithm>
#include <SDL3/SDL_keycode.h>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#ifdef MGFX_HAS_JS
namespace {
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
        case SDLK_PAGEUP: return mgfx::WidgetKey::PageUp;
        case SDLK_PAGEDOWN: return mgfx::WidgetKey::PageDown;
        default: return mgfx::WidgetKey::Unknown;
    }
}
} // namespace
#endif

void printUsage(const char* progName) {
    std::cerr << "Usage: " << progName << " [options] [script.js]\n";
    std::cerr << "\nIf no script is provided, launches in drop mode where you can\n";
    std::cerr << "drag and drop .js files onto the window to load them.\n";
    std::cerr << "\nOptions:\n";
    std::cerr << "  -s, --screenshot <path>  Save screenshot to file (PNG or JPG)\n";
    std::cerr << "  -f, --frame <N>          Capture frame N (default: 1)\n";
    std::cerr << "  -q, --quality <N>        JPEG quality 1-100 (default: 90)\n";
    std::cerr << "  -w, --width <N>          Window width (default: 800)\n";
    std::cerr << "  -h, --height <N>         Window height (default: 600)\n";
    std::cerr << "  --help                   Show this help message\n";
    std::cerr << "\nExamples:\n";
    std::cerr << "  " << progName << "                                    # Launch in drop mode\n";
    std::cerr << "  " << progName << " js_canvas_scripts/breakout.js\n";
    std::cerr << "  " << progName << " -s output.png js_canvas_scripts/demo.js\n";
    std::cerr << "  " << progName << " -s output.jpg -f 60 -q 95 js_canvas_scripts/animation.js\n";
}

#ifdef MGFX_HAS_GRAPHITE
void drawLauncherUI(SkCanvas* canvas, float width, float height, bool isDragOver) {
    // Dark background
    SkPaint bgPaint;
    bgPaint.setColor(SkColorSetRGB(0x1a, 0x1a, 0x2e));
    canvas->drawRect(SkRect::MakeWH(width, height), bgPaint);

    // Calculate drop zone rectangle (centered, with padding)
    float padding = 60.0f;
    float boxWidth = std::min(400.0f, width - padding * 2);
    float boxHeight = std::min(200.0f, height - padding * 2);
    float boxX = (width - boxWidth) / 2.0f;
    float boxY = (height - boxHeight) / 2.0f;
    SkRect dropZone = SkRect::MakeXYWH(boxX, boxY, boxWidth, boxHeight);

    // Dashed border
    SkPaint borderPaint;
    borderPaint.setStyle(SkPaint::kStroke_Style);
    borderPaint.setColor(isDragOver ? SkColorSetRGB(0x4E, 0xCD, 0xC4) : SkColorSetRGB(0x66, 0x66, 0x88));
    borderPaint.setStrokeWidth(isDragOver ? 3.0f : 2.0f);
    const SkScalar dashIntervals[] = {10.0f, 6.0f};
    borderPaint.setPathEffect(SkDashPathEffect::Make(SkSpan(dashIntervals), 0.0f));
    canvas->drawRoundRect(dropZone, 12, 12, borderPaint);

    // Get platform-specific font manager
#ifdef __APPLE__
    auto fontMgr = SkFontMgr_New_CoreText(nullptr);
#elif defined(_WIN32)
    auto fontMgr = SkFontMgr_New_DirectWrite();
#elif defined(__linux__)
    auto fontMgr = SkFontMgr_New_FontConfig(nullptr, nullptr);
#else
    auto fontMgr = SkFontMgr_New_Custom_Empty();
#endif
    SkFont titleFont(fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal()), 24);
    SkFont subtitleFont(fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal()), 14);

    // Main text: "Drop .js file here"
    SkPaint textPaint;
    textPaint.setColor(isDragOver ? SkColorSetRGB(0x4E, 0xCD, 0xC4) : SkColorSetRGB(0xcc, 0xcc, 0xdd));
    const char* mainText = "Drop .js file here";
    SkRect textBounds;
    titleFont.measureText(mainText, strlen(mainText), SkTextEncoding::kUTF8, &textBounds);
    float textX = (width - textBounds.width()) / 2;
    float textY = boxY + boxHeight / 2 - 10;
    canvas->drawString(mainText, textX, textY, titleFont, textPaint);

    // Subtitle text
    textPaint.setColor(SkColorSetRGB(0x88, 0x88, 0x99));
    const char* subText = "or run with: js_canvas_demo script.js";
    subtitleFont.measureText(subText, strlen(subText), SkTextEncoding::kUTF8, &textBounds);
    textX = (width - textBounds.width()) / 2;
    textY = boxY + boxHeight / 2 + 25;
    canvas->drawString(subText, textX, textY, subtitleFont, textPaint);
}
#endif

int main(int argc, char* argv[]) {
#ifndef MGFX_HAS_JS
    std::cerr << "This example requires MGFX_ENABLE_JS to be enabled.\n";
    std::cerr << "Reconfigure with: cmake -B build -DMGFX_ENABLE_JS=ON\n";
    return 1;
#else
    // Parse command line arguments
    std::filesystem::path scriptPath;  // Empty = launcher mode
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

    // State variables
    bool launcherMode = scriptPath.empty();
    bool isDragOver = false;
    std::filesystem::path currentScriptPath;

    // Create MGFX context and window
    mgfx::Config config;
    config.title = "MGFX JS Canvas Demo";
    config.width = windowWidth;
    config.height = windowHeight;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif

    mgfx::Context ctx(config);
    auto* window = ctx.windows()[0];

    // Create JavaScript context, resource manager, and widget context
    std::unique_ptr<mgfx::JsContext> jsCtx;
    std::unique_ptr<mgfx::ResourceManager> resources;
    std::unique_ptr<mgfx::WidgetContext> widgetContext;

    // Helper to load a script
    std::function<bool(const std::filesystem::path&)> loadScript =
        [&](const std::filesystem::path& path) -> bool {
        auto absolutePath = std::filesystem::absolute(path);
        auto basePath = absolutePath.parent_path();

        // Create or reset JavaScript context
        jsCtx = std::make_unique<mgfx::JsContext>(window);
        jsCtx->setBasePath(basePath);

        // Create resource manager
        resources = std::make_unique<mgfx::ResourceManager>(basePath.string());
        jsCtx->setResourceManager(resources.get());

        // Create widget context and register JS bindings
        widgetContext = std::make_unique<mgfx::WidgetContext>(window);
        mgfx::registerWidgetBindings(*jsCtx, *widgetContext);

        // Set error callback
        jsCtx->setErrorCallback([](const std::string& message, const std::string& stack) {
            std::cerr << "\n[JS Error] " << message << "\n";
            if (!stack.empty()) {
                std::cerr << stack << "\n";
            }
        });

        // Load the module
        if (!jsCtx->loadModule(absolutePath.filename().string())) {
            std::cerr << "Failed to load: " << path << "\n";
            jsCtx.reset();
            resources.reset();
            return false;
        }

        currentScriptPath = absolutePath;
        launcherMode = false;
        std::cout << "Loaded: " << path << "\n";
        std::cout << "Press Ctrl+R (or Cmd+R on Mac) to reload the script.\n";
        return true;
    };

    // Enumerate scripts from scripts folder adjacent to executable
    std::vector<std::filesystem::path> availableScripts;
    int selectedScriptIndex = -1;

    auto refreshScriptList = [&]() {
        availableScripts.clear();
        selectedScriptIndex = -1;

        // Get executable directory
        std::filesystem::path exePath = std::filesystem::canonical(argv[0]);
        std::filesystem::path scriptsDir = exePath.parent_path() / "js_canvas_scripts";

        // macOS app bundle: look in Resources folder
#ifdef __APPLE__
        if (!std::filesystem::exists(scriptsDir)) {
            scriptsDir = exePath.parent_path().parent_path() / "Resources" / "js_canvas_scripts";
        }
#endif

        if (std::filesystem::exists(scriptsDir) && std::filesystem::is_directory(scriptsDir)) {
            for (const auto& entry : std::filesystem::directory_iterator(scriptsDir)) {
                if (entry.is_regular_file() && entry.path().extension() == ".js") {
                    availableScripts.push_back(entry.path());
                }
            }
            // Sort alphabetically by filename
            std::sort(availableScripts.begin(), availableScripts.end(),
                      [](const auto& a, const auto& b) {
                          return a.filename().string() < b.filename().string();
                      });
        }

        // Find currently loaded script in list
        if (!currentScriptPath.empty()) {
            for (size_t i = 0; i < availableScripts.size(); ++i) {
                if (std::filesystem::equivalent(availableScripts[i], currentScriptPath)) {
                    selectedScriptIndex = static_cast<int>(i);
                    break;
                }
            }
        }
    };

    refreshScriptList();

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
        ImGui::Begin("Scripts", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

        if (availableScripts.empty()) {
            ImGui::TextDisabled("No scripts found in js_canvas_scripts/");
        } else {
            ImGui::Text("Script:");
            ImGui::SameLine();

            // Store filename strings to keep them alive during combo
            std::vector<std::string> filenames;
            for (const auto& script : availableScripts) {
                filenames.push_back(script.filename().string());
            }

            if (ImGui::BeginCombo("##scripts", selectedScriptIndex >= 0 ? filenames[selectedScriptIndex].c_str() : "Select...")) {
                for (size_t i = 0; i < availableScripts.size(); ++i) {
                    bool isSelected = (static_cast<int>(i) == selectedScriptIndex);
                    if (ImGui::Selectable(filenames[i].c_str(), isSelected)) {
                        if (loadScript(availableScripts[i])) {
                            selectedScriptIndex = static_cast<int>(i);
                        }
                    }
                    if (isSelected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }
        }

        if (ImGui::Button("Refresh")) {
            refreshScriptList();
        }
        ImGui::SameLine();
        if (!currentScriptPath.empty() && ImGui::Button("Reload")) {
            loadScript(currentScriptPath);
        }
        ImGui::SameLine();
        if (!currentScriptPath.empty() && ImGui::Button("Edit")) {
            std::string cmd;
#ifdef __APPLE__
            cmd = "open \"" + currentScriptPath.string() + "\"";
#elif defined(_WIN32)
            cmd = "start \"\" \"" + currentScriptPath.string() + "\"";
#else
            cmd = "xdg-open \"" + currentScriptPath.string() + "\"";
#endif
            std::system(cmd.c_str());
        }

        ImGui::Separator();
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);

        ImGui::End();
    });
#endif

    // Load initial script if provided
    if (!scriptPath.empty()) {
        if (!loadScript(scriptPath)) {
            return 1;
        }
        refreshScriptList();  // Update selection in dropdown
        if (!runOptions.screenshotPath.empty()) {
            std::cout << "Screenshot mode: capturing frame " << runOptions.screenshotFrame
                      << " to " << runOptions.screenshotPath << "\n";
        }
    } else {
        std::cout << "Launcher mode: drag and drop a .js file to run it.\n";
    }

    // Set up event handling
    window->setEventCallback([&](const mgfx::Event& event) {
        // Handle drop events
        if (event.type == mgfx::Event::Type::DropFile) {
            std::string droppedPath = event.drop.data ? event.drop.data : "";
            if (droppedPath.size() >= 3 &&
                droppedPath.substr(droppedPath.size() - 3) == ".js") {
                if (loadScript(droppedPath)) {
                    refreshScriptList();  // Update selection in dropdown
                }
            } else {
                std::cerr << "Only .js files are supported.\n";
            }
            isDragOver = false;
            return;
        }

        // Track drag state for UI highlight
        if (event.type == mgfx::Event::Type::DropBegin) {
            isDragOver = true;
            return;
        }
        if (event.type == mgfx::Event::Type::DropComplete) {
            isDragOver = false;
            return;
        }

        // Dispatch events to widget context for mouse/keyboard handling
        if (widgetContext) {
            switch (event.type) {
                case mgfx::Event::Type::MouseMotion: {
                    mgfx::Modifiers mods;  // Motion events don't have modifiers
                    widgetContext->dispatchMouseMove(event.motion.x, event.motion.y, mods);
                    break;
                }
                case mgfx::Event::Type::MouseButtonDown: {
                    mgfx::Modifiers mods;
                    mods.shift = !!(event.key.mod & mgfx::KeyMod::Shift);
                    mods.ctrl = !!(event.key.mod & mgfx::KeyMod::Ctrl);
                    mods.alt = !!(event.key.mod & mgfx::KeyMod::Alt);
                    mods.gui = !!(event.key.mod & mgfx::KeyMod::Gui);
                    widgetContext->dispatchMouseDown(
                        event.button.x, event.button.y,
                        static_cast<mgfx::MouseButton>(1 << (event.button.button - 1)), mods);
                    break;
                }
                case mgfx::Event::Type::MouseButtonUp: {
                    mgfx::Modifiers mods;
                    mods.shift = !!(event.key.mod & mgfx::KeyMod::Shift);
                    mods.ctrl = !!(event.key.mod & mgfx::KeyMod::Ctrl);
                    mods.alt = !!(event.key.mod & mgfx::KeyMod::Alt);
                    mods.gui = !!(event.key.mod & mgfx::KeyMod::Gui);
                    widgetContext->dispatchMouseUp(
                        event.button.x, event.button.y,
                        static_cast<mgfx::MouseButton>(1 << (event.button.button - 1)), mods);
                    break;
                }
                case mgfx::Event::Type::MouseWheel: {
                    mgfx::Modifiers mods;
                    widgetContext->dispatchMouseWheel(
                        event.wheel.mouseX, event.wheel.mouseY,
                        event.wheel.x, event.wheel.y, mods);
                    break;
                }
                case mgfx::Event::Type::KeyDown: {
                    mgfx::Modifiers mods;
                    mods.shift = !!(event.key.mod & mgfx::KeyMod::Shift);
                    mods.ctrl = !!(event.key.mod & mgfx::KeyMod::Ctrl);
                    mods.alt = !!(event.key.mod & mgfx::KeyMod::Alt);
                    mods.gui = !!(event.key.mod & mgfx::KeyMod::Gui);
                    widgetContext->dispatchKeyDown(sdlToWidgetKey(event.key.keycode), mods);
                    break;
                }
                case mgfx::Event::Type::KeyUp: {
                    mgfx::Modifiers mods;
                    mods.shift = !!(event.key.mod & mgfx::KeyMod::Shift);
                    mods.ctrl = !!(event.key.mod & mgfx::KeyMod::Ctrl);
                    mods.alt = !!(event.key.mod & mgfx::KeyMod::Alt);
                    mods.gui = !!(event.key.mod & mgfx::KeyMod::Gui);
                    widgetContext->dispatchKeyUp(sdlToWidgetKey(event.key.keycode), mods);
                    break;
                }
                default:
                    break;
            }
        }

        // Pass events to JavaScript (only if script is loaded)
        if (jsCtx) {
            jsCtx->dispatchEvent(event);
        }

        // Hot reload on Ctrl+R or Cmd+R
        bool hasCtrlOrCmd = !!(event.key.mod & mgfx::KeyMod::Ctrl) || !!(event.key.mod & mgfx::KeyMod::Gui);
        if (event.type == mgfx::Event::Type::KeyDown && event.key.keycode == 'r' && hasCtrlOrCmd) {
            if (!currentScriptPath.empty()) {
                std::cout << "Reloading JavaScript...\n";
                if (loadScript(currentScriptPath)) {
                    std::cout << "Reload successful.\n";
                }
            }
        }
    });

    // Track animation time
    static auto startTime = std::chrono::steady_clock::now();

#ifdef MGFX_HAS_GRAPHITE
    // Set up Skia Canvas rendering callback
    window->setSkiaRenderCallback([&](SkCanvas* skCanvas) {
        // Launcher mode: show drop UI
        if (launcherMode) {
            float scale = window->displayScale();
            skCanvas->save();
            skCanvas->scale(scale, scale);
            drawLauncherUI(skCanvas, window->width(), window->height(), isDragOver);
            skCanvas->restore();
            return;
        }

        // Script mode: render JavaScript canvas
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

        // Draw widgets on top
        if (widgetContext) {
            widgetContext->drawAll(canvas);
        }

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
