/**
 * @file main.cpp
 * @brief Chuck Live Coding Demo with JavaScript Visualization
 *
 * Demonstrates Chuck + JavaScript integration:
 * - Monaco editor for .ck (audio) and .js (visuals) files
 * - Chuck audio synthesis with global sync variables
 * - JavaScript visualization using Canvas 2D API
 * - Hot reload for both audio and visuals
 *
 * Usage:
 *   ./chuck_demo                              # Load default scripts
 *   ./chuck_demo audio.ck                     # Custom audio script
 *   ./chuck_demo audio.ck visual.js           # Custom audio + visual
 *   ./chuck_demo --video out.mp4 --frames 600 # Offline render
 */

#include "example_app.h"
#include <mgfx.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <chrono>
#include <iomanip>

#ifdef MGFX_HAS_CHUCK
#include <mgfx_chuck.h>
#endif

#ifdef MGFX_HAS_JS
#include "mgfx_js.h"
#include "mgfx_canvas.h"
#endif

#ifdef MGFX_HAS_WEBVIEW
#include "mgfx_subview.h"
#include "mgfx_webview_subview.h"
#endif

#ifdef MGFX_HAS_GRAPHITE
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#endif

#include <cmath>

namespace {

// Read file content
std::string readFile(const std::filesystem::path& path) {
    std::ifstream f(path);
    if (!f.is_open()) return "";
    std::stringstream buf;
    buf << f.rdbuf();
    return buf.str();
}

// Write file content
bool writeFile(const std::filesystem::path& path, const std::string& content) {
    std::ofstream f(path);
    if (!f.is_open()) return false;
    f << content;
    return true;
}

// Escape string for JavaScript
std::string escapeJS(const std::string& s) {
    std::string result;
    result.reserve(s.size() * 2);
    for (char c : s) {
        switch (c) {
            case '\\': result += "\\\\"; break;
            case '"': result += "\\\""; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default: result += c; break;
        }
    }
    return result;
}

// Unescape string from JavaScript
std::string unescapeJS(const std::string& s) {
    std::string result;
    result.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            switch (s[i + 1]) {
                case '\\': result += '\\'; ++i; break;
                case '"': result += '"'; ++i; break;
                case 'n': result += '\n'; ++i; break;
                case 'r': result += '\r'; ++i; break;
                case 't': result += '\t'; ++i; break;
                default: result += s[i]; break;
            }
        } else {
            result += s[i];
        }
    }
    return result;
}

// Simple JSON string extraction
std::string extractJsonString(const std::string& json, const std::string& key) {
    std::string searchKey = "\"" + key + "\":\"";
    auto start = json.find(searchKey);
    if (start == std::string::npos) return "";
    start += searchKey.length();

    std::string result;
    bool escaped = false;
    for (size_t i = start; i < json.size(); ++i) {
        if (escaped) {
            result += json[i];
            escaped = false;
        } else if (json[i] == '\\') {
            result += json[i];
            escaped = true;
        } else if (json[i] == '"') {
            break;
        } else {
            result += json[i];
        }
    }
    return result;
}

// Default Chuck code
const char* DEFAULT_CHUCK_CODE = R"(
// Beat-synced audio synthesis
// Global variables exposed to JavaScript visualization
global float gBPM;
global float gBeat;
global int gBar;
global float gPhase;
global float gFreq;

// Set tempo
120.0 => gBPM;
gBPM / 60.0 => float beatsPerSecond;
second / beatsPerSecond => dur beatDur;

// Create synth
SinOsc sine => ADSR env => dac;
env.set(10::ms, 50::ms, 0.3, 100::ms);

// Bass frequencies (C minor pentatonic)
[130.81, 155.56, 174.61, 196.0, 233.08] @=> float bassNotes[];

// Main loop
0 => int beatCount;
while (true) {
    // Update sync globals (read by JavaScript)
    (beatCount % 4) => int beatInBar;
    beatInBar => gBeat;
    beatCount / 4 => gBar;

    // Select note
    bassNotes[gBar % bassNotes.size()] => float freq;
    freq => gFreq;
    freq => sine.freq;

    // Trigger note
    env.keyOn();

    // Animate phase within beat
    now => time beatStart;
    while (now < beatStart + beatDur) {
        (now - beatStart) / beatDur => gPhase;
        1::ms => now;
    }

    env.keyOff();
    beatCount++;
}
)";

// Default JavaScript visualization
const char* DEFAULT_JS_CODE = R"(
// Beat-synced visualization
// chuck.beat, chuck.phase, chuck.bar, chuck.bpm, chuck.freq, chuck.canvasWidth, chuck.canvasHeight
// are updated each frame by C++

