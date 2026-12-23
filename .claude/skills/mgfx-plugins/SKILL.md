---
name: mgfx-plugins
description: Embed MGFX in audio plugins and other host applications. Use for plugin mode, attaching to an existing NSView or HWND, non-blocking rendering with start() and stop(), or conflicts between plugins in one host.
---

# mgfx-plugins Skill

Use this skill when the user asks about plugin mode, embedding MGFX in host applications, NSView/HWND attachment, or non-blocking rendering.

## Plugin Integration

MGFX can be embedded within host applications (DAWs, video editors, etc.) by attaching to existing native views.

## Basic Setup

```cpp
// Attach to existing NSView (macOS) or HWND (Windows)
mgfx::Config config;
config.nativeView = parentView;  // NSView* or HWND
config.width = 800;
config.height = 600;

// Create() infers pluginMode from config.nativeView != nullptr
auto ctx = mgfx::Context::Create(config);
auto* window = ctx->windows()[0];
window->setRenderCallback([](WGPURenderPassEncoder e) { /* render */ });
ctx->start();  // Vsync-driven thread (non-blocking)
```

When `config.nativeView` is set, `Create(config)` automatically enables plugin-safe SDL initialization (see [Cross-Plugin Safety](#cross-plugin-safety) below).

## Run Modes

MGFX supports two run modes:

| Mode | Method | Use Case |
|------|--------|----------|
| Blocking | `ctx.run()` | Standalone apps (owns main loop) |
| Non-blocking | `ctx.start()`/`ctx.stop()` | Plugins (host owns main loop) |

### Blocking Mode (Standalone)

```cpp
auto ctx = mgfx::Context::Create(config);  // nullptr on failure
auto* window = ctx->windows()[0];
window->setRenderCallback([](auto) { /* render */ });
ctx->run();  // Blocks until all windows close
```

### Non-blocking Mode (Plugin)

```cpp
auto ctx = mgfx::Context::Create(config);
auto* window = ctx->windows()[0];
window->setRenderCallback([](auto) { /* render */ });

ctx->start();  // Starts rendering thread, returns immediately

// Regularly on the host's UI thread (e.g. a timer) while the editor is open:
ctx->pollEvents();  // dispatches this context's events

ctx->stop();   // Stops rendering thread
```

## Platform-Specific Native Views

### macOS (NSView)

```cpp
// In your plugin's view creation
NSView* hostView = /* provided by host */;

mgfx::Config config;
config.nativeView = (__bridge void*)hostView;
config.width = hostView.bounds.size.width;
config.height = hostView.bounds.size.height;
```

### Windows (HWND)

```cpp
HWND hostWindow = /* provided by host */;

mgfx::Config config;
config.nativeView = hostWindow;

RECT rect;
GetClientRect(hostWindow, &rect);
config.width = rect.right - rect.left;
config.height = rect.bottom - rect.top;
```

## Cross-Thread Communication

Use `postUpdate()` for thread-safe updates from host threads:

```cpp
// From audio thread or host callback
ctx->postUpdate([this, newValue] {
    // This runs on the render thread
    // Safe to update rendering state here
    myParameter = newValue;
});
```

## Resize Handling

Handle resize from the host:

```cpp
void onHostResize(int newWidth, int newHeight) {
    window->setSize(newWidth, newHeight);
}
```

SDL can't see the display scale change of an embedded view, so its pixel size can stay at the one it was
created with and the result looks blurry or stretched. If the host view knows its backing pixels
(`convertSizeToBacking:` on macOS), pass them:

```cpp
window->setSizePixels(newWidth, newHeight, backingWidth, backingHeight);
```

## Static Linking

For plugin distribution, enable static linking to avoid dependency issues:

```cmake
set(MGFX_STATIC ON)
```

This links all dependencies statically into your plugin.

## Build Configuration

```cmake
# Plugin target
add_library(my_plugin MODULE plugin.cpp)
target_link_libraries(my_plugin PRIVATE mgfx)

# Enable static linking
set(MGFX_STATIC ON CACHE BOOL "" FORCE)

# Disable features not needed in plugins
set(MGFX_ENABLE_IMGUI OFF CACHE BOOL "" FORCE)
```

## Cross-Plugin Safety

When multiple plugins from different manufacturers each statically link MGFX, their statics are fully isolated (separate dylib data segments), but **process-global OS resources can conflict**. SDL3 is the main risk: `NSApplication` (macOS), window class registration (Windows), event pump, and signal handlers are all process-global.

`ContextOptions::pluginMode` (or `config.nativeView != nullptr`, which infers it) addresses this by:
- Only initializing `SDL_INIT_VIDEO` — skips JOYSTICK, GAMEPAD, and AUDIO subsystems that conflict with the host (controllers can be opted into, see below)
- Setting `SDL_HINT_NO_SIGNAL_HANDLERS` to prevent SDL from installing signal handlers that interfere with the DAW

### Explicit ContextOptions

Use `ContextOptions` when you need plugin-safe init before creating any windows:

```cpp
auto ctx = mgfx::Context::Create({.pluginMode = true});
// Later: ctx->createWindow(config);
```

### Automatic Inference

`Create(config)` infers plugin mode from `config.nativeView`:

```cpp
mgfx::Config config;
config.nativeView = parentView;  // non-null → pluginMode = true
auto ctx = mgfx::Context::Create(config);
```

### Game Controllers in Plugins

Off by default. To opt in, create the context from `ContextOptions`, then the window:

```cpp
auto ctx = mgfx::Context::Create({.pluginMode = true, .enableGamepads = true});
mgfx::Config config;
config.nativeView = parentView;
ctx->createWindow(config);
```

Controller support starts on the first `pollEvents()` / `start()` / `runFrame()` (main thread). Input arrives regardless of focus (the host owns it). Poll with `mgfx::gamepads::state()` from the render thread, or handle `Gamepad*` events delivered by `pollEvents()`. Static iOS builds must link the `GameController` and `CoreHaptics` frameworks.

Dawn/WebGPU and Skia are low-risk — GPU APIs support multiple consumers per process, and multiple Skia GPU contexts on the same device is a supported configuration.

## Plugin Lifecycle

```cpp
class MyPlugin {
    std::unique_ptr<mgfx::Context> ctx_;

public:
    void open(void* parentView, int width, int height) {
        mgfx::Config config;
        config.nativeView = parentView;
        config.width = width;
        config.height = height;

        ctx_ = mgfx::Context::Create(config);
        if (!ctx_) return;
        auto* window = ctx_->windows()[0];
        window->setRenderCallback([this](auto e) { render(e); });
        ctx_->start();
    }

    // Call from a host UI timer. Cancel the timer before close()
    void idle() {
        if (ctx_) ctx_->pollEvents();
    }

    void close() {
        if (ctx_) {
            ctx_->stop();
            ctx_.reset();
        }
    }

    void resize(int width, int height) {
        if (ctx_ && ctx_->windowCount() > 0) {
            ctx_->windows()[0]->setSize(width, height);
        }
    }

private:
    void render(WGPURenderPassEncoder encoder) {
        // Your rendering code
    }
};
```
