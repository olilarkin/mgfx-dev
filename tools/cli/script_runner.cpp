// JavaScript Canvas Example
// Demonstrates QuickJS JavaScript integration with Canvas API bindings

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_log.h>
#include "example_app.h"

#ifdef MGFX_HAS_JS
#include <mgfx/mgfx_js.h>
#include <mgfx/mgfx_canvas.h>
#include <mgfx/mgfx_resources.h>
#include "widget_input.h"
#include <mgfx/mgfx_controls_vector.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMgr.h>
#include <include/core/SkPathEffect.h>
#include <include/effects/SkDashPathEffect.h>
#include <mgfx/mgfx_fonts.h>
#endif

#include <iostream>
#include <fstream>
#include <filesystem>
#include <chrono>
#include <functional>
#include <algorithm>

#ifdef MGFX_CLI_SINGLE
#include "live.h"
#include "p5_adapters.h"
#include "project.h"
#include "raster.h"
#include "typescript.h"
#include "diagnostics.h"
#endif

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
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

#ifdef MGFX_HAS_JS
// Video frames are rendered at whatever speed the GPU manages, so a recording
// gets a clock that advances by one video frame per rendered frame. Dates keep
// today's date and advance with it. Audio keeps its own clock.
constexpr auto recordingClock = R"JS(
{
    const start = Date.now();
    const NativeDate = Date;
    const now = () => Math.floor(start + _performance_now());
    globalThis.performance = {now: () => _performance_now(), timeOrigin: start};
    NativeDate.now = now;
    globalThis.Date = new Proxy(NativeDate, {
        apply() { return new NativeDate(now()).toString(); },
        construct(target, args, ctor) {
            return Reflect.construct(target, args.length ? args : [now()], ctor);
        }
    });
}
)JS";
#endif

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

    auto fontMgr = mgfx::getFontManager();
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

