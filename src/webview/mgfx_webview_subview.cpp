/**
 * @file mgfx_webview_subview.cpp
 * @brief WebViewSubView implementation
 */

#include "mgfx_webview_subview.h"

#ifdef MGFX_HAS_WEBVIEW

#include "mgfx_window.h"
#include "mgfx_log.h"
#include <vector>

namespace mgfx {

struct WebViewSubView::Impl {
    WebViewConfig webViewConfig;
    std::unique_ptr<WebView> webView;

    // Deferred callbacks (set before attach, applied after WebView is created)
    std::function<void()> readyCallback;
    std::function<void()> contentLoadedCallback;
    WebViewMessageCallback messageCallback;
    WebViewNavigationCallback navigationCallback;
    WebViewKeyCallback keyCallback;
    WebViewDownloadCallback downloadCallback;
    WebViewDownloadProgressCallback downloadProgressCallback;

    // Deferred handler registrations (set before attach, applied after WebView is created)
    std::vector<std::pair<std::string, WebViewRequestHandler>> deferredHandlers;

    explicit Impl(const WebViewConfig& config)
        : webViewConfig(config)
    {
    }

    void applyDeferredCallbacks()
    {
        if (!webView) return;

        if (readyCallback) {
            webView->setReadyCallback(readyCallback);
        }
        if (contentLoadedCallback) {
            webView->setContentLoadedCallback(contentLoadedCallback);
        }
        if (messageCallback) {
            webView->setMessageCallback(messageCallback);
        }
        if (navigationCallback) {
            webView->setNavigationCallback(navigationCallback);
        }
        if (keyCallback) {
            webView->setKeyCallback(keyCallback);
        }
        if (downloadCallback) {
            webView->setDownloadCallback(downloadCallback);
        }
        if (downloadProgressCallback) {
            webView->setDownloadProgressCallback(downloadProgressCallback);
        }

        // Apply deferred handlers
        for (const auto& [name, handler] : deferredHandlers) {
            webView->registerHandler(name, handler);
        }
        deferredHandlers.clear();
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// WebViewSubView Public Interface
// ─────────────────────────────────────────────────────────────────────────────

WebViewSubView::WebViewSubView(const WebViewConfig& config)
    : impl_(std::make_unique<Impl>(config))
{
}

WebViewSubView::~WebViewSubView()
{
    // Ensure clean detachment
    if (isAttached()) {
        detach();
    }
}

void WebViewSubView::loadHTML(const std::string& html)
{
    if (impl_->webView) {
        impl_->webView->loadHTML(html);
    }
}

void WebViewSubView::loadURL(const std::string& url)
{
    if (impl_->webView) {
        impl_->webView->loadURL(url);
    }
}

void WebViewSubView::loadFile(const std::string& relativePath)
{
    if (impl_->webView) {
        impl_->webView->loadFile(relativePath);
    }
}

void WebViewSubView::reload()
{
    if (impl_->webView) {
        impl_->webView->reload();
    }
}

void WebViewSubView::evaluateJS(const std::string& script, JsResultCallback callback)
{
    if (impl_->webView) {
        impl_->webView->evaluateJS(script, callback);
    }
}

void WebViewSubView::registerHandler(const std::string& name, WebViewRequestHandler handler)
{
    if (impl_->webView) {
        impl_->webView->registerHandler(name, handler);
    } else {
        // Queue for later registration
        impl_->deferredHandlers.emplace_back(name, handler);
    }
}

void WebViewSubView::unregisterHandler(const std::string& name)
{
    if (impl_->webView) {
        impl_->webView->unregisterHandler(name);
    }
}

void WebViewSubView::setReadyCallback(std::function<void()> callback)
{
    impl_->readyCallback = callback;
    if (impl_->webView) {
        impl_->webView->setReadyCallback(callback);
    }
}

void WebViewSubView::setContentLoadedCallback(std::function<void()> callback)
{
    impl_->contentLoadedCallback = callback;
    if (impl_->webView) {
        impl_->webView->setContentLoadedCallback(callback);
    }
}

void WebViewSubView::setMessageCallback(WebViewMessageCallback callback)
{
    impl_->messageCallback = callback;
    if (impl_->webView) {
        impl_->webView->setMessageCallback(callback);
    }
}

void WebViewSubView::setNavigationCallback(WebViewNavigationCallback callback)
{
    impl_->navigationCallback = callback;
    if (impl_->webView) {
        impl_->webView->setNavigationCallback(callback);
    }
}

void WebViewSubView::setKeyCallback(WebViewKeyCallback callback)
{
    impl_->keyCallback = callback;
    if (impl_->webView) {
        impl_->webView->setKeyCallback(callback);
    }
}

void WebViewSubView::setDownloadCallback(WebViewDownloadCallback callback)
{
    impl_->downloadCallback = callback;
    if (impl_->webView) {
        impl_->webView->setDownloadCallback(callback);
    }
}

void WebViewSubView::setDownloadProgressCallback(WebViewDownloadProgressCallback callback)
{
    impl_->downloadProgressCallback = callback;
    if (impl_->webView) {
        impl_->webView->setDownloadProgressCallback(callback);
    }
}

const WebViewConfig& WebViewSubView::webViewConfig() const
{
    return impl_->webViewConfig;
}

WebView* WebViewSubView::webView() const
{
    return impl_->webView.get();
}

// ─────────────────────────────────────────────────────────────────────────────
// SubView Platform Hooks
// ─────────────────────────────────────────────────────────────────────────────

bool WebViewSubView::doAttach(void* parentNativeView, const SubViewConfig& config, float scale)
{
    // Create the WebView instance
    impl_->webView = std::make_unique<WebView>(impl_->webViewConfig);

    // Apply any callbacks that were set before attach
    impl_->applyDeferredCallbacks();

    // Open the WebView at the specified position
    bool success = impl_->webView->open(
        parentNativeView,
        config.x,
        config.y,
        config.width,
        config.height,
        scale
    );

    if (!success) {
        log::error("WebViewSubView: Failed to open WebView");
        impl_->webView.reset();
        return false;
    }

    // Apply interaction state
    if (!config.interactionEnabled) {
        impl_->webView->setInteractionEnabled(false);
    }

    return true;
}

void WebViewSubView::doDetach()
{
    if (impl_->webView) {
        impl_->webView->close();
        impl_->webView.reset();
    }
}

void WebViewSubView::doSetBounds(float x, float y, float w, float h, float scale)
{
    if (impl_->webView) {
        impl_->webView->setBounds(x, y, w, h, scale);
    }
}

void WebViewSubView::doShow()
{
    if (impl_->webView) {
        impl_->webView->hide(false);
    }
}

void WebViewSubView::doHide()
{
    if (impl_->webView) {
        impl_->webView->hide(true);
    }
}

void WebViewSubView::doSetZOrder(int order)
{
    // Z-ordering is handled by the native view hierarchy
    // The WebView's NSView already supports z-positioning via CALayer
    // For now, we rely on attachment order; future: use layer.zPosition
    (void)order;
}

void WebViewSubView::doSetInteractionEnabled(bool enabled)
{
    if (impl_->webView) {
        impl_->webView->setInteractionEnabled(enabled);
    }
}

void* WebViewSubView::doGetNativeHandle() const
{
    if (impl_->webView) {
        return impl_->webView->nativeHandle();
    }
    return nullptr;
}

} // namespace mgfx

#endif // MGFX_HAS_WEBVIEW