function draw(timestamp) {
    // Get canvas dimensions (updated by C++ each frame)
    const width = chuck.canvasWidth || ctx.canvas.width;
    const height = chuck.canvasHeight || ctx.canvas.height;
    const cx = width / 2;
    const cy = height / 2;

    // Get Chuck sync data (updated by C++ each frame)
    const beat = chuck.beat;
    const phase = chuck.phase;
    const bar = chuck.bar;
    const bpm = chuck.bpm;
    const freq = chuck.freq;

    // Beat pulse effect
    const pulse = Math.pow(1 - phase, 3);

    // Clear background
    ctx.fillStyle = '#14141e';
    ctx.fillRect(0, 0, width, height);

    // Draw beat indicator circles
    for (let i = 0; i < 4; i++) {
        const angle = (i * Math.PI / 2) - Math.PI / 2;
        const dist = 150;
        const x = cx + Math.cos(angle) * dist;
        const y = cy + Math.sin(angle) * dist;

        let radius = 30;
        if (Math.floor(beat) === i) {
            radius += pulse * 20;
            ctx.fillStyle = '#ff6464';
        } else {
            ctx.fillStyle = 'rgba(100, 100, 150, 0.7)';
        }

        ctx.beginPath();
        ctx.arc(x, y, radius, 0, Math.PI * 2);
        ctx.fill();
    }

    // Center pulsing circle with gradient
    const centerRadius = 50 + pulse * 50;
    const gradient = ctx.createRadialGradient(cx, cy, 0, cx, cy, centerRadius);
    gradient.addColorStop(0, 'rgba(100, 150, 255, 1)');
    gradient.addColorStop(1, 'rgba(100, 150, 255, 0)');

    ctx.fillStyle = gradient;
    ctx.beginPath();
    ctx.arc(cx, cy, centerRadius, 0, Math.PI * 2);
    ctx.fill();

    // Draw waveform bars
    ctx.fillStyle = 'rgba(150, 200, 255, 0.8)';
    const numBars = 32;
    const barWidth = (width / numBars) * 0.8;
    const barSpacing = width / numBars;
    const maxBarHeight = height * 0.3;

    for (let i = 0; i < numBars; i++) {
        const t = i / numBars;
        const wave = Math.sin(t * Math.PI * 4 + phase * Math.PI * 2 + bar * 0.5);
        const barHeight = (0.3 + 0.7 * Math.abs(wave)) * maxBarHeight * (0.5 + 0.5 * pulse);

        const x = i * barSpacing + (barSpacing - barWidth) / 2;
        const y = height - 50 - barHeight;

        ctx.fillRect(x, y, barWidth, barHeight);
    }

    // Draw info text
    ctx.fillStyle = 'rgba(200, 200, 200, 0.8)';
    ctx.font = '14px monospace';
    ctx.fillText(`BPM: ${bpm.toFixed(0)}  Bar: ${bar + 1}  Beat: ${Math.floor(beat) + 1}  Freq: ${freq.toFixed(1)} Hz`, 20, 30);

    requestAnimationFrame(draw);
}

requestAnimationFrame(draw);
)";

} // namespace

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("chuck_demo", "Chuck live coding with JavaScript visualization");

    if (!args.parse(argc, argv)) {
        return args.help() ? 0 : 1;
    }

#ifndef MGFX_HAS_CHUCK
    std::cerr << "Chuck support not enabled. Rebuild with -DMGFX_ENABLE_CHUCK=ON" << std::endl;
    return 1;
#else
#ifndef MGFX_HAS_JS
    std::cerr << "JavaScript support not enabled. Rebuild with -DMGFX_ENABLE_JS=ON" << std::endl;
    return 1;
