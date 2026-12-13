/**
 * @file mgfx_webview.cpp
 * @brief Platform-agnostic WebView implementation with Pimpl forwarding
 */

#include "mgfx_webview.h"

#ifdef MGFX_HAS_WEBVIEW

#if defined(__APPLE__)
#include "mgfx_webview_mac.h"
#elif defined(_WIN32)
// #include "mgfx_webview_win.h"  // TODO: Windows implementation
#elif defined(__linux__)
#include "mgfx_webview_linux.h"
#endif

namespace mgfx {

// Platform-specific Impl is defined in mgfx_webview_mac.mm or mgfx_webview_win.cpp

WebView::WebView(const WebViewConfig& config)
    : impl_(std::make_unique<Impl>(config))
{
}

WebView::~WebView() = default;

WebView::WebView(WebView&&) noexcept = default;
WebView& WebView::operator=(WebView&&) noexcept = default;

// -------------------------------------------------------------------------
// Lifecycle
// -------------------------------------------------------------------------

bool WebView::open(void* parentView, float x, float y, float w, float h, float scale) {
    return impl_->open(parentView, x, y, w, h, scale);
}

void WebView::close() {
    impl_->close();
}

void WebView::hide(bool hidden) {
    impl_->hide(hidden);
}

void WebView::setBounds(float x, float y, float w, float h, float scale) {
    impl_->setBounds(x, y, w, h, scale);
}

// -------------------------------------------------------------------------
// Content Loading
// -------------------------------------------------------------------------

void WebView::loadHTML(const std::string& html) {
    impl_->loadHTML(html);
}

void WebView::loadURL(const std::string& url) {
    impl_->loadURL(url);
}

void WebView::loadFile(const std::string& relativePath) {
    impl_->loadFile(relativePath);
}

void WebView::reload() {
    impl_->reload();
}

// -------------------------------------------------------------------------
// JavaScript Execution
// -------------------------------------------------------------------------

void WebView::evaluateJS(const std::string& script, JsResultCallback callback) {
    impl_->evaluateJS(script, std::move(callback));
}

// -------------------------------------------------------------------------
// Request/Response Handlers
// -------------------------------------------------------------------------

void WebView::registerHandler(const std::string& name, WebViewRequestHandler handler) {
    impl_->registerHandler(name, std::move(handler));
}

void WebView::unregisterHandler(const std::string& name) {
    impl_->unregisterHandler(name);
}

// -------------------------------------------------------------------------
// Configuration
// -------------------------------------------------------------------------

const WebViewConfig& WebView::config() const {
    return impl_->config();
}

void* WebView::nativeHandle() const {
    return impl_->nativeHandle();
}

void WebView::setInteractionEnabled(bool enabled) {
    impl_->setInteractionEnabled(enabled);
}

bool WebView::isInteractionEnabled() const {
    return impl_->isInteractionEnabled();
}

// -------------------------------------------------------------------------
// Event Callbacks
// -------------------------------------------------------------------------

void WebView::setReadyCallback(std::function<void()> callback) {
    impl_->setReadyCallback(std::move(callback));
}

void WebView::setContentLoadedCallback(std::function<void()> callback) {
    impl_->setContentLoadedCallback(std::move(callback));
}

void WebView::setMessageCallback(WebViewMessageCallback callback) {
    impl_->setMessageCallback(std::move(callback));
}

void WebView::setNavigationCallback(WebViewNavigationCallback callback) {
    impl_->setNavigationCallback(std::move(callback));
}

void WebView::setKeyCallback(WebViewKeyCallback callback) {
    impl_->setKeyCallback(std::move(callback));
}

void WebView::setDownloadCallback(WebViewDownloadCallback callback) {
    impl_->setDownloadCallback(std::move(callback));
}

void WebView::setDownloadProgressCallback(WebViewDownloadProgressCallback callback) {
    impl_->setDownloadProgressCallback(std::move(callback));
}

} // namespace mgfx

#endif // MGFX_HAS_WEBVIEW
