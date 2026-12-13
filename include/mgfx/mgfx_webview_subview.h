/**
 * @ingroup Optional
 * @file mgfx_webview_subview.h
 * @brief WebView as a SubView for embedding within MGFX Windows
 *
 * WebViewSubView combines the SubView abstraction with WebView functionality,
 * allowing positioned, z-ordered WebViews to be embedded within MGFX windows
 * alongside Skia/WebGPU rendered content.
 *
 * Enable with CMake option: `-DMGFX_ENABLE_WEBVIEW=ON`
 */

#pragma once

#ifdef MGFX_HAS_WEBVIEW

#include "mgfx_subview.h"
#include "mgfx_webview.h"
#include <memory>

namespace mgfx {

/**
 * @brief WebView embedded as a SubView within an MGFX Window
 *
 * WebViewSubView provides a convenient way to embed a WebView at a specific
 * position within an MGFX window. It combines SubView's positioning and
 * z-ordering capabilities with WebView's full web content functionality.
 *
 * Example:
 * @code
 * mgfx::Context ctx;
 * auto* win = ctx.createWindow({.title = "Embedded WebView", .width = 800, .height = 600});
 *
 * // Create positioned WebView
 * auto webView = std::make_unique<mgfx::WebViewSubView>({
 *     .opaque = false,
 *     .webRoot = "web"
 * });
 *
 * webView->setReadyCallback([&]() {
 *     webView->loadFile("panel.html");
 * });
 *
 * // Attach to window at specific position
 * webView->attach(win, {.x = 50, .y = 50, .width = 300, .height = 200});
 *
 * ctx.run();
 * @endcode
 */
class MGFX_API WebViewSubView : public SubView {
public:
    /// Create a WebViewSubView with optional WebView configuration
    explicit WebViewSubView(const WebViewConfig& config = {});
    ~WebViewSubView() override;

    // Non-copyable
    WebViewSubView(const WebViewSubView&) = delete;
    WebViewSubView& operator=(const WebViewSubView&) = delete;

    // -------------------------------------------------------------------------
    // WebView Content Loading (delegates to internal WebView)
    // -------------------------------------------------------------------------

    /// Load HTML content directly
    void loadHTML(const std::string& html);

    /// Navigate to a URL
    void loadURL(const std::string& url);

    /// Load a file relative to webRoot using the custom URL scheme
    void loadFile(const std::string& relativePath);

    /// Reload the current page
    void reload();

    // -------------------------------------------------------------------------
    // JavaScript Execution (delegates to internal WebView)
    // -------------------------------------------------------------------------

    /// Execute JavaScript code in the WebView
    void evaluateJS(const std::string& script, JsResultCallback callback = nullptr);

    // -------------------------------------------------------------------------
    // Request/Response Handlers (delegates to internal WebView)
    // -------------------------------------------------------------------------

    /// Register a handler that JavaScript can call via mgfx.invoke()
    void registerHandler(const std::string& name, WebViewRequestHandler handler);

    /// Unregister a previously registered handler
    void unregisterHandler(const std::string& name);

    // -------------------------------------------------------------------------
    // Event Callbacks (delegates to internal WebView)
    // -------------------------------------------------------------------------

    /// Called when the WebView is ready to load content
    void setReadyCallback(std::function<void()> callback);

    /// Called when page content has finished loading
    void setContentLoadedCallback(std::function<void()> callback);

    /// Called when JavaScript calls mgfx.send({...})
    void setMessageCallback(WebViewMessageCallback callback);

    /// Called before navigation - return false to block
    void setNavigationCallback(WebViewNavigationCallback callback);

    /// Called when keyboard events occur (unless in INPUT/TEXTAREA)
    void setKeyCallback(WebViewKeyCallback callback);

    /// Called when a download is about to start
    void setDownloadCallback(WebViewDownloadCallback callback);

    /// Called with progress updates during downloads
    void setDownloadProgressCallback(WebViewDownloadProgressCallback callback);

    // -------------------------------------------------------------------------
    // Configuration
    // -------------------------------------------------------------------------

    /// Get the WebView configuration
    const WebViewConfig& webViewConfig() const;

    /// Get direct access to the underlying WebView (for advanced use)
    WebView* webView() const;

protected:
    // SubView platform hooks
    bool doAttach(void* parentNativeView, const SubViewConfig& config, float scale) override;
    void doDetach() override;
    void doSetBounds(float x, float y, float w, float h, float scale) override;
    void doShow() override;
    void doHide() override;
    void doSetZOrder(int order) override;
    void doSetInteractionEnabled(bool enabled) override;
    void* doGetNativeHandle() const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx

#endif // MGFX_HAS_WEBVIEW