#else

    bool offline = !args.screenshot().empty() || args.frames() > 0;

    // Find script paths
    auto exePath = std::filesystem::canonical(argv[0]).parent_path();
    std::filesystem::path chuckPath = exePath / "scripts" / "simple_beat.ck";
    std::filesystem::path jsPath = exePath / "scripts" / "visualizer.js";

    // Use positional args if provided
    auto& posArgs = args.positionalArgs();
    if (posArgs.size() >= 1) {
        chuckPath = std::filesystem::absolute(posArgs[0]);
    }
    if (posArgs.size() >= 2) {
        jsPath = std::filesystem::absolute(posArgs[1]);
    }

    // Create context and window
    mgfx::Config config;
    config.title = "Chuck Live Coding";
    config.width = offline ? 800 : 1400;
    config.height = offline ? 600 : 800;
    config.resizable = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) {
        std::cerr << "Failed to create context" << std::endl;
        return 1;
    }
    auto* window = ctx->windows()[0];

    // State
    float splitRatio = 0.5f;
    float editorWidth = offline ? 0 : window->width() * splitRatio;
    bool editorCollapsed = false;
    bool needsChuckReload = false;
    bool needsJsReload = false;
    bool isDirty = false;
    auto startTime = std::chrono::steady_clock::now();

    // Chuck engine
    std::unique_ptr<mgfx::Chuck> chuck;
    std::string lastChuckError;

    // JavaScript context
    std::unique_ptr<mgfx::JsContext> jsCtx;
    std::string lastJsError;

    // Audio writer for offline mode
    std::unique_ptr<mgfx::ChuckAudioWriter> audioWriter;
    mgfx::RunOptions runOpts = args.toRunOptions();

    // Initialize Chuck
    auto initChuck = [&](bool realtime) -> bool {
        mgfx::ChuckConfig chuckConfig;
        chuckConfig.sampleRate = 44100;
        chuckConfig.outputChannels = 2;
        chuckConfig.realtime = realtime;

        chuck = std::make_unique<mgfx::Chuck>(chuckConfig);
        if (!chuck->isValid()) {
            lastChuckError = chuck->lastError();
            std::cerr << "Failed to initialize Chuck: " << lastChuckError << std::endl;
            return false;
        }
        return true;
    };

    // Load Chuck code
    auto loadChuck = [&]() -> bool {
        if (chuck) chuck->stop();
        if (!initChuck(!offline)) return false;

        bool compiled = false;
        if (std::filesystem::exists(chuckPath)) {
            compiled = chuck->compileFile(chuckPath.string());
            if (!compiled) {
                lastChuckError = chuck->lastError();
                std::cerr << "Chuck compile error: " << lastChuckError << std::endl;
            }
        }

        if (!compiled) {
            compiled = chuck->compileCode(DEFAULT_CHUCK_CODE);
            if (!compiled) {
                lastChuckError = chuck->lastError();
                std::cerr << "Failed to compile default Chuck code" << std::endl;
                return false;
            }
        }

        if (!offline) {
            if (!chuck->start()) {
                lastChuckError = chuck->lastError();
                std::cerr << "Failed to start audio" << std::endl;
                return false;
            }
        }

        lastChuckError.clear();
        return true;
    };

    // Load JavaScript
    auto loadJS = [&]() -> bool {
        jsCtx = std::make_unique<mgfx::JsContext>(ctx.get(), window);

        if (std::filesystem::exists(jsPath)) {
            jsCtx->setBasePath(jsPath.parent_path());
        } else {
            jsCtx->setBasePath(exePath / "scripts");
        }

        jsCtx->setErrorCallback([&](const std::string& message, const std::string& stack) {
            lastJsError = message;
            std::cerr << "[JS Error] " << message << std::endl;
            if (!stack.empty()) std::cerr << stack << std::endl;
        });

        // Initialize chuck global object (use globalThis for QuickJS compatibility)
        // All values are updated each frame by C++
        jsCtx->run("globalThis.chuck = { beat: 0, phase: 0, bar: 0, bpm: 120, freq: 0, modIndex: 0, modRatio: 0, cutoff: 1000, resonance: 0.5, filterEnv: 0, canvasWidth: 800, canvasHeight: 600 };");

        bool loaded = false;
        if (std::filesystem::exists(jsPath)) {
            loaded = jsCtx->loadModule(jsPath.filename().string());
            if (!loaded) {
                std::cerr << "Failed to load JS: " << jsPath << std::endl;
            }
        }

        if (!loaded) {
            // Use default JS visualization
            loaded = jsCtx->executeScript(DEFAULT_JS_CODE, "default_visualizer.js");
        }

        if (loaded) lastJsError.clear();
        return loaded;
    };

    // Initial load
    if (!loadChuck()) return 1;
    if (!loadJS()) return 1;

    // Setup audio writer for offline mode
    if (offline && !runOpts.audioPath.empty()) {
        audioWriter = std::make_unique<mgfx::ChuckAudioWriter>(
            runOpts.audioPath, chuck->sampleRate(), chuck->outputChannels());
    }

