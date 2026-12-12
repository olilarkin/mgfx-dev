// JavaScript Canvas Example
// Demonstrates QuickJS JavaScript integration with Canvas API bindings

#include <mgfx.h>
#include "../common/example_app.h"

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
#include <include/ports/SkTypeface_win.h>
#elif defined(__linux__)
#include <include/ports/SkFontMgr_fontconfig.h>
#include <include/core/SkFontScanner.h>
#else
#include <include/ports/SkFontMgr_empty.h>
#endif
#endif

#include <iostream>
#include <fstream>
#include <filesystem>
#include <chrono>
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

// Custom printUsage with js_canvas-specific examples
void printJsCanvasUsage(const char* progName) {
    std::cerr << "\nIf no script is provided, launches in drop mode where you can\n";
    std::cerr << "drag and drop .js files onto the window to load them.\n";
    std::cerr << "\nExamples:\n";
    std::cerr << "  " << progName << "                                    # Launch in drop mode\n";
    std::cerr << "  " << progName << " --p5 sketch.js\n";
    std::cerr << "  " << progName << " js_canvas_scripts/breakout.js\n";
    std::cerr << "  " << progName << " -s output.png js_canvas_scripts/demo.js\n";
    std::cerr << "  " << progName << " -s output.jpg --screenshot-frame 60 -q 95 js_canvas_scripts/animation.js\n";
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
    mgfx::ArgParser args("js_canvas_demo", "JavaScript canvas scripting");
    bool p5Mode = false;
    bool p5Sound = false;
    args.addFlag("p5-sound", '\0', "Run a p5.js sketch with p5.sound (requires LabSound)", &p5Sound);
    args.addFlag("p5", '\0', "Run a p5.js 1.x sketch (requires p5.min.js)", &p5Mode);
    bool noHighDPI = false;
    args.addFlag("no-hidpi", '\0', "Use physical pixel dimensions for reproducible captures", &noHighDPI);

    // Add --engine flag for JavaScript engine selection
    std::string engineName;
    args.addString("engine", 'e', "JavaScript engine: quickjs, v8 or jsc (default: the one this build has)", &engineName);

    if (!args.parse(argc, argv)) {
        if (args.help()) {
            printJsCanvasUsage(argv[0]);
        }
        return args.help() ? 0 : 1;
    }

    if (p5Sound) p5Mode = true;

    // Set JavaScript engine type
    if (engineName == "v8" || engineName == "V8") {
        mgfx::JsContext::setDefaultEngineType(mgfx::JsEngineType::V8);
        std::cout << "Using V8 JavaScript engine\n";
    } else if (engineName == "jsc" || engineName == "JSC" || engineName == "javascriptcore") {
        mgfx::JsContext::setDefaultEngineType(mgfx::JsEngineType::JavaScriptCore);
        std::cout << "Using JavaScriptCore engine\n";
    } else if (engineName == "quickjs" || engineName == "QuickJS") {
        mgfx::JsContext::setDefaultEngineType(mgfx::JsEngineType::QuickJS);
    } else if (!engineName.empty()) {
        std::cerr << "Unknown engine: " << engineName << ". Using the one this build has.\n";
    }

    // Get script path from positional args
    std::filesystem::path scriptPath;
    if (!args.positionalArgs().empty()) {
        scriptPath = args.positionalArgs()[0];
    }

    // Build RunOptions with js_canvas-specific quality default
    mgfx::RunOptions runOptions = args.toRunOptions();
    if (!args.wasProvided("quality")) {
        runOptions.jpegQuality = 90;  // Higher default for js_canvas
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
    config.highDPI = !noHighDPI;
    config.width = 800;   // Default width
    config.height = 600;  // Default height
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];

    // Create JavaScript context, resource manager, and widget context
    std::unique_ptr<mgfx::JsContext> jsCtx;
    std::unique_ptr<mgfx::ResourceManager> resources;
    std::unique_ptr<mgfx::WidgetContext> widgetContext;

    // Resolve the stable scripts root adjacent to the executable
    // (in a browser there is no executable file: argv[0] is a name only)
    std::error_code exeEc;
    std::filesystem::path exePath = std::filesystem::canonical(argv[0], exeEc);
    if (exeEc) exePath = std::filesystem::absolute(argv[0], exeEc).lexically_normal();
    std::filesystem::path scriptsDir = exePath.parent_path() / "js_canvas_scripts";

    // macOS app bundle: look in Resources folder
#ifdef __APPLE__
    if (!std::filesystem::exists(scriptsDir)) {
        scriptsDir = exePath.parent_path().parent_path() / "Resources" / "js_canvas_scripts";
    }
#endif

    auto loadP5 = [&](const std::filesystem::path& path) {
        auto library = path.parent_path() / "p5.min.js";
        if (!std::filesystem::exists(library))
            library = path.parent_path() / "node_modules" / "p5" / "lib" / "p5.min.js";
        if (!std::filesystem::exists(library))
            library = scriptsDir / "p5" / "p5.min.js";
        if (!std::filesystem::exists(library)) {
            std::cerr << "Install p5.js 1.x beside the sketch or run python3 examples/p5_js/p5.py "
                      << argv[0] << "\n";
            return false;
        }
        auto execute = [&](const std::filesystem::path& file, const char* prefix, const char* suffix) {
            std::ifstream input(file, std::ios::binary);
            if (!input) {
                std::cerr << "Cannot open " << file << "\n";
                return false;
            }
            std::string source(std::istreambuf_iterator<char>{input}, {});
            return jsCtx->executeScript(prefix + source + suffix, file.string());
        };
        auto addon = library.parent_path() / "addons" / "p5.sound.js";
        if (p5Sound && !std::filesystem::exists(addon))
            addon = library.parent_path() / "p5.sound.js";
        if (p5Sound && !std::filesystem::exists(addon))
            addon = scriptsDir / "p5" / "p5.sound.js";
        if (p5Sound && !jsCtx->executeScript(
                "if (typeof AudioContext === 'undefined') throw Error('Build with -DMGFX_ENABLE_LABSOUND=ON');",
                "p5-sound")) return false;
        return execute(scriptsDir / "p5" / "host.js", "", "") &&
               execute(library, "(function(window, self){\n", "\n}).call(globalThis, globalThis, globalThis);") &&
               (!p5Sound || execute(scriptsDir / "p5" / "sound.js", "", "")) &&
               (!p5Sound || execute(addon, "(function(window, self){\n", "\n}).call(globalThis, globalThis, globalThis);")) &&
               execute(path, "__installP5Resize();\n(function(window, self){\n", "\n__startP5(name => eval(name)); }).call(globalThis, globalThis, globalThis);");
    };

    // Helper to load a script
    std::function<bool(const std::filesystem::path&)> loadScript =
        [&](const std::filesystem::path& path) -> bool {
        auto absolutePath = std::filesystem::absolute(path);
        auto basePath = absolutePath.parent_path();

        // Reset window state before destroying old context
        window->setAspectRatio(0, 0);

        // Create or reset JavaScript context (with Context* for multi-window support)
        jsCtx = std::make_unique<mgfx::JsContext>(ctx.get(), window);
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
        if (!(p5Mode ? loadP5(absolutePath) : jsCtx->loadModule(absolutePath.filename().string()))) {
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

    // Enumerate scripts from scripts folder adjacent to executable.
    // Scripts in the root are shown at the top level; scripts in a
    // subdirectory (e.g. js_canvas_scripts/webgpu) are grouped into a submenu
    // named after that subdirectory.
    struct ScriptEntry {
        std::filesystem::path path;
        std::string category;  // "" = top level, otherwise submenu name
    };
    std::vector<ScriptEntry> availableScripts;
    int selectedScriptIndex = -1;

    auto refreshScriptList = [&]() {
        availableScripts.clear();
        selectedScriptIndex = -1;

        auto addScriptsFromDir = [&](const std::filesystem::path& dir, const std::string& category) {
            if (std::filesystem::exists(dir) && std::filesystem::is_directory(dir)) {
                for (const auto& entry : std::filesystem::directory_iterator(dir)) {
                    if (entry.is_regular_file() && entry.path().extension() == ".js") {
                        // Avoid duplicates (by full path)
                        bool exists = false;
                        for (const auto& existing : availableScripts) {
                            if (existing.path == entry.path()) {
                                exists = true;
                                break;
                            }
                        }
                        if (!exists) {
                            availableScripts.push_back({entry.path(), category});
                        }
                    }
                }
            }
        };

        // Canvas 2D scripts at the top level, WebGPU scripts in a submenu
        addScriptsFromDir(scriptsDir, "");
        addScriptsFromDir(scriptsDir / "webgpu", "WebGPU");

        // Also include siblings of an externally-loaded script (CLI arg / drag-drop)
        if (!currentScriptPath.empty()) {
            std::filesystem::path scriptDir = std::filesystem::path(currentScriptPath).parent_path();
            std::error_code ec;
            if (!std::filesystem::equivalent(scriptDir, scriptsDir, ec) &&
                !std::filesystem::equivalent(scriptDir, scriptsDir / "webgpu", ec)) {
                addScriptsFromDir(scriptDir, "");
            }
        }

        // Sort alphabetically by filename
        std::sort(availableScripts.begin(), availableScripts.end(),
                  [](const ScriptEntry& a, const ScriptEntry& b) {
                      return a.path.filename().string() < b.path.filename().string();
                  });

        // Find currently loaded script in list
        if (!currentScriptPath.empty()) {
            for (size_t i = 0; i < availableScripts.size(); ++i) {
                try {
                    if (std::filesystem::equivalent(availableScripts[i].path, currentScriptPath)) {
                        selectedScriptIndex = static_cast<int>(i);
                        break;
                    }
                } catch (...) {}
            }
        }
    };

    refreshScriptList();

    // Deferred script loading - avoid loading during ImGui callbacks
    // (loading scripts can resize window which corrupts ImGui state mid-frame)
    std::filesystem::path pendingScriptLoad;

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
                filenames.push_back(script.path.filename().string());
            }

            if (ImGui::BeginCombo("##scripts", selectedScriptIndex >= 0 ? filenames[selectedScriptIndex].c_str() : "Select...")) {
                // Top-level (uncategorized) scripts first
                for (size_t i = 0; i < availableScripts.size(); ++i) {
                    if (!availableScripts[i].category.empty()) continue;
                    bool isSelected = (static_cast<int>(i) == selectedScriptIndex);
                    if (ImGui::Selectable(filenames[i].c_str(), isSelected)) {
                        // Defer script loading until after ImGui frame completes
                        pendingScriptLoad = availableScripts[i].path;
                    }
                    if (isSelected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }

                // Collect categories in first-seen order
                std::vector<std::string> categories;
                for (const auto& script : availableScripts) {
                    if (script.category.empty()) continue;
                    if (std::find(categories.begin(), categories.end(), script.category) == categories.end()) {
                        categories.push_back(script.category);
                    }
                }

                // Each category becomes a fly-out submenu
                for (const auto& category : categories) {
                    if (ImGui::BeginMenu(category.c_str())) {
                        for (size_t i = 0; i < availableScripts.size(); ++i) {
                            if (availableScripts[i].category != category) continue;
                            bool isSelected = (static_cast<int>(i) == selectedScriptIndex);
                            if (ImGui::MenuItem(filenames[i].c_str(), nullptr, isSelected)) {
                                // Defer script loading until after ImGui frame completes
                                pendingScriptLoad = availableScripts[i].path;
                                ImGui::CloseCurrentPopup();
                            }
                        }
                        ImGui::EndMenu();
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
            // Defer reload until after ImGui frame completes
            pendingScriptLoad = currentScriptPath;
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
            [[maybe_unused]] int result = std::system(cmd.c_str());
        }

        ImGui::Separator();
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);

        ImGui::End();

        // Call JavaScript ImGui render callback (for user-defined ImGui UI)
        if (jsCtx) {
            jsCtx->callImGuiRender();
        }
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

#ifdef MGFX_HAS_GRAPHITE
    // Track animation time
    static auto startTime = std::chrono::steady_clock::now();
    // Set up Skia Canvas rendering callback
    window->setSkiaRenderCallback([&](SkCanvas* skCanvas) {
        // Process deferred script loading (must happen outside ImGui callback)
        if (!pendingScriptLoad.empty()) {
            auto pathToLoad = pendingScriptLoad;
            pendingScriptLoad.clear();
            if (loadScript(pathToLoad)) {
                refreshScriptList();  // Update selection in dropdown
            }
        }

        // Launcher mode: show drop UI
        if (launcherMode) {
            float scale = window->effectiveScale();
            skCanvas->save();
            skCanvas->scale(scale, scale);
            drawLauncherUI(skCanvas, static_cast<float>(window->width()), static_cast<float>(window->height()), isDragOver);
            skCanvas->restore();
            return;
        }

        // WebGPU JS mode: skip Skia rendering, let WebGPU handle it
        if (jsCtx && jsCtx->isWebGPUModeActive()) {
            // Get current timestamp in milliseconds
            auto now = std::chrono::steady_clock::now();
            double timestamp = std::chrono::duration<double, std::milli>(now - startTime).count();

            // Process timers and animation frames (WebGPU rendering happens here)
            jsCtx->processTimers();
            jsCtx->processAnimationFrame(timestamp);
            return;
        }

        // Script mode: render JavaScript canvas
        float scale = window->effectiveScale();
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

    // Set up overlay render callback (renders AFTER post-processing, BEFORE ImGui)
    // Use this for HUD elements that should NOT be affected by CRT/bloom effects
    window->setOverlayRenderCallback([&](SkCanvas* skCanvas) {
        // Skip if no script is loaded
        if (!jsCtx) return;

        float scale = window->effectiveScale();
        skCanvas->save();
        skCanvas->scale(scale, scale);

        // Create Canvas2D wrapper for overlay rendering
        mgfx::Canvas2D overlayCanvas(skCanvas);

        // Set the overlay canvas for JS to use
        jsCtx->setOverlayCanvas(&overlayCanvas);

        // Call JavaScript overlay render callback
        jsCtx->callOverlayRender();

        // Clear overlay canvas reference
        jsCtx->setOverlayCanvas(nullptr);

        skCanvas->restore();
    });
#else
    std::cerr << "Warning: MGFX_HAS_GRAPHITE not defined, Canvas2D rendering unavailable.\n";
#endif

    // Run the event loop
    ctx->run(runOptions);

    return 0;
#endif
}
