/**
 * @ingroup Optional
 * @file mgfx_webview.h
 * @brief Cross-platform WebView integration for MGFX
 *
 * Provides native WebView support using WKWebView (macOS/iOS), WebView2 (Windows) or
 * WebKitGTK (Linux, rendered offscreen and drawn by MGFX; see mgfx_webview_linux.h).
 * Enable with CMake option: `-DMGFX_ENABLE_WEBVIEW=ON`
 *
 * Features:
 * - Load HTML, URLs, or local files via custom URL scheme
 * - Bidirectional JavaScript communication (fire-and-forget + request/response)
 * - Navigation filtering, keyboard forwarding, transparency support
 * - Developer tools toggle
 */

#pragma once

#ifdef MGFX_HAS_WEBVIEW

#include "mgfx_types.h"
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

namespace mgfx {

/// WebView configuration
struct WebViewConfig {
    bool opaque = true;                    ///< false = transparent background
    bool enableDevTools = false;           ///< Enable inspector/developer tools
    std::string customUrlScheme = "mgfx";  ///< Custom URL scheme (e.g., "mgfx" -> mgfx://)
    std::string webRoot;                   ///< Local content directory (absolute or relative to executable)
    uint32_t backgroundColor = 0xFFFFFF;   ///< Background color shown before content loads (RGB hex)
};

/// Key event data forwarded from WebView
struct WebViewKeyEvent {
    int keyCode = 0;    ///< DOM keyCode
    bool isDown = true; ///< true = keydown, false = keyup
    bool shift = false;
    bool ctrl = false;
    bool alt = false;
    bool meta = false;  ///< Command key on macOS
};

/// Callback for JavaScript execution results
using JsResultCallback = std::function<void(const std::string& result)>;

/// Callback for fire-and-forget messages from JavaScript (mgfx.send())
using WebViewMessageCallback = std::function<void(const std::string& json)>;

/// Callback for navigation requests - return false to block navigation
using WebViewNavigationCallback = std::function<bool(const std::string& url)>;

/// Callback for keyboard events forwarded from WebView
using WebViewKeyCallback = std::function<void(const WebViewKeyEvent& event)>;

/// Handler for request/response pattern (JS calls C++, expects response)
/// @param args JSON string of arguments from JavaScript
/// @return JSON string response to send back to JavaScript
using WebViewRequestHandler = std::function<std::string(const std::string& args)>;

/// Information about a pending download
struct WebViewDownloadRequest {
    std::string url;                ///< URL being downloaded
    std::string suggestedFilename;  ///< Suggested filename from server
    std::string mimeType;           ///< MIME type if available
    int64_t expectedSize = -1;      ///< Expected file size (-1 if unknown)
};

/// Download progress information
struct WebViewDownloadProgress {
    std::string url;              ///< URL being downloaded
    std::string destinationPath;  ///< Where the file is being saved
    int64_t bytesReceived = 0;    ///< Bytes downloaded so far
    int64_t totalBytes = -1;      ///< Total expected bytes (-1 if unknown)
    bool complete = false;        ///< True when download finished
    std::string error;            ///< Error message if download failed
};

/// Callback for download requests - return destination path, or empty string to deny
using WebViewDownloadCallback = std::function<std::string(const WebViewDownloadRequest& request)>;

/// Callback for download progress updates
using WebViewDownloadProgressCallback = std::function<void(const WebViewDownloadProgress& progress)>;

/**
 * @brief Cross-platform WebView wrapper
 *
 * Provides a native WebView that can be attached to an MGFX Window.
 * Supports bidirectional communication with JavaScript via:
 * - Fire-and-forget: JS calls mgfx.send({...}), C++ receives via setMessageCallback()
 * - Request/response: JS calls await mgfx.invoke("method", args), C++ handler returns response
 *
 * Example:
 * @code
 * mgfx::WebViewConfig config{
 *     .enableDevTools = true,
 *     .webRoot = "web"
 * };
 * mgfx::WebView webView(config);
 *
 * webView.registerHandler("getData", [](const std::string& args) {
 *     return R"({"value": 42})";
 * });
 *
 * webView.setMessageCallback([](const std::string& json) {
 *     std::cout << "Message: " << json << "\n";
 * });
 *
 * webView.setReadyCallback([&]() {
 *     webView.loadFile("index.html");
 * });
 *
 * webView.open(window->nativeHandle(), 0, 0, width, height);
 * @endcode
 */
class MGFX_API WebView {
public:
    explicit WebView(const WebViewConfig& config = {});
    ~WebView();

