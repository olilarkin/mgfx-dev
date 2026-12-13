/**
 * @file main.cpp
 * @brief WebView demo - demonstrates WebView integration with MGFX
 *
 * Features demonstrated:
 * - Loading local HTML via custom URL scheme
 * - Fire-and-forget messaging (JS -> C++)
 * - Request/response handlers (JS -> C++ -> JS)
 * - JavaScript execution (C++ -> JS)
 * - Navigation filtering
 * - Keyboard event forwarding
 */

#include <mgfx/mgfx.h>
#include "example_app.h"
#include <filesystem>
#include <iostream>
#include <SDL3/SDL.h>

#ifdef MGFX_HAS_WEBVIEW
#include <mgfx/mgfx_webview.h>
#endif

#ifdef MGFX_HAS_WEBVIEW
namespace {

// Get native window handle from SDL window for WebView attachment
// On macOS, returns NSWindow* (we'll get contentView in the implementation)
// On Windows, returns HWND
void* getNativeWindowHandle(SDL_Window* sdlWindow) {
    if (!sdlWindow) return nullptr;

#ifdef __APPLE__
    return SDL_GetPointerProperty(
        SDL_GetWindowProperties(sdlWindow),
        SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,
        nullptr
    );
#elif defined(_WIN32)
    return SDL_GetPointerProperty(
        SDL_GetWindowProperties(sdlWindow),
        SDL_PROP_WINDOW_WIN32_HWND_POINTER,
        nullptr
    );
#elif defined(__linux__)
    // Linux WebViews draw through the window that owns the SDL window
    return sdlWindow;
#else
    return nullptr;
#endif
}

} // namespace
#endif // MGFX_HAS_WEBVIEW

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("webview_demo", "WebView integration demo");
    bool useInlineHTML = false;
    args.addFlag("inline", 'i', "Use inline HTML instead of loading from file", &useInlineHTML);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

#ifndef MGFX_HAS_WEBVIEW
    std::cerr << "WebView support not enabled. Build with -DMGFX_ENABLE_WEBVIEW=ON\n";
    return 1;
