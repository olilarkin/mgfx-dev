---
name: mgfx-webview
description: Embed web content in MGFX windows with WebView. Use for HTML panels, WKWebView, positioned or transparent SubViews, or messaging between JavaScript and C++.
---

# mgfx-webview Skill

Use this skill when the user asks about WebView, embedded web content, HTML panels, WKWebView, or JavaScript↔C++ communication.

## Overview

MGFX provides WebView integration for embedding web content within windows. Two modes are available:

1. **Full-window WebView** - WebView covers entire window (original API)
2. **SubView WebView** - Positioned WebView with transparency, layered over Skia/WebGPU content

**Requirements:**
- `MGFX_ENABLE_WEBVIEW=ON` (default: ON)
- macOS: WKWebView (always available)
- Linux: WebKitGTK (`webkit2gtk-4.1` and `gtk+-3.0`, found with pkg-config; without them the build has no WebView support)
- Windows: WebView2 Runtime on a COM STA UI thread. CMake fetches the SDK and links the loader statically.

## SubView Architecture (Recommended)

SubViews allow embedding WebViews at specific positions within a window, with transparency and z-ordering support.

### Basic Usage

```cpp
#include "mgfx.h"
#include "mgfx_subview.h"
#include "mgfx_webview_subview.h"

auto ctx = mgfx::Context::Create();
auto* win = ctx->createWindow({.title = "Embedded WebView", .width = 800, .height = 600});

// Skia renders background
win->setSkiaRenderCallback([](SkCanvas* canvas) {
    canvas->clear(SK_ColorDARKGRAY);
    // Draw background content...
});

// Create WebView SubView - set callbacks BEFORE attachment
auto webViewPtr = std::make_unique<mgfx::WebViewSubView>(mgfx::WebViewConfig{
    .opaque = false,           // Enable transparency
    .enableDevTools = true,
    .customUrlScheme = "mgfx",
    .webRoot = "web"           // Relative to executable
});

// Set callbacks before attachment (ready callback fires during attachment)
webViewPtr->setReadyCallback([view = webViewPtr.get()]() {
    view->loadFile("panel.html");
});

webViewPtr->setMessageCallback([](const std::string& json) {
    std::cout << "Message from JS: " << json << "\n";
});

// Register handlers before attachment
webViewPtr->registerHandler("getData", [](const std::string& args) {
    return R"({"value": 42})";
});

// Attach to window at specific position
win->addSubView(std::move(webViewPtr), mgfx::SubViewConfig{
    .x = 50, .y = 50,
    .width = 300, .height = 200,
    .transparent = true
});

ctx->run();
```

### SubViewConfig Options

| Option | Type | Default | Description |
|--------|------|---------|-------------|
| `x` | float | 0 | X position (logical coords, top-left origin) |
| `y` | float | 0 | Y position (logical coords, top-left origin) |
| `width` | float | 100 | Width in logical pixels |
| `height` | float | 100 | Height in logical pixels |
| `transparent` | bool | false | Enable click-through for transparent regions |
| `interactionEnabled` | bool | true | Whether subview receives input events |
| `zOrder` | int | 0 | Z-order (higher = on top) |

### Transparency

For transparent WebViews showing Skia content underneath:

1. **C++ Config**: Set `WebViewConfig.opaque = false`
2. **SubViewConfig**: Set `transparent = true`
3. **HTML/CSS**: Use transparent backgrounds:

```css
html, body {
    background: rgba(40, 42, 54, 0.7);  /* 70% opaque */
}
```

### Window Integration API

```cpp
// Add a SubView to window
SubView* addSubView(std::unique_ptr<SubView> subView, const SubViewConfig& config);

// Remove a SubView
void removeSubView(SubView* subView);

// Get SubView count
size_t subViewCount() const;

// Get SubView by index
SubView* subViewAt(size_t index) const;

// Convenience factory (creates and attaches in one call)
// NOTE: Callbacks set after this won't catch the ready event!
WebViewSubView* createWebView(const WebViewConfig& webViewConfig,
                               const SubViewConfig& subViewConfig);
```

### SubView Class API

```cpp
// Lifecycle
bool attach(Window* parent, const SubViewConfig& config);
void detach();
bool isAttached() const;

// Geometry
void setBounds(float x, float y, float w, float h);
void getBounds(float& x, float& y, float& w, float& h) const;

// Visibility
void show();
void hide();
bool isVisible() const;

// Z-Order
void setZOrder(int order);
int zOrder() const;

// Interaction
void setInteractionEnabled(bool enabled);
bool isInteractionEnabled() const;

// Hit testing (for click-through)
void setHitTestCallback(HitTestCallback callback);
HitTestResult hitTest(float x, float y) const;
```

## Full-Window WebView (Legacy)

For WebViews covering the entire window:

```cpp
#include "mgfx_webview.h"

mgfx::WebView webView(mgfx::WebViewConfig{
    .opaque = true,
    .enableDevTools = true,
    .customUrlScheme = "mgfx",
    .webRoot = "web"
});

// Set callbacks
webView.setReadyCallback([&]() {
    webView.loadFile("index.html");
});

// Get native handle and open (on Linux, pass the SDL_Window* itself)
#if defined(__linux__)
void* nativeHandle = window->sdlWindow();
#else
#if defined(_WIN32)
const char* property = SDL_PROP_WINDOW_WIN32_HWND_POINTER;
#else
const char* property = SDL_PROP_WINDOW_COCOA_WINDOW_POINTER;
#endif
void* nativeHandle = SDL_GetPointerProperty(
    SDL_GetWindowProperties(window->sdlWindow()), property, nullptr);
#endif

webView.open(nativeHandle, 0, 0, window->width(), window->height(),
             window->displayScale());
```

