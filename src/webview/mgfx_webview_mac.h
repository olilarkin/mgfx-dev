/**
 * @file mgfx_webview_mac.h
 * @brief macOS WebView implementation using WKWebView
 * @internal This is an internal header, not part of the public API
 */

#pragma once

#ifdef MGFX_HAS_WEBVIEW
#if defined(__APPLE__)

#include "mgfx_webview.h"
#include <unordered_map>

// Forward declare Objective-C types to avoid importing headers
#ifdef __OBJC__
@class WKWebView;
@class MGFXWebViewDelegate;
@class MGFXScriptMessageHandler;
@class MGFXURLSchemeHandler;
@class MGFXDownloadDelegate;
#else
typedef void WKWebView;
typedef void MGFXWebViewDelegate;
typedef void MGFXScriptMessageHandler;
typedef void MGFXURLSchemeHandler;
typedef void MGFXDownloadDelegate;
#endif

namespace mgfx {

/// macOS implementation of WebView using WKWebView
struct WebView::Impl {
    explicit Impl(const WebViewConfig& config);
    ~Impl();

    // Lifecycle
    bool open(void* parentView, float x, float y, float w, float h, float scale);
    void close();
    void hide(bool hidden);
    void setBounds(float x, float y, float w, float h, float scale);

    // Content loading
    void loadHTML(const std::string& html);
    void loadURL(const std::string& url);
    void loadFile(const std::string& relativePath);
    void reload();

    // JavaScript
    void evaluateJS(const std::string& script, JsResultCallback callback);

    // Request handlers
    void registerHandler(const std::string& name, WebViewRequestHandler handler);
    void unregisterHandler(const std::string& name);

    // Accessors
    const WebViewConfig& config() const { return config_; }
    void* nativeHandle() const;

    // Interaction control
    void setInteractionEnabled(bool enabled);
    bool isInteractionEnabled() const;

    // Callbacks
    void setReadyCallback(std::function<void()> callback) { readyCallback_ = std::move(callback); }
    void setContentLoadedCallback(std::function<void()> callback) { contentLoadedCallback_ = std::move(callback); }
    void setMessageCallback(WebViewMessageCallback callback) { messageCallback_ = std::move(callback); }
    void setNavigationCallback(WebViewNavigationCallback callback) { navigationCallback_ = std::move(callback); }
    void setKeyCallback(WebViewKeyCallback callback) { keyCallback_ = std::move(callback); }
    void setDownloadCallback(WebViewDownloadCallback callback) { downloadCallback_ = std::move(callback); }
    void setDownloadProgressCallback(WebViewDownloadProgressCallback callback) { downloadProgressCallback_ = std::move(callback); }

    // Called by Objective-C delegates
    void onReady();
    void onContentLoaded();
    void onMessage(const std::string& json);
    void onInvoke(int requestId, const std::string& method, const std::string& args);
    void onKeyEvent(const WebViewKeyEvent& event);
    bool shouldAllowNavigation(const std::string& url);

    // Download handling
    std::string onDownloadRequest(const WebViewDownloadRequest& request);
    void onDownloadProgress(const WebViewDownloadProgress& progress);
    void* activeDownloadsSet() const { return activeDownloads_; }

private:
    WebViewConfig config_;

    // Objective-C objects (stored as void* to avoid ObjC in header)
    void* webView_ = nullptr;           // WKWebView*
    void* delegate_ = nullptr;          // MGFXWebViewDelegate*
    void* messageHandler_ = nullptr;    // MGFXScriptMessageHandler*
    void* schemeHandler_ = nullptr;     // MGFXURLSchemeHandler*
    void* activeDownloads_ = nullptr;   // NSMutableSet* of MGFXDownloadDelegate*

    // Callbacks
    std::function<void()> readyCallback_;
    std::function<void()> contentLoadedCallback_;
    WebViewMessageCallback messageCallback_;
    WebViewNavigationCallback navigationCallback_;
    WebViewKeyCallback keyCallback_;
    WebViewDownloadCallback downloadCallback_;
    WebViewDownloadProgressCallback downloadProgressCallback_;

    // Request handlers
    std::unordered_map<std::string, WebViewRequestHandler> handlers_;

    // Helper to resolve promise in JavaScript
    void resolveInvoke(int requestId, const std::string& result, const std::string& error = "");
};

} // namespace mgfx

#endif // __APPLE__
#endif // MGFX_HAS_WEBVIEW
