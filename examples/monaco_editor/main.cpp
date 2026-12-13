/**
 * @file main.cpp
 * @brief Monaco Editor + JS Canvas with Hot Reload
 *
 * Demonstrates:
 * - Monaco code editor in WebView (left half)
 * - JS Canvas rendering with Skia (right half)
 * - Hot reload on save (Cmd+S)
 */

#include <mgfx/mgfx.h>
#include "../common/example_app.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <chrono>

#ifdef MGFX_HAS_WEBVIEW
#include <mgfx/mgfx_subview.h>
#include <mgfx/mgfx_webview_subview.h>
#endif

#ifdef MGFX_HAS_JS
#include <mgfx/mgfx_js.h>
#include <mgfx/mgfx_canvas.h>
#endif

#ifdef MGFX_HAS_GRAPHITE
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkFont.h"
#include "include/core/SkShader.h"
#include <mgfx/mgfx_shader.h>
#endif

#if defined(MGFX_HAS_WEBVIEW) && defined(MGFX_HAS_JS) && defined(MGFX_HAS_GRAPHITE)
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

// Simple JSON string extraction (for "key":"value" patterns)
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

} // namespace
#endif

int main([[maybe_unused]] int argc, [[maybe_unused]] char* argv[]) {
#if !defined(MGFX_HAS_WEBVIEW) || !defined(MGFX_HAS_JS) || !defined(MGFX_HAS_GRAPHITE)
    std::cerr << "This example requires:\n";
    std::cerr << "  - MGFX_ENABLE_WEBVIEW=ON\n";
    std::cerr << "  - MGFX_ENABLE_JS=ON\n";
    std::cerr << "  - SKIA_USE_GRAPHITE=ON\n";
    return 1;
#else
    mgfx::ArgParser args("monaco_editor_demo", "Monaco Editor + JS Canvas with Hot Reload");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    // Find default script
    auto exePath = std::filesystem::canonical(argv[0]).parent_path();
    std::filesystem::path scriptPath = exePath / "scripts" / "demo.js";

    // Use positional arg if provided
    if (!args.positionalArgs().empty()) {
        scriptPath = std::filesystem::absolute(args.positionalArgs()[0]);
    }

    if (!std::filesystem::exists(scriptPath)) {
        std::cerr << "Script not found: " << scriptPath << "\n";
        std::cerr << "Usage: monaco_editor_demo [script.js]\n";
        return 1;
    }

    // Create window
    mgfx::Config config{};
    config.title = "Monaco Editor Demo";
    config.width = 1400;
    config.height = 800;
    config.resizable = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) {
        std::cerr << "Failed to create MGFX context\n";
        return 1;
    }

    auto* window = ctx->windows()[0];

    // State
    float splitRatio = 0.5f;
    float editorWidth = window->width() * splitRatio;
    bool editorCollapsed = false;
    std::unique_ptr<mgfx::JsContext> jsCtx;
    bool needsReload = false;
    bool isDirty = false;
    auto startTime = std::chrono::steady_clock::now();

    // Toggle editor visibility
    auto toggleEditor = [&]() {
        editorCollapsed = !editorCollapsed;
        if (window->subViewCount() > 0) {
            auto* subView = window->subViewAt(0);
            if (editorCollapsed) {
                subView->setBounds(-1, 0, 1, static_cast<float>(window->height()));  // Hide off-screen
                editorWidth = 0;
            } else {
                editorWidth = window->width() * splitRatio;
                subView->setBounds(1, 0, editorWidth, static_cast<float>(window->height()));
            }
        }
    };

    // Shader support
    std::filesystem::path shaderPath = exePath / "scripts" / "background.sksl";
    mgfx::RuntimeShader backgroundShader;
    bool shaderNeedsReload = false;

    // Load shader helper
    auto loadShader = [&]() {
        if (!std::filesystem::exists(shaderPath)) return;
        auto result = mgfx::RuntimeShader::MakeShaderFromFile(shaderPath.string());
        if (result.ok()) {
            backgroundShader = std::move(*result);
            std::cout << "Loaded shader: " << shaderPath.filename() << "\n";
        } else {
            std::cerr << "[Shader Error] " << result.error << "\n";
        }
    };

    // Initial shader load
    loadShader();

    // Load JS script
    auto loadJS = [&]() -> bool {
        auto absolutePath = std::filesystem::absolute(scriptPath);
        auto basePath = absolutePath.parent_path();

        jsCtx = std::make_unique<mgfx::JsContext>(ctx.get(), window);
        jsCtx->setBasePath(basePath);

        jsCtx->setErrorCallback([](const std::string& message, const std::string& stack) {
            std::cerr << "[JS Error] " << message << std::endl;
            if (!stack.empty()) {
                std::cerr << stack << std::endl;
            }
        });

        if (!jsCtx->loadModule(absolutePath.filename().string())) {
            std::cerr << "Failed to load: " << absolutePath.filename().string() << std::endl;
            jsCtx.reset();
            return false;
        }

        return true;
    };

    // Initial load
    if (!loadJS()) {
        return 1;
    }

    // Create WebView for Monaco editor
    mgfx::WebViewConfig webConfig{};
    webConfig.opaque = true;
    webConfig.enableDevTools = true;
    webConfig.customUrlScheme = "mgfx";
    webConfig.webRoot = "monaco_editor_web";

    auto webViewPtr = std::make_unique<mgfx::WebViewSubView>(webConfig);
    auto* webView = webViewPtr.get();

    // Handle messages from editor
    webView->setMessageCallback([&](const std::string& json) {
        // Parse message type
        if (json.find("\"type\":\"ready\"") != std::string::npos) {
            // Editor ready - load JS file
            std::string jsContent = readFile(scriptPath);
            std::string js = "setContent(\"" + escapeJS(jsContent) + "\", \"" +
                            escapeJS(scriptPath.filename().string()) + "\")";
            webView->evaluateJS(js);
            std::cout << "Editor loaded with: " << scriptPath.filename() << "\n";

            // Also load shader file if it exists
            if (std::filesystem::exists(shaderPath)) {
                std::string shaderContent = readFile(shaderPath);
                std::string shaderJs = "setContent(\"" + escapeJS(shaderContent) + "\", \"" +
                                escapeJS(shaderPath.filename().string()) + "\")";
                webView->evaluateJS(shaderJs);
                std::cout << "Editor loaded with: " << shaderPath.filename() << "\n";
            }
        }
        else if (json.find("\"type\":\"save\"") != std::string::npos) {
            // Extract path and text
            std::string savedPath = extractJsonString(json, "path");
            std::string escapedText = extractJsonString(json, "text");
            std::string text = unescapeJS(escapedText);

            // Determine which file to save
            std::filesystem::path targetPath = scriptPath;
            if (!savedPath.empty()) {
                // Check if it's a shader or JS file
                if (savedPath.find(".sksl") != std::string::npos) {
                    targetPath = shaderPath.parent_path() / savedPath;
                } else {
                    targetPath = scriptPath.parent_path() / savedPath;
                }
            }

            if (writeFile(targetPath, text)) {
                webView->evaluateJS("markSaved()");
                // Always reload JS (shader is loaded by JS via RuntimeShader.fromFile)
                needsReload = true;
                std::cout << "Saved: " << targetPath.filename() << "\n";
            } else {
                std::cerr << "Failed to save: " << targetPath << "\n";
            }
        }
        else if (json.find("\"type\":\"dirty\"") != std::string::npos) {
            isDirty = json.find("\"dirty\":true") != std::string::npos;
        }
    });

    webView->setReadyCallback([webView]() {
        webView->loadFile("editor.html");
    });

    // Set Skia render callback BEFORE attaching WebView
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        if (!canvas) return;

        // Handle pending reloads
        if (needsReload) {
            loadJS();
            needsReload = false;
        }
        if (shaderNeedsReload) {
            loadShader();
            shaderNeedsReload = false;
        }

        // Calculate canvas area (right half) in physical pixels
        float scale = window->displayScale();
        float canvasX = editorWidth * scale;
        float canvasWidth = (window->width() - editorWidth) * scale;
        float canvasHeight = static_cast<float>(window->height()) * scale;

        // Clear full canvas first (required for proper post-processing)
        canvas->clear(SK_ColorTRANSPARENT);

        // Clip to right half where we render
        canvas->save();
        SkRect canvasRect = SkRect::MakeXYWH(canvasX, 0, canvasWidth, canvasHeight);
        canvas->clipRect(canvasRect);

        // Draw shader background if available
        auto now = std::chrono::steady_clock::now();
        float iTime = std::chrono::duration<float>(now - startTime).count();

        if (backgroundShader) {
            mgfx::UniformData uniforms;
            uniforms.set("iResolution", canvasWidth, canvasHeight);
            uniforms.set("iTime", iTime);

            SkPaint shaderPaint;
            shaderPaint.setShader(backgroundShader.makeShader(uniforms));
            canvas->translate(canvasX, 0);
            canvas->drawRect(SkRect::MakeWH(canvasWidth, canvasHeight), shaderPaint);
            canvas->translate(-canvasX, 0);
        } else {
            canvas->clear(SkColorSetRGB(30, 30, 46));
        }

        // Run JS with canvas translated to right half
        if (jsCtx) {
            canvas->translate(canvasX, 0);
            canvas->scale(scale, scale);  // Scale JS drawing to physical pixels

            // Create Canvas2D wrapper with correct dimensions
            mgfx::Canvas2D canvas2d(canvas);

            // Set the canvas for JS to use
            jsCtx->setCurrentCanvas(&canvas2d);

            // Get current timestamp in milliseconds
            auto now = std::chrono::steady_clock::now();
            double timestamp = std::chrono::duration<double, std::milli>(now - startTime).count();

            // Process timers and animation frames
            jsCtx->processTimers();
            jsCtx->processAnimationFrame(timestamp);

            // Clear canvas reference
            jsCtx->setCurrentCanvas(nullptr);
        }

        canvas->restore();

        // Draw separator line
        SkPaint linePaint;
        linePaint.setColor(SkColorSetRGB(60, 60, 80));
        linePaint.setStrokeWidth(2 * scale);
        canvas->drawLine(canvasX, 0, canvasX, canvasHeight, linePaint);

        // Draw dirty indicator if needed
        if (isDirty) {
            SkPaint dotPaint;
            dotPaint.setColor(SkColorSetRGB(255, 180, 100));
            dotPaint.setAntiAlias(true);
            canvas->drawCircle(canvasX - 15 * scale, 15 * scale, 5 * scale, dotPaint);
        }
    });

    // NOW attach WebView (after Skia render callback is set)
    mgfx::SubViewConfig subConfig{};
    subConfig.x = 1;  // Avoid (0,0) - fixes NSView compositing issue
    subConfig.y = 0;
    subConfig.width = editorWidth;
    subConfig.height = static_cast<float>(window->height());
    subConfig.transparent = false;
    subConfig.interactionEnabled = true;

    if (!window->addSubView(std::move(webViewPtr), subConfig)) {
        std::cerr << "Failed to attach WebView\n";
        return 1;
    }

    // Handle resize and events
    window->setEventCallback([&](const mgfx::Event& event) {
        if (event.type == mgfx::Event::Type::WindowResized) {
            if (!editorCollapsed) {
                editorWidth = window->width() * splitRatio;
                if (window->subViewCount() > 0) {
                    window->subViewAt(0)->setBounds(1, 0, editorWidth, static_cast<float>(window->height()));
                }
            }
        }

        // Escape key toggles editor (SDLK_ESCAPE = 27)
        if (event.type == mgfx::Event::Type::KeyDown && event.key.keycode == 27) {
            toggleEditor();
        }

        // Cmd+1 through Cmd+9 switches Monaco tabs
        if (event.type == mgfx::Event::Type::KeyDown) {
            bool hasGui = (event.key.mod & mgfx::KeyMod::Gui) != mgfx::KeyMod::None;
            int keycode = event.key.keycode;
            if (hasGui && keycode >= '1' && keycode <= '9') {
                int tabIndex = keycode - '1';
                std::string js = "switchToTabIndex(" + std::to_string(tabIndex) + ")";
                webView->evaluateJS(js);
            }
        }

        // Pass events to JS
        if (jsCtx) {
            jsCtx->dispatchEvent(event);
        }
    });

    std::cout << "\n";
    std::cout << "Monaco Editor Demo\n";
    std::cout << "------------------\n";
    std::cout << "Edit code on the left, changes auto-save and hot-reload.\n";
    std::cout << "Press Escape to toggle editor visibility.\n";
    std::cout << "\n";

    ctx->run(args.toRunOptions());
    return 0;
#endif
}