#ifdef MGFX_CLI_SINGLE
// The mgfx CLI's launcher (tools/cli/main.cpp) is the program's main and calls this
// in the process it starts for the runtime.
int mgfxRuntimeMain(int argc, char* argv[]) {
#else
int main(int argc, char* argv[]) {
#endif
#ifndef MGFX_HAS_JS
    std::cerr << "This example requires MGFX_ENABLE_JS to be enabled.\n";
    std::cerr << "Reconfigure with: cmake -B build -DMGFX_ENABLE_JS=ON\n";
    return 1;
#else
#ifdef MGFX_CLI_RUNTIME
    constexpr bool cli = true;
#else
    constexpr bool cli = false;
#endif
    mgfx::ArgParser args(cli ? "mgfx run" : "js_canvas_demo", "JavaScript canvas scripting");
    bool watch = false;
    bool quiet = false;
    std::string title;
#ifdef MGFX_CLI_SINGLE
    mgfx_cli::Preset preset;
    bool live = false;
    args.addFlag("live", '\0', "Reload edits with parameter values and mgfx.state() data", &live);
    args.addString("params", '\0', "Apply JSON sketch parameters", &preset.input);
    args.addString("save-params", '\0', "Save final sketch parameters", &preset.output);
    std::string backend = "gpu", events;
    args.addString("backend", '\0', "gpu (default) or raster (windowless Canvas2D)", &backend);
    args.addString("events", '\0', "Replay a frame-numbered input file (raster only)", &events);
#endif
    if (cli) {
        args.clearShortName('q');
        args.clearShortName('w');
        args.addFlag("quiet", 'q', "Suppress standard output", &quiet);
        args.addFlag("watch", 'w', "Reload when the entry script changes", &watch);
        args.addString("title", '\0', "Window title", &title);
    }
    bool p5Mode = false;
    bool p5Sound = false;
    args.addFlag("p5-sound", '\0', "Run a p5.js sketch with p5.sound (requires LabSound)", &p5Sound);
    args.addFlag("p5", '\0', "Run a p5.js sketch (requires p5.min.js)", &p5Mode);
    bool noHighDPI = false;
    args.addFlag("no-hidpi", '\0', "Use physical pixel dimensions for reproducible captures", &noHighDPI);

    args.setDefaultQuality(90);  // Higher default for scripts

    // Add --engine flag for JavaScript engine selection
    std::string engineName;
    args.addString("engine", 'e', "JavaScript engine: quickjs, v8 or jsc (default: the one this build has)", &engineName);

    if (!args.parse(argc, argv, cli)) {
        if (args.help() && cli) {
            std::cerr << "      --diagnostics=json            Emit JSON Lines on stderr\n";
        }
        if (args.help() && !cli) {
            printJsCanvasUsage(argv[0]);
        }
        return args.help() ? 0 : 1;
    }

    if (quiet) {
#ifdef _WIN32
        FILE* stream = nullptr;
        freopen_s(&stream, "NUL", "w", stdout);
#else
        std::freopen("/dev/null", "w", stdout);
#endif
    }

    enum class ScriptMode { Module, P5, P5Sound };
    const auto cliMode = p5Sound ? ScriptMode::P5Sound : p5Mode ? ScriptMode::P5 : ScriptMode::Module;
    auto currentMode = cliMode;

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
        mgfx::log::diagnostic("warning", "usage", "Unknown engine: " + engineName + ". Using the one this build has.");
    }

    // Get script path from positional args
    std::filesystem::path scriptPath;
    if (cli && args.positionalArgs().size() != 1) {
        mgfx::log::diagnostic("error", "usage", "Expected one JavaScript entry file");
        return 1;
    }
    if (!args.positionalArgs().empty()) {
        scriptPath = args.positionalArgs()[0];
    }

    mgfx::RunOptions runOptions = args.toRunOptions();

#ifdef MGFX_CLI_SINGLE
    // The JSC adapter prints a module fallback notice and echoes every
    // exception to cerr. The child already reports exceptions via the JS
    // callback on stderr. Keep those duplicates out of the JSON stream.
    if (mgfx_cli::jsonDiagnostics() && mgfx::JsContext::defaultEngineType() == mgfx::JsEngineType::JavaScriptCore)
        std::cerr.setstate(std::ios_base::failbit);
    if (!std::filesystem::is_regular_file(scriptPath)) {
        mgfx_cli::report("input", "Cannot read script: " + scriptPath.string(), scriptPath.string());
        return 1;
    }
    if (backend == "raster")
        return mgfx_cli::runRaster(scriptPath, args, runOptions, events, preset);
    if (live) watch = true;
    if (backend != "gpu" || args.wasProvided("events")) {
        mgfx_cli::report("usage", "Expected --backend gpu or --backend raster. --events requires raster.");
        return 1;
    }
#endif

    // Auto-exit after screenshot
    if (!runOptions.screenshotPath.empty()) {
        runOptions.maxFrames = runOptions.screenshotFrame + 1;
    }

    // State variables
    bool launcherMode = scriptPath.empty();
    bool isDragOver = false;
    std::filesystem::path currentScriptPath;

    // While recording, the time scripts see is that of the video frame
    const bool recording = !runOptions.videoPath.empty();
    const double videoFrameMs = 1000.0 / (runOptions.videoFPS > 0 ? runOptions.videoFPS : 60);
    int64_t videoFrame = 0;

    // Create MGFX context and window
    mgfx::Config config;
    if (cli && title.empty()) title = scriptPath.stem().string();
    config.title = cli ? title.c_str() : "MGFX JS Canvas Demo";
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
#ifdef MGFX_CLI_SINGLE
    mgfx_cli::LiveReload reload;
    mgfx_cli::Sketch sketch;
    auto& [resources, widgetContext, jsCtx, scriptFailed] = sketch;
    bool manualReload = false;
    auto finishReload = [&] {
        if (!reload.pending()) return;
        const bool accepted = !scriptFailed;
        reload.finish(sketch);
        if (accepted) std::cout << "Reloaded: " << currentScriptPath << std::endl;
    };
#else
    std::unique_ptr<mgfx::ResourceManager> resources;
    std::unique_ptr<mgfx::WidgetContext> widgetContext;
    std::unique_ptr<mgfx::JsContext> jsCtx;
#endif
    js_canvas::WidgetInput widgetInput;  // Outlives reloads, like the keys held down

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

    const auto sketchesDir = scriptsDir / "p5" / "sketches";
    auto sketchMode = [](const std::filesystem::path& path) {
        const auto name = path.filename();
        return name == "synth.js" || name == "recorder.js" ? ScriptMode::P5Sound : ScriptMode::P5;
    };
    auto inputMode = [&](const std::filesystem::path& path) {
        std::error_code ec;
        return std::filesystem::equivalent(path.parent_path(), sketchesDir, ec) ? sketchMode(path) : cliMode;
    };
    auto loadP5 = [&](const std::filesystem::path& path, bool withSound) {
        auto library = path.parent_path() / "p5.min.js";
        if (!std::filesystem::exists(library))
            library = path.parent_path() / "node_modules" / "p5" / "lib" / "p5.min.js";
        if (!std::filesystem::exists(library))
            library = scriptsDir / "p5" / "p5.min.js";
        if (!std::filesystem::exists(library)) {
            mgfx::log::diagnostic("error", "input",
                std::string("Install p5.min.js beside the sketch or run python3 examples/p5_js/p5.py ") + argv[0]);
            return false;
        }
        auto execute = [&](const std::filesystem::path& file, const char* prefix, const char* suffix) {
            std::ifstream input(file, std::ios::binary);
            if (!input) {
                mgfx::log::diagnostic("error", "input", "Cannot open " + file.string());
                return false;
            }
            std::string source(std::istreambuf_iterator<char>{input}, {});
            return jsCtx->executeScript(prefix + source + suffix, file.string());
        };
        auto addon = library.parent_path() / "addons" / "p5.sound.js";
        if (withSound && !std::filesystem::exists(addon))
            addon = library.parent_path() / "p5.sound.js";
        if (withSound && !std::filesystem::exists(addon))
            addon = scriptsDir / "p5" / "p5.sound.js";
        if (withSound && !jsCtx->executeScript(
                "if (typeof AudioContext === 'undefined') throw Error('Build with -DMGFX_ENABLE_LABSOUND=ON');",
                "p5-sound")) return false;
        // The browser interfaces p5 uses: compiled into a single-file CLI,
        // beside the executable otherwise.
        auto adapter = [&](const char* name) {
#ifdef MGFX_CLI_SINGLE
            return jsCtx->executeScript(std::string(mgfx_cli::p5Adapter(name)), std::string("p5/") + name);
#else
            return execute(scriptsDir / "p5" / name, "", "");
#endif
        };
        return adapter("host.js") &&
               // The 1.x UMD build assigns window.p5. The 2.x IIFE declares
               // a wrapper-local var p5, which must survive script evaluation.
               execute(library, "(function(window, self, Intl){\n",
                       "\nif (typeof p5 === 'function') window.p5 = p5;"
                       "\n}).call(globalThis, globalThis, globalThis, __p5Intl);") &&
               (!withSound || adapter("sound.js")) &&
               (!withSound || execute(addon, "(function(window, self){\n", "\n}).call(globalThis, globalThis, globalThis);")) &&
               execute(path, "__installP5Resize();\n(function(window, self){\n", "\n__startP5(name => eval(name)); }).call(globalThis, globalThis, globalThis);");
    };

    // Helper to load a script
    auto loadScript = [&](const std::filesystem::path& path, ScriptMode mode) {
        auto absolutePath = std::filesystem::absolute(path);
        auto basePath = absolutePath.parent_path();

#ifdef MGFX_CLI_SINGLE
        if (live && jsCtx && !reload.begin(sketch, *window)) return false;
#endif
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
#ifdef MGFX_CLI_SINGLE
        scriptFailed = false;
        jsCtx->setErrorCallback([&, entry = path.string()](const std::string& message, const std::string& stack) {
            scriptFailed = true;
            mgfx_cli::scriptError(message, stack, entry);
            if (mgfx_cli::jsonDiagnostics() && !watch) ctx->quit();
        });
#else
        jsCtx->setErrorCallback([](const std::string& message, const std::string& stack) {
            std::cerr << "\n[JS Error] " << message << "\n";
            if (!stack.empty()) {
                std::cerr << stack << "\n";
            }
        });
#endif

        if (recording) {
            jsCtx->setVirtualTime(static_cast<double>(videoFrame) * videoFrameMs);
            jsCtx->executeScript(recordingClock, "recording-clock");
        }

        // Load the module
#ifdef MGFX_CLI_SINGLE
        bool loaded = false;
        try {
            const bool restoring = reload.pending();
            if (mode == ScriptMode::Module) {
                loaded = (restoring ? reload.restore(*jsCtx) : preset.prepare(*jsCtx)) &&
                         mgfx_cli::loadSketch(*jsCtx, absolutePath) &&
                         (restoring || preset.check(*jsCtx));
            } else {
                loaded = (!restoring || reload.restore(*jsCtx)) &&
                         loadP5(absolutePath, mode == ScriptMode::P5Sound);
            }
        } catch (const ModuleError& e) {
            mgfx_cli::report("compile", e.what(), path.string(), 0, 0, e.stack);
        } catch (const std::exception& e) {
            mgfx_cli::report("runtime", e.what(), path.string());
        }
        if (watch) reload.observe(absolutePath, live ? jsCtx.get() : nullptr);
        if (!loaded) scriptFailed = true;
        if (live && scriptFailed) {
            reload.finish(sketch);
            return false;
        }
#else
        const bool loaded = mode == ScriptMode::Module
            ? jsCtx->loadModule(absolutePath.filename().string())
            : loadP5(absolutePath, mode == ScriptMode::P5Sound);
#endif
        if (!loaded) {
            if (!mgfx::log::diagnosticSink) std::cerr << "Failed to load: " << path << "\n";
            jsCtx.reset();
            widgetContext.reset();
            resources.reset();
            launcherMode = true;
            return false;
        }

        currentMode = mode;
        currentScriptPath = absolutePath;
        launcherMode = false;
#ifdef MGFX_CLI_SINGLE
        if (reload.pending()) return true;  // Confirm only after the first frame.
#endif
        std::cout << "Loaded: " << path << "\n";
        std::cout << "Press Ctrl+R (or Cmd+R on Mac) to reload the script." << std::endl;
        return true;
    };

    // Enumerate scripts from scripts folder adjacent to executable.
    // Scripts in the root are shown at the top level; scripts in a
    // subdirectory (e.g. js_canvas_scripts/webgpu) are grouped into a submenu
    // named after that subdirectory.
    struct ScriptEntry {
        std::filesystem::path path;
        std::string category;
        ScriptMode mode;
        std::string unavailable;
    };
    std::vector<ScriptEntry> availableScripts;
    int selectedScriptIndex = -1;

    auto refreshScriptList = [&]() {
        if (cli) return;
        availableScripts.clear();
        selectedScriptIndex = -1;

        auto addScriptsFromDir = [&](const std::filesystem::path& dir, const std::string& category,
                                     ScriptMode mode = ScriptMode::Module) {
            if (!std::filesystem::is_directory(dir)) return;
            for (const auto& entry : std::filesystem::directory_iterator(dir)) {
                const auto& path = entry.path();
                if (!entry.is_regular_file() || path.extension() != ".js") continue;
                ScriptEntry script{path, category, mode, {}};
                if (mode != ScriptMode::Module) {
                    const auto name = path.filename();
                    if (name == "p5.min.js" || name == "p5.js" || name == "p5.sound.js") continue;
                    const bool bundled = dir == sketchesDir;
                    if (bundled || std::filesystem::exists(sketchesDir / name))
                        script.mode = sketchMode(path);
                    if (path == currentScriptPath) script.mode = currentMode;
                    if (bundled && !std::filesystem::exists(scriptsDir / "p5/p5.min.js"))
                        script.unavailable = "Run examples/p5_js/p5.py to install p5.js";
#ifndef MGFX_HAS_LABSOUND
                    else if (script.mode == ScriptMode::P5Sound)
                        script.unavailable = "Build with MGFX_ENABLE_LABSOUND=ON";
#endif
                    else if (name == "compare.js") {
#ifndef MGFX_HAS_SFX
                        script.unavailable = "Build with MGFX_ENABLE_SFX=ON";
#else
                        if (!std::filesystem::exists(dir / "lab.wav") || !std::filesystem::exists(dir / "rust.wav"))
                            script.unavailable = "Run the Web Audio probes and reinstall p5.js to add the WAVs";
#endif
                    }
                    // CLI sketches often come from the source copy of the bundled folder.
                    auto duplicate = std::find_if(availableScripts.begin(), availableScripts.end(),
                        [&](const ScriptEntry& s) { return s.category == category && s.path.filename() == name; });
                    if (duplicate != availableScripts.end()) {
                        if (path == currentScriptPath || (duplicate->path != currentScriptPath && script.unavailable.empty()))
                            *duplicate = std::move(script);
                        continue;
                    }
                }
                availableScripts.push_back(std::move(script));
            }
        };

        addScriptsFromDir(scriptsDir, "");
        addScriptsFromDir(scriptsDir / "webgpu", "WebGPU");
        addScriptsFromDir(sketchesDir, "p5.js", ScriptMode::P5);

        if (!currentScriptPath.empty()) {
            const auto dir = currentScriptPath.parent_path();
            std::error_code ec;
            if (!std::filesystem::equivalent(dir, scriptsDir, ec) &&
                !std::filesystem::equivalent(dir, scriptsDir / "webgpu", ec) &&
                !std::filesystem::equivalent(dir, sketchesDir, ec)) {
                addScriptsFromDir(dir, currentMode == ScriptMode::Module ? "" : "p5.js", currentMode);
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

#ifdef MGFX_HAS_IMGUI
    // A sketch can resize the window during setup. Load between frames, before
    // the next swap chain texture is acquired.
    auto queueScript = [&](std::filesystem::path path, ScriptMode mode) {
        ctx->postUpdate([&, path = std::move(path), mode] {
            if (loadScript(path, mode)) refreshScriptList();
        });
    };
    window->setImGuiCallback([&]() {
        if (cli) {
            if (jsCtx) jsCtx->callImGuiRender();
            return;
        }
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
                // Collect categories in first-seen order
                std::vector<std::string> categories;
                for (const auto& script : availableScripts) {
                    if (script.category.empty()) continue;
                    if (std::find(categories.begin(), categories.end(), script.category) == categories.end()) {
                        categories.push_back(script.category);
                    }
                }

                // Show folders before the long list of individual scripts.
                for (const auto& category : categories) {
                    if (ImGui::BeginMenu(category.c_str())) {
                        // The combo scrollbar overlaps the left edge of the fly-out.
                        const float inset = ImGui::GetStyle().ScrollbarSize;
                        ImGui::Indent(inset);
                        for (size_t i = 0; i < availableScripts.size(); ++i) {
                            if (availableScripts[i].category != category) continue;
                            bool isSelected = (static_cast<int>(i) == selectedScriptIndex);
                            const auto& script = availableScripts[i];
                            if (ImGui::MenuItem(filenames[i].c_str(), nullptr, isSelected, script.unavailable.empty())) {
                                // Defer script loading until after ImGui frame completes
                                queueScript(script.path, script.mode);
                                ImGui::CloseCurrentPopup();
                            }
                            if (!script.unavailable.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                                ImGui::SetTooltip("%s", script.unavailable.c_str());
                        }
                        ImGui::Unindent(inset);
                        ImGui::EndMenu();
                    }
                }
                if (!categories.empty()) ImGui::Separator();
                for (size_t i = 0; i < availableScripts.size(); ++i) {
                    if (!availableScripts[i].category.empty()) continue;
                    bool isSelected = (static_cast<int>(i) == selectedScriptIndex);
                    if (ImGui::Selectable(filenames[i].c_str(), isSelected)) {
                        // Defer script loading until after ImGui frame completes
                        queueScript(availableScripts[i].path, availableScripts[i].mode);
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
            // Defer reload until after ImGui frame completes
            queueScript(currentScriptPath, currentMode);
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
        if (!loadScript(scriptPath, inputMode(scriptPath))) {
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
        if (!cli && event.type == mgfx::Event::Type::DropFile) {
            std::string droppedPath = event.drop.data ? event.drop.data : "";
            if (droppedPath.size() >= 3 &&
                droppedPath.substr(droppedPath.size() - 3) == ".js") {
                if (loadScript(droppedPath, inputMode(droppedPath))) {
                    refreshScriptList();  // Update selection in dropdown
                }
            } else {
                mgfx::log::diagnostic("warning", "input", "Only .js files are supported.");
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

        widgetInput.dispatch(widgetContext.get(), event);

        // Pass events to JavaScript (only if script is loaded)
        if (jsCtx) {
            jsCtx->dispatchEvent(event);
        }

        // Hot reload on Ctrl+R or Cmd+R
        bool hasCtrlOrCmd = !!(event.key.mod & mgfx::KeyMod::Ctrl) || !!(event.key.mod & mgfx::KeyMod::Gui);
        if (event.type == mgfx::Event::Type::KeyDown && event.key.keycode == 'r' && hasCtrlOrCmd) {
            if (!currentScriptPath.empty()) {
#ifdef MGFX_CLI_SINGLE
                if (live) {
                    manualReload = true;
                    return;
                }
#endif
                std::cout << "Reloading JavaScript...\n";
                if (loadScript(currentScriptPath, currentMode)) {
                    std::cout << "Reload successful.\n";
                }
            }
        }
    });

    // Track animation time
    static auto startTime = std::chrono::steady_clock::now();
#ifdef MGFX_CLI_SINGLE
    auto nextCheck = startTime;
#endif
    // Set up Skia Canvas rendering callback
    window->setSkiaRenderCallback([&](SkCanvas* skCanvas) {
#ifdef MGFX_CLI_SINGLE
        if (reload.pending()) {
            // Retire a context between frames, after the overlay and UI callbacks.
            ctx->postUpdate(finishReload);
        } else if (watch && (manualReload || std::chrono::steady_clock::now() >= nextCheck)) {
            nextCheck = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
            if (reload.changed() || manualReload) {
                manualReload = false;
                ctx->postUpdate([&] { loadScript(currentScriptPath, currentMode); });
            }
        }
#endif
        // Launcher mode: show drop UI
        if (launcherMode) {
            if (cli) return;
            float scale = window->effectiveScale();
            skCanvas->save();
            skCanvas->scale(scale, scale);
            drawLauncherUI(skCanvas, static_cast<float>(window->width()), static_cast<float>(window->height()), isDragOver);
            skCanvas->restore();
            return;
        }

        // Get current timestamp in milliseconds
        double timestamp;
        if (recording) {
            timestamp = static_cast<double>(videoFrame++) * videoFrameMs;
            jsCtx->setVirtualTime(timestamp);
        } else {
            timestamp = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - startTime).count();
        }

        // WebGPU JS mode: skip Skia rendering, let WebGPU handle it
        if (jsCtx->isWebGPUModeActive()) {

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

    // Run the event loop
#ifdef MGFX_CLI_SINGLE
    if (scriptFailed && mgfx_cli::jsonDiagnostics() && !watch) return 1;
#endif
    args.startTracing();
    ctx->run(runOptions);
    args.stopTracing();
#ifdef MGFX_CLI_SINGLE
    finishReload();
    if (scriptFailed && mgfx_cli::jsonDiagnostics()) return 1;
    if (jsCtx && !preset.save(*jsCtx)) return 1;
#endif
    return 0;
#endif
}