#else

    // Create MGFX context
    mgfx::Config config;
    config.title = "MGFX WebView Demo";
    config.width = 1024;
    config.height = 768;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];

    // Create WebView with configuration
    mgfx::WebViewConfig wvConfig{
        .opaque = true,
        .enableDevTools = true,
        .customUrlScheme = "mgfx",
        .webRoot = "webview_web"  // Relative to executable
    };

    mgfx::WebView webView(wvConfig);

    // Register C++ handlers that JavaScript can call
    webView.registerHandler("getAppInfo", [](const std::string& args) {
        std::cout << "[C++] getAppInfo called with args: " << args << "\n";
        return std::string(R"({
            "name": "MGFX WebView Demo",
            "version": "1.0.0",
            "platform": ")") + SDL_GetPlatform() + R"("})";
    });

    webView.registerHandler("saveData", [](const std::string& args) {
        std::cout << "[C++] saveData called with args: " << args << "\n";
        return R"({"success": true, "message": "Data saved successfully"})";
    });

    webView.registerHandler("compute", [](const std::string& args) {
        // Simple example: parse args and return computed result
        std::cout << "[C++] compute called with args: " << args << "\n";
        // In a real app, parse JSON args and compute something
        return R"({"result": 42})";
    });

    // Handle fire-and-forget messages from JavaScript
    webView.setMessageCallback([](const std::string& json) {
        std::cout << "[C++] Message from JS: " << json << "\n";
    });

    // Navigation filtering - allow custom scheme, about:blank, and httpbin.org (for download testing)
    webView.setNavigationCallback([&wvConfig](const std::string& url) {
        bool allowed = url.starts_with(wvConfig.customUrlScheme + "://") ||
                      url.starts_with("about:") ||
                      url.starts_with("data:text/html;charset=utf-8;base64,") ||
                      url.starts_with("https://httpbin.org/");  // Allow for download testing
        if (!allowed) {
            std::cout << "[C++] Blocked navigation to: " << url << "\n";
        }
        return allowed;
    });

    // Keyboard event forwarding
    webView.setKeyCallback([](const mgfx::WebViewKeyEvent& event) {
        std::cout << "[C++] Key " << (event.isDown ? "down" : "up")
                  << ": keyCode=" << event.keyCode;
        if (event.shift) std::cout << " +Shift";
        if (event.ctrl) std::cout << " +Ctrl";
        if (event.alt) std::cout << " +Alt";
        if (event.meta) std::cout << " +Meta";
        std::cout << "\n";
    });

    // Download handling - return path to save to, or empty string to deny
    webView.setDownloadCallback([](const mgfx::WebViewDownloadRequest& request) {
        std::cout << "[C++] Download request:\n"
                  << "  URL: " << request.url << "\n"
                  << "  Suggested filename: " << request.suggestedFilename << "\n"
                  << "  MIME type: " << request.mimeType << "\n"
                  << "  Expected size: " << request.expectedSize << " bytes\n";

        const auto& filename = request.suggestedFilename;
        auto name = std::filesystem::path(std::u8string(filename.begin(), filename.end())).filename();
        auto path = (std::filesystem::temp_directory_path() / name).u8string();
        std::string destPath(path.begin(), path.end());
        std::cout << "[C++] Saving to: " << destPath << "\n";
        return destPath;
    });

    // Download progress updates
    webView.setDownloadProgressCallback([](const mgfx::WebViewDownloadProgress& progress) {
        if (progress.complete) {
            if (progress.error.empty()) {
                std::cout << "[C++] Download complete: " << progress.destinationPath << "\n";
            } else {
                std::cout << "[C++] Download failed: " << progress.error << "\n";
            }
        } else {
            std::cout << "[C++] Download progress: " << progress.bytesReceived;
            if (progress.totalBytes > 0) {
                std::cout << "/" << progress.totalBytes << " ("
                          << (progress.bytesReceived * 100 / progress.totalBytes) << "%)";
            }
            std::cout << "\n";
        }
    });

    // Called when page content has finished loading
    webView.setContentLoadedCallback([&webView]() {
        std::cout << "[C++] Content loaded\n";

        // Example: Execute JavaScript from C++
        webView.evaluateJS("document.title", [](const std::string& result) {
            std::cout << "[C++] Page title: " << result << "\n";
        });
    });

    // Called when WebView is ready - load content
    webView.setReadyCallback([&webView, useInlineHTML]() {
        if (useInlineHTML) {
            std::cout << "[C++] WebView ready, loading inline HTML\n";
            webView.loadHTML(R"HTML(
<!DOCTYPE html>
<html>
<head>
    <title>Inline HTML Demo</title>
    <style>
        body {
            font-family: -apple-system, system-ui, sans-serif;
            display: flex;
            justify-content: center;
            align-items: center;
            min-height: 100vh;
            margin: 0;
            background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
            color: white;
        }
        .container { text-align: center; }
        h1 { font-size: 1.8em; margin-bottom: 0.5em; }
        p { font-size: 0.9em; opacity: 0.9; }
        button {
            padding: 8px 16px;
            font-size: 13px;
            border: none;
            border-radius: 8px;
            background: white;
            color: #667eea;
            cursor: pointer;
            margin-top: 20px;
        }
        button:hover { transform: scale(1.05); }
    </style>
</head>
<body>
    <div class="container">
        <h1>Inline HTML</h1>
        <p>This content was loaded directly from C++ using loadHTML()</p>
        <button onclick="mgfx.send({type:'hello', from:'inline'})">
            Send Message to C++
        </button>
    </div>
</body>
</html>
)HTML");
        } else {
            std::cout << "[C++] WebView ready, loading index.html\n";
            webView.loadFile("index.html");
        }
    });

    // Get native window handle for WebView attachment
    void* nativeHandle = getNativeWindowHandle(window->sdlWindow());
    if (!nativeHandle) {
        std::cerr << "Failed to get native window handle\n";
        return 1;
    }

    // Open webview filling the window
    // Use logical (point) dimensions, not pixel dimensions
    float scale = window->displayScale();
    if (!webView.open(nativeHandle, 0, 0,
                 static_cast<float>(window->width()),
                 static_cast<float>(window->height()),
                 scale)) return 1;

    // Handle window resize - update webview bounds
    window->setEventCallback([&](const mgfx::Event& event) {
        if (event.type == mgfx::Event::Type::WindowResized) {
            // Use window dimensions directly (in points, not pixels)
            webView.setBounds(0, 0,
                             static_cast<float>(window->width()),
                             static_cast<float>(window->height()),
                             window->displayScale());
        }
    });

    std::cout << "WebView demo started. Open Developer Tools with right-click -> Inspect Element\n";
    ctx->run(args.toRunOptions());

    return 0;
#endif // MGFX_HAS_WEBVIEW
}