    // Non-copyable, movable
    WebView(const WebView&) = delete;
    WebView& operator=(const WebView&) = delete;
    WebView(WebView&&) noexcept;
    WebView& operator=(WebView&&) noexcept;

    // -------------------------------------------------------------------------
    // Lifecycle
    // -------------------------------------------------------------------------

    /// Open the WebView attached to a parent view (NSView* or NSWindow* on macOS, HWND on Windows,
    /// the window's SDL_Window* on Linux)
    /// @param parentView Native view handle from Window::nativeHandle()
    /// @param x Left position in pixels
    /// @param y Top position in pixels
    /// @param w Width in pixels
    /// @param h Height in pixels
    /// @param scale Display scale factor (e.g., 2.0 for Retina)
    /// @return true if initialization started. On Windows, wait for the ready callback.
    bool open(void* parentView, float x, float y, float w, float h, float scale = 1.0f);

    /// Close and destroy the WebView
    void close();

    /// Show or hide the WebView
    void hide(bool hidden);

    /// Update the WebView's position and size
    void setBounds(float x, float y, float w, float h, float scale = 1.0f);

    // -------------------------------------------------------------------------
    // Content Loading
    // -------------------------------------------------------------------------

    /// Load HTML content directly
    void loadHTML(const std::string& html);

    /// Navigate to a URL
    void loadURL(const std::string& url);

    /// Load a file relative to webRoot using the custom URL scheme
    /// @param relativePath Path relative to webRoot (e.g., "index.html")
    void loadFile(const std::string& relativePath);

    /// Reload the current page
    void reload();

    // -------------------------------------------------------------------------
    // JavaScript Execution (C++ -> JS)
    // -------------------------------------------------------------------------

    /// Execute JavaScript code in the WebView
    /// @param script JavaScript code to execute
    /// @param callback Optional callback to receive the result
    void evaluateJS(const std::string& script, JsResultCallback callback = nullptr);

    // -------------------------------------------------------------------------
    // Request/Response Handlers (JS -> C++ with response)
    // -------------------------------------------------------------------------

    /// Register a handler that JavaScript can call via mgfx.invoke()
    /// @param name Method name (e.g., "getData")
    /// @param handler Function that takes JSON args and returns JSON response
    void registerHandler(const std::string& name, WebViewRequestHandler handler);

    /// Unregister a previously registered handler
    void unregisterHandler(const std::string& name);

    // -------------------------------------------------------------------------
    // Configuration
    // -------------------------------------------------------------------------

    /// Get the current configuration
    const WebViewConfig& config() const;

    /// Get the native WebView handle (WKWebView* on macOS, ICoreWebView2* on Windows, WebKitWebView* on Linux)
    void* nativeHandle() const;

    /// Enable or disable mouse/keyboard interaction with the WebView
    /// When disabled, the WebView is rendered but doesn't receive input events
    void setInteractionEnabled(bool enabled);

    /// Check if interaction is currently enabled
    bool isInteractionEnabled() const;

    // -------------------------------------------------------------------------
    // Event Callbacks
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

    /// Called when a download is about to start - return destination path or empty to deny
    /// If no callback is set, downloads are denied by default
    void setDownloadCallback(WebViewDownloadCallback callback);

    /// Called with progress updates during downloads
    void setDownloadProgressCallback(WebViewDownloadProgressCallback callback);

    // Internal - implementation details
    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx

#endif // MGFX_HAS_WEBVIEW