#ifdef MGFX_HAS_WEBVIEW
    mgfx::WebViewSubView* webView = nullptr;

    if (!offline) {
        mgfx::WebViewConfig webConfig{};
        webConfig.opaque = true;
        webConfig.enableDevTools = true;
        webConfig.customUrlScheme = "mgfx";
        webConfig.webRoot = "chuck_demo_web";
        webConfig.backgroundColor = 0x1e1e1e;  // Match Monaco dark theme

        auto webViewPtr = std::make_unique<mgfx::WebViewSubView>(webConfig);
        webView = webViewPtr.get();

        webView->setMessageCallback([&](const std::string& json) {
            if (json.find("\"type\":\"ready\"") != std::string::npos) {
                // Load Chuck file
                std::string chuckContent = std::filesystem::exists(chuckPath)
                    ? readFile(chuckPath) : DEFAULT_CHUCK_CODE;
                std::string js1 = "setContent(\"" + escapeJS(chuckContent) + "\", \"" +
                                escapeJS(chuckPath.filename().string()) + "\")";
                webView->evaluateJS(js1);

                // Load JS file
                std::string jsContent = std::filesystem::exists(jsPath)
                    ? readFile(jsPath) : DEFAULT_JS_CODE;
                std::string js2 = "setContent(\"" + escapeJS(jsContent) + "\", \"" +
                                escapeJS(jsPath.filename().string()) + "\")";
                webView->evaluateJS(js2);

                std::cout << "Editor loaded: " << chuckPath.filename() << ", " << jsPath.filename() << "\n";
            }
            else if (json.find("\"type\":\"save\"") != std::string::npos) {
                std::string savedPath = extractJsonString(json, "path");
                std::string text = unescapeJS(extractJsonString(json, "text"));

                std::filesystem::path targetPath;
                bool isChuck = savedPath.find(".ck") != std::string::npos;

                if (isChuck) {
                    targetPath = chuckPath.parent_path() / savedPath;
                    chuckPath = targetPath;
                } else {
                    targetPath = jsPath.parent_path() / savedPath;
                    jsPath = targetPath;
                }

                if (writeFile(targetPath, text)) {
                    webView->evaluateJS("markSaved()");
                    if (isChuck) {
                        needsChuckReload = true;
                    } else {
                        needsJsReload = true;
                    }
                    std::cout << "Saved: " << targetPath.filename() << "\n";
                }
            }
            else if (json.find("\"type\":\"dirty\"") != std::string::npos) {
                isDirty = json.find("\"dirty\":true") != std::string::npos;
            }
        });

        webView->setReadyCallback([webView]() {
            webView->loadFile("editor.html");
        });

        mgfx::SubViewConfig subConfig{};
        subConfig.x = 1;
        subConfig.y = 0;
        subConfig.width = editorWidth;
        subConfig.height = static_cast<float>(window->height());
        subConfig.transparent = false;
        subConfig.interactionEnabled = true;

        window->addSubView(std::move(webViewPtr), subConfig);
    }

    auto toggleEditor = [&]() {
        if (offline || window->subViewCount() == 0) return;
        editorCollapsed = !editorCollapsed;
        auto* subView = window->subViewAt(0);
        if (editorCollapsed) {
            subView->hide();
            editorWidth = 0;
        } else {
            editorWidth = window->width() * splitRatio;
            subView->setBounds(1, 0, editorWidth, static_cast<float>(window->height()));
            subView->show();
        }
    };
#endif

