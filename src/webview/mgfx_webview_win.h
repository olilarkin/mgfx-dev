#pragma once

#include "mgfx_webview.h"

namespace mgfx {

struct WebView::Impl {
    explicit Impl(const WebViewConfig& config) : config_(config) {}
    ~Impl() { close(); }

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

    struct Session;
    std::shared_ptr<Session> session_;
    bool interactive_ = true;
    WebViewConfig config_;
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

};

} // namespace mgfx