## WebViewConfig Options

| Option | Type | Default | Description |
|--------|------|---------|-------------|
| `opaque` | bool | true | false = transparent background |
| `enableDevTools` | bool | false | Allow right-click → Inspect |
| `customUrlScheme` | string | "mgfx" | URL scheme for local files |
| `webRoot` | string | "" | Root directory for local files (absolute, or relative to the executable) |
| `backgroundColor` | uint32_t | 0xFFFFFF | Color shown before the content loads (RGB) |

## JavaScript ↔ C++ Communication

### Fire-and-Forget Messages (JS → C++)

```javascript
// JavaScript
mgfx.send({ type: 'buttonClicked', id: 42 });
```

```cpp
// C++
webView.setMessageCallback([](const std::string& json) {
    std::cout << "Message: " << json << "\n";
});
```

### Request/Response (JS → C++ → JS)

```javascript
// JavaScript
const result = await mgfx.invoke('getData', { key: 'foo' });
console.log(result);  // { value: 'bar' }
```

```cpp
// C++
webView.registerHandler("getData", [](const std::string& args) {
    // args is JSON string: {"key":"foo"}
    return R"({"value": "bar"})";  // Return JSON string
});
```

### Execute JavaScript (C++ → JS)

```cpp
webView.evaluateJS("document.title", [](const std::string& result) {
    std::cout << "Title: " << result << "\n";
});

// Fire-and-forget
webView.evaluateJS("console.log('Hello from C++')");
```

## Content Loading

```cpp
// Load file via custom URL scheme (e.g., mgfx://index.html)
webView.loadFile("index.html");

// Load remote URL
webView.loadURL("https://example.com");

// Load HTML directly
webView.loadHTML("<html><body><h1>Hello</h1></body></html>");

// Reload current page
webView.reload();
```

## Event Callbacks

```cpp
// WebView ready to load content
webView.setReadyCallback([]() { ... });

// Page finished loading
webView.setContentLoadedCallback([]() { ... });

// Navigation filtering (return false to block)
webView.setNavigationCallback([](const std::string& url) {
    return url.starts_with("mgfx://");  // Only allow custom scheme
});

// Keyboard events (when not in INPUT/TEXTAREA)
webView.setKeyCallback([](const mgfx::WebViewKeyEvent& event) {
    if (event.keyCode == 27) { /* Escape pressed */ }
});

// Download handling
webView.setDownloadCallback([](const mgfx::WebViewDownloadRequest& req) {
    return "/tmp/" + req.suggestedFilename;  // Return save path
});

webView.setDownloadProgressCallback([](const mgfx::WebViewDownloadProgress& prog) {
    if (prog.complete) { /* Download finished */ }
});
```

## Handling Window Resize

```cpp
window->setEventCallback([&](const mgfx::Event& event) {
    if (event.type == mgfx::Event::Type::WindowResized) {
        // Update SubView bounds
        webView->setBounds(50, 50,
                          std::min(400.0f, window->width() - 100.0f),
                          std::min(300.0f, window->height() - 100.0f));
    }
});
```

## Important Notes

1. **Callback Timing**: Set callbacks before attachment. The ready callback fires during attachment on macOS and asynchronously on Windows.

2. **Handler Registration**: Handlers can be registered before or after attachment - they're queued and applied when the WebView is created.

3. **Coordinate System**: SubView uses top-left origin (like HTML), converted internally for macOS bottom-left origin.

4. **Z-Order**: SubViews are added above SDL's Metal view. Multiple SubViews are ordered by their `zOrder` value.

5. **Thread Safety**: WebView operations should be called from the main thread.

## Linux (WebKitGTK)

A GTK widget can't be placed inside an SDL window (on Wayland not at all), so on Linux the WebView renders offscreen and MGFX draws it:

- The WebKitWebView lives in a `GtkOffscreenWindow`. Its pixels are drawn onto the parent window each frame as a *layer* (`Window::addLayer()`), after the overlay canvas and before ImGui, so ImGui draws over WebViews.
- The window's mouse, wheel and keyboard events over the WebView are sent to WebKit and not to the window's event callback; a click elsewhere takes the keyboard focus away from it. A transparent WebView (`opaque = false`) only takes the events over pixels it drew.
- GTK's main loop runs once per frame, from the layer. Use `Context::run()` (or `runFrame()`); the WebView's thread is the one that renders its window.
- WebKit paints in software (an offscreen window has no GL context): fine for UI panels and editors, slow for WebGL or large animated pages. Opaque views are copied straight from WebKit; transparent ones go through `webkit_web_view_get_snapshot()`, because WebKitGTK loses content when it repaints part of a transparent page.
- Clipboard: Ctrl+C/X/V (and Ctrl/Shift+Insert, Shift+Delete), `navigator.clipboard` and `document.execCommand('copy'/'cut')` go through SDL's clipboard. WebKitGTK's own clipboard doesn't work from an offscreen window, so middle-click paste is disabled.
- Not available: the context menu and `<select>` drop-down lists (GTK menus can't open from an offscreen window), IME composition (text arrives as committed text). Developer tools open in their own window with F12 or Ctrl+Shift+I when `enableDevTools` is set.