#ifdef MGFX_HAS_GRAPHITE
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        // Handle reloads
        if (needsChuckReload) {
            loadChuck();
            needsChuckReload = false;
        }
        if (needsJsReload) {
            loadJS();
            needsJsReload = false;
        }

        // Get Chuck sync data
        const auto& sync = chuck->syncData();
        float beat = sync.beat.load();
        float phase = sync.phase.load();
        float bpm = sync.bpm.load();
        int bar = sync.bar.load();

        // Get additional globals from Chuck (if available)
        float freq = chuck->getGlobalFloat("gFreq");
        float modIndex = chuck->getGlobalFloat("gModIndex");
        float modRatio = chuck->getGlobalFloat("gModRatio");
        float cutoff = chuck->getGlobalFloat("gCutoff");
        float resonance = chuck->getGlobalFloat("gResonance");
        float filterEnv = chuck->getGlobalFloat("gFilterEnv");

        // Calculate canvas area in logical coordinates
        float logicalCanvasX = editorWidth;
        float logicalCanvasW = static_cast<float>(window->width()) - editorWidth;
        float logicalCanvasH = static_cast<float>(window->height());

        // Update JavaScript chuck object with sync data AND canvas dimensions
        std::ostringstream syncJs;
        syncJs << std::fixed << std::setprecision(4);
        syncJs << "chuck.beat=" << beat << ";";
        syncJs << "chuck.phase=" << phase << ";";
        syncJs << "chuck.bar=" << bar << ";";
        syncJs << "chuck.bpm=" << bpm << ";";
        syncJs << "chuck.freq=" << freq << ";";
        syncJs << "chuck.modIndex=" << modIndex << ";";
        syncJs << "chuck.modRatio=" << modRatio << ";";
        syncJs << "chuck.cutoff=" << cutoff << ";";
        syncJs << "chuck.resonance=" << resonance << ";";
        syncJs << "chuck.filterEnv=" << filterEnv << ";";
        syncJs << "chuck.canvasWidth=" << logicalCanvasW << ";";
        syncJs << "chuck.canvasHeight=" << logicalCanvasH << ";";
        jsCtx->run(syncJs.str());

        // Apply proper HiDPI scaling (same pattern as js_canvas_demo)
        float displayScale = window->displayScale();
        float actualRatio = static_cast<float>(window->pixelWidth()) / window->width();
        float scale = (actualRatio > 1.01f) ? displayScale : 1.0f;

        // Clear and setup canvas
        canvas->clear(SK_ColorTRANSPARENT);
        canvas->save();

        // Apply scale transform first, then clip/translate in logical coords
        canvas->scale(scale, scale);

        if (!offline && editorWidth > 0) {
            // Clip and translate in logical coordinates
            SkRect canvasRect = SkRect::MakeXYWH(logicalCanvasX, 0, logicalCanvasW, logicalCanvasH);
            canvas->clipRect(canvasRect);
            canvas->translate(logicalCanvasX, 0);
        }

        // Run JavaScript visualization
        mgfx::Canvas2D canvas2d(canvas);

        jsCtx->setCurrentCanvas(&canvas2d);

        auto now = std::chrono::steady_clock::now();
        double timestamp = std::chrono::duration<double, std::milli>(now - startTime).count();

        jsCtx->processTimers();
        jsCtx->processAnimationFrame(timestamp);

        jsCtx->setCurrentCanvas(nullptr);

        canvas->restore();

        // Draw separator line (in pixel coords since we restored the canvas state)
        if (!offline && editorWidth > 0) {
            float pixelCanvasX = logicalCanvasX * scale;
            float pixelCanvasH = logicalCanvasH * scale;

            SkPaint linePaint;
            linePaint.setColor(SkColorSetRGB(60, 60, 80));
            linePaint.setStrokeWidth(2 * scale);
            canvas->drawLine(pixelCanvasX, 0, pixelCanvasX, pixelCanvasH, linePaint);

            if (isDirty) {
                SkPaint dotPaint;
                dotPaint.setColor(SkColorSetRGB(255, 180, 100));
                dotPaint.setAntiAlias(true);
                canvas->drawCircle(pixelCanvasX - 15 * scale, 15 * scale, 5 * scale, dotPaint);
            }
        }

        // Offline audio advance
        if (offline) {
            auto audio = chuck->advanceFrame(runOpts.videoFPS);
            if (audioWriter && !audio.empty()) {
                audioWriter->write(audio);
            }
        }
    });
#endif

    // Event handling
    window->setEventCallback([&](const mgfx::Event& event) {
#ifdef MGFX_HAS_WEBVIEW
        if (event.type == mgfx::Event::Type::WindowResized && !offline && !editorCollapsed) {
            editorWidth = window->width() * splitRatio;
            if (window->subViewCount() > 0) {
                window->subViewAt(0)->setBounds(1, 0, editorWidth, static_cast<float>(window->height()));
            }
        }

        if (event.type == mgfx::Event::Type::KeyDown && event.key.keycode == 27) {
            toggleEditor();
        }

        if (event.type == mgfx::Event::Type::KeyDown && webView) {
            bool hasGui = (event.key.mod & mgfx::KeyMod::Gui) != mgfx::KeyMod::None;
            if (hasGui && event.key.keycode >= '1' && event.key.keycode <= '9') {
                int tabIndex = event.key.keycode - '1';
                webView->evaluateJS("switchToTabIndex(" + std::to_string(tabIndex) + ")");
            }
        }
#endif
        // Pass events to JS
        if (jsCtx) {
            jsCtx->dispatchEvent(event);
        }
    });

    if (!offline) {
        std::cout << "\n";
        std::cout << "Chuck Live Coding Demo\n";
        std::cout << "----------------------\n";
        std::cout << "Audio: " << chuckPath.filename() << " (Cmd+1)\n";
        std::cout << "Visual: " << jsPath.filename() << " (Cmd+2)\n";
        std::cout << "\n";
        std::cout << "Cmd+S: Save and hot-reload\n";
        std::cout << "Escape: Toggle editor\n";
        std::cout << "\n";
    }

    ctx->run(runOpts);

    chuck->stop();
    if (audioWriter) audioWriter->close();

    return 0;
#endif // MGFX_HAS_JS
#endif // MGFX_HAS_CHUCK
}
