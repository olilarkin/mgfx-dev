/**
 * @file main.cpp
 * @brief WebView SubView demo - demonstrates embedded WebViews within MGFX windows
 *
 * Features demonstrated:
 * - Skia rendering underneath WebView
 * - Positioned WebView at specific coordinates
 * - Transparent WebView with background content visible
 * - Window::createWebView() convenience factory
 * - Sub-view bounds update on window resize
 */

#include <mgfx/mgfx.h>
#include "example_app.h"
#include <iostream>
#include <cmath>

#ifdef MGFX_HAS_WEBVIEW
#include <mgfx/mgfx_subview.h>
#include <mgfx/mgfx_webview_subview.h>
#endif

#ifdef MGFX_HAS_GRAPHITE
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkFont.h"
#endif

namespace {

// Animated background state
struct AnimationState {
    float time = 0.0f;
    int frameCount = 0;
};

} // namespace

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("webview_subview_demo", "Embedded WebView SubView demo");
    bool transparent = false;
    args.addFlag("transparent", 'T', "Use transparent WebView background", &transparent);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

#ifndef MGFX_HAS_WEBVIEW
    std::cerr << "WebView support not enabled. Build with -DMGFX_ENABLE_WEBVIEW=ON\n";
    return 1;
#else
#ifndef MGFX_HAS_GRAPHITE
    std::cerr << "Skia Graphite support not enabled. Build with -DSKIA_USE_GRAPHITE=ON\n";
    return 1;
#else

    // Create MGFX context
    mgfx::Config config;
    config.title = "MGFX WebView SubView Demo";
    config.width = 900;
    config.height = 700;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) {
        std::cerr << "Failed to create MGFX context\n";
        return 1;
    }

    auto* window = ctx->windows()[0];
    AnimationState anim;

    // Set up Skia rendering for the background
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        anim.time += 1.0f / 60.0f;
        anim.frameCount++;

        int w = canvas->imageInfo().width();
        int h = canvas->imageInfo().height();

        // Draw animated gradient background
        canvas->clear(SkColorSetRGB(30, 30, 40));

        // Draw animated circles in the background
        SkPaint circlePaint;
        circlePaint.setAntiAlias(true);

        for (int i = 0; i < 5; i++) {
            float phase = anim.time * 0.5f + i * 1.2f;
            float x = w * 0.5f + std::cos(phase) * w * 0.3f;
            float y = h * 0.5f + std::sin(phase * 0.7f) * h * 0.25f;
            float radius = 50 + 30 * std::sin(phase * 2.0f);

            uint8_t alpha = static_cast<uint8_t>(100 + 50 * std::sin(phase * 1.5f));
            circlePaint.setColor(SkColorSetARGB(alpha,
                static_cast<uint8_t>(100 + 50 * std::sin(phase)),
                static_cast<uint8_t>(100 + 50 * std::cos(phase * 0.8f)),
                200));

            canvas->drawCircle(x, y, radius, circlePaint);
        }

        // Draw info text at bottom (scaled for HiDPI; background stays at pixel res)
        const float s = window->effectiveScale();
        const float lh = static_cast<float>(window->height());
        canvas->save();
        canvas->scale(s, s);

        SkFont font;
        font.setSize(14);
        SkPaint textPaint;
        textPaint.setColor(SK_ColorWHITE);
        textPaint.setAntiAlias(true);

        std::string info = "Skia background - Frame: " + std::to_string(anim.frameCount);
        canvas->drawString(info.c_str(), 20, lh - 20, font, textPaint);

        // Draw instruction text
        canvas->drawString("Click outside the WebView panel to see Skia handles events",
                          20, lh - 45, font, textPaint);

        canvas->restore();
    });

    // Create WebView SubView at a specific position
    mgfx::WebViewConfig webConfig{
        .opaque = !transparent,
        .enableDevTools = true,
        .customUrlScheme = "mgfx",
        .webRoot = "webview_subview_web"
    };

    mgfx::SubViewConfig subConfig{
        .x = 50,
        .y = 50,
        .width = 400,
        .height = 300,
        .transparent = transparent,
        .interactionEnabled = true,
        .zOrder = 0
    };

    // Create the WebViewSubView manually so we can set callbacks BEFORE attachment
    auto webViewPtr = std::make_unique<mgfx::WebViewSubView>(webConfig);
    auto* webView = webViewPtr.get();

    // Set callbacks BEFORE attaching (ready callback fires during attachment)
    webView->setReadyCallback([webView]() {
        std::cout << "[C++] WebView ready, loading panel.html\n";
        webView->loadFile("panel.html");
    });

    webView->setMessageCallback([](const std::string& json) {
        std::cout << "[C++] Message from WebView: " << json << "\n";
    });

    // Register a handler for JS -> C++ communication (can be done before or after attach)
    webView->registerHandler("getPosition", [&subConfig](const std::string& /*args*/) {
        return "{\"x\":" + std::to_string(static_cast<int>(subConfig.x)) +
               ",\"y\":" + std::to_string(static_cast<int>(subConfig.y)) +
               ",\"width\":" + std::to_string(static_cast<int>(subConfig.width)) +
               ",\"height\":" + std::to_string(static_cast<int>(subConfig.height)) + "}";
    });

    // NOW attach the WebView to the window
    if (!window->addSubView(std::move(webViewPtr), subConfig)) {
        std::cerr << "Failed to attach WebView SubView\n";
        return 1;
    }

    // Handle window resize - update WebView bounds proportionally
    window->setEventCallback([&](const mgfx::Event& event) {
        if (event.type == mgfx::Event::Type::WindowResized) {
            // Keep WebView in the top-left area with some margin
            float margin = 50;
            float maxWidth = window->width() - margin * 2;
            float maxHeight = window->height() - margin * 2;

            // Scale proportionally but cap at original size
            float newWidth = std::min(400.0f, maxWidth);
            float newHeight = std::min(300.0f, maxHeight);

            webView->setBounds(margin, margin, newWidth, newHeight);
        }
    });

    std::cout << "WebView SubView demo started.\n";
    std::cout << "- WebView panel positioned at (50, 50)\n";
    std::cout << "- Skia renders animated background\n";
    std::cout << "- " << (transparent ? "Transparent" : "Opaque") << " WebView mode\n";

    ctx->run(args.toRunOptions());

    return 0;
#endif // MGFX_HAS_GRAPHITE
#endif // MGFX_HAS_WEBVIEW
}
