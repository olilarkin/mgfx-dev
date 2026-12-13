/**
 * @file mgfx_webview_linux.h
 * @brief Linux WebView implementation using WebKitGTK, rendered offscreen
 * @internal This is an internal header, not part of the public API
 *
 * A GTK widget can't be placed inside an SDL window (on Wayland not at all),
 * so the WebKitWebView lives in a GtkOffscreenWindow. Each frame the WebView
 * draws its latest pixels onto the parent mgfx::Window as a layer, and the
 * window's mouse and keyboard events in its area are sent on to WebKit.
 */

#pragma once

#ifdef MGFX_HAS_WEBVIEW
#if defined(__linux__)

#include "mgfx_webview.h"
#include "include/core/SkImage.h"
#include "include/core/SkRefCnt.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

typedef struct _GtkWidget GtkWidget;
typedef struct _WebKitWebView WebKitWebView;
typedef struct _WebKitDownload WebKitDownload;
typedef struct _cairo_surface cairo_surface_t;
class SkCanvas;

namespace mgfx {

class Window;
struct Event;

struct WebView::Impl {
    explicit Impl(const WebViewConfig& config);
    ~Impl();

    bool open(void* parentView, float x, float y, float w, float h, float scale);
    void close();
    void hide(bool hidden);
    void setBounds(float x, float y, float w, float h, float scale);

    void loadHTML(const std::string& html);
    void loadURL(const std::string& url);
    void loadFile(const std::string& relativePath);
    void reload();

    void evaluateJS(const std::string& script, JsResultCallback callback);

    void registerHandler(const std::string& name, WebViewRequestHandler handler);
    void unregisterHandler(const std::string& name);

    const WebViewConfig& config() const { return config_; }
    void* nativeHandle() const { return webView_; }

    void setInteractionEnabled(bool enabled);
    bool isInteractionEnabled() const { return interactionEnabled_; }

    void setReadyCallback(std::function<void()> callback) { readyCallback_ = std::move(callback); }
    void setContentLoadedCallback(std::function<void()> callback) { contentLoadedCallback_ = std::move(callback); }
    void setMessageCallback(WebViewMessageCallback callback) { messageCallback_ = std::move(callback); }
    void setNavigationCallback(WebViewNavigationCallback callback) { navigationCallback_ = std::move(callback); }
    void setKeyCallback(WebViewKeyCallback callback) { keyCallback_ = std::move(callback); }
    void setDownloadCallback(WebViewDownloadCallback callback) { downloadCallback_ = std::move(callback); }
    void setDownloadProgressCallback(WebViewDownloadProgressCallback callback) { downloadProgressCallback_ = std::move(callback); }

    // Called from the GTK signal handlers
    void onContentLoaded();
    void onScriptMessage(const std::string& channel, const std::string& body);
    bool shouldAllowNavigation(const std::string& url);
    std::string onDownloadRequest(const WebViewDownloadRequest& request);
    void onDownloadProgress(const WebViewDownloadProgress& progress);
    void onDamage();
    void onWindowDestroyed();
    void onPointerTargetChanged(bool link, bool editable);
    const std::string& webRoot() const { return webRoot_; }

private:
    // The layer on the parent window
    void draw(SkCanvas* canvas);
    bool handleEvent(const Event& event);

    // Sizes the WebKit widget so that it renders at the window's pixel density
    void applySize();
    float pixelScale() const;
    // Opaque views: draw the widget now. Transparent views: ask WebKit for a
    // snapshot (WebKitGTK's incremental painting loses content on transparent
    // backgrounds), which arrives asynchronously.
    void captureNow();
    void requestSnapshot();
    void setPixels(cairo_surface_t* surface);

    bool contains(float x, float y) const;
    bool hitsContent(float x, float y) const;
    void setFocused(bool focused);
    void sendCrossing(bool enter, float x, float y);
    void sendMotion(float x, float y);
    void sendButton(int button, bool down, int clicks, float x, float y);
    void sendScroll(float dx, float dy, float x, float y);
    void sendKey(unsigned keyval, bool down, unsigned state);
    void sendText(const char* utf8);
    unsigned modifierState() const;

    void resolveInvoke(int requestId, const std::string& result, const std::string& error = "");
    void copyToClipboard(bool cut);
    void pasteFromClipboard();
    std::string clipboardRequest(const std::string& method, const std::string& argsJson);

    WebViewConfig config_;
    std::string webRoot_;  // config_.webRoot made absolute

    GtkWidget* offscreen_ = nullptr;  // GtkOffscreenWindow
    WebKitWebView* webView_ = nullptr;

    Window* window_ = nullptr;
    int layerId_ = 0;

    // Bounds in the window's logical coordinates
    float x_ = 0, y_ = 0, w_ = 0, h_ = 0;
    float scale_ = 0;     // window pixels per logical unit
    int gdkScale_ = 1;    // GDK's (integer) scale: WebKit renders at widget size times this
    float zoom_ = 1;      // widget units per logical unit (scale_ / gdkScale_), also the page zoom
    int pixelW_ = 0, pixelH_ = 0;

    bool hidden_ = false;
    bool interactionEnabled_ = true;
    bool focused_ = false;
    bool pointerInside_ = false;
    uint32_t buttonsHeld_ = 0;   // buttons pressed inside, as a bit per SDL button
    unsigned sdlMods_ = 0;       // last seen KeyMod bits
    float lastX_ = 0, lastY_ = 0;
    bool overLink_ = false, overEditable_ = false;

    // Latest pixels: CPU copy (for hit testing transparent views) and texture
    bool dirty_ = true;          // WebKit has painted since the last capture
    bool snapshotPending_ = false;
    void* snapshotCancel_ = nullptr;  // GCancellable for the pending snapshot
    bool uploadNeeded_ = false;  // image_ is a new raster image
    std::vector<uint8_t> pixels_;  // premultiplied BGRA, pixelW_ x pixelH_
    sk_sp<SkImage> image_;

    std::function<void()> readyCallback_;
    std::function<void()> contentLoadedCallback_;
    WebViewMessageCallback messageCallback_;
    WebViewNavigationCallback navigationCallback_;
    WebViewKeyCallback keyCallback_;
    WebViewDownloadCallback downloadCallback_;
    WebViewDownloadProgressCallback downloadProgressCallback_;

    std::unordered_map<std::string, WebViewRequestHandler> handlers_;
};

} // namespace mgfx

#endif // __linux__
#endif // MGFX_HAS_WEBVIEW
