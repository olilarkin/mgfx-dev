#pragma once
#ifdef _WIN32
#include <windows.h>
#include "windows_resource.h"
#elif defined(__APPLE__)
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#else
#include <cstdio>
#endif
#include <algorithm>
#include <functional>
#include <chrono>
#include <string_view>
#include <mgfx/mgfx_context.h>
#include <mgfx/mgfx_js.h>
#include <mgfx/mgfx_canvas.h>
#include <mgfx/mgfx_resources.h>
#include <mgfx/mgfx_widget_context.h>
#include <include/core/SkCanvas.h>
#include <mgfx/mgfx_framecapture.h>
#include <fstream>

namespace {
double saverTime() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
#ifdef _WIN32
using SaverView = HWND;
void logError(const std::string& message, const std::string& stack = {}) {
    OutputDebugStringA(("MGFXSaver: " + message + "\n" + stack + "\n").c_str());
}
#elif defined(__APPLE__)
using SaverView = NSView*;
void logError(const std::string& message, const std::string& stack) {
    NSLog(@"MGFXSaver: %s\n%s", message.c_str(), stack.c_str());
}
#else
// An X11 window supplied by XScreenSaver, or none for a window of our own.
struct LinuxView {
    unsigned long window = 0;
    int width = 0, height = 0;
    bool fullscreen = true;
};
using SaverView = const LinuxView&;
void logError(const std::string& message, const std::string& stack = {}) {
    std::fprintf(stderr, "MGFXSaver: %s\n%s%s", message.c_str(), stack.c_str(),
                 stack.empty() || stack.back() == '\n' ? "" : "\n");
}
#endif
bool loadEntry(mgfx::JsContext& js, const std::filesystem::path& entry) {
#ifdef _WIN32
    if (FindResourceW(nullptr, L"SKETCH", RT_RCDATA)) {
        auto source = mgfx_cli::resource(L"SKETCH");
        return js.executeScript(std::string(source.data(), source.size()), "main.js");
    }
#endif
    if (mgfx::JsContext::defaultEngineType() != mgfx::JsEngineType::JavaScriptCore)
        return js.loadModule(entry);
    std::ifstream in(entry);
    if (!in)
        throw std::runtime_error("Cannot read main.js");
    return js.executeScript(std::string(std::istreambuf_iterator<char>(in), {}), entry.string());
}
struct NoSurface : std::runtime_error {
    using std::runtime_error::runtime_error;
};
struct GPU {
    std::unique_ptr<mgfx::Context> context;
    mgfx::WindowID id;
    mgfx::ResourceManager resources;
    std::unique_ptr<mgfx::WidgetContext> widgets;
    std::unique_ptr<mgfx::JsContext> js;
    double start = 0;
    bool failed = false;
    bool closed = false;  // A window of our own was closed or dismissed.
    std::function<bool(const mgfx::Event&)> dismiss;
#if defined(_WIN32) || !defined(__APPLE__)
    int width = 0, height = 0;
#else
    NSSize size{}, backing{};
#endif
    double lastRender = 0;

    GPU(SaverView view, std::filesystem::path entry, std::string_view mode)
        : resources(entry.parent_path().string()) {
        mgfx::Config config;
#ifdef _WIN32
        RECT rect{};
        GetClientRect(view, &rect);
        config.nativeView = view;
        config.width = rect.right;
        config.height = rect.bottom;
#elif !defined(__APPLE__)
        const bool embedded = view.window != 0;
        if (embedded) {
            config.nativeView = reinterpret_cast<void*>(static_cast<uintptr_t>(view.window));
            config.width = std::max(1, view.width);
            config.height = std::max(1, view.height);
        } else {
            config.title = "MGFX Sketch";
            config.width = 960;
            config.height = 540;
            config.fullscreen = view.fullscreen;
            config.resizable = true;
            config.centered = !view.fullscreen;
        }
#else
        config.nativeView = (__bridge void*)view;
        config.width = std::max(1, int(view.bounds.size.width));
        config.height = std::max(1, int(view.bounds.size.height));
#endif
        mgfx::ContextOptions options{};
#if defined(__APPLE__) || defined(_WIN32)
        options.pluginMode = true;
#else
        options.pluginMode = embedded;  // Our own window pumps its events in runFrame().
#endif
        context = mgfx::Context::Create(options);
        if (!context || !context->adapter())
            throw NoSurface("No GPU context");
        WGPUAdapterInfo info{};
        if (wgpuAdapterGetInfo(context->adapter(), &info) != WGPUStatus_Success)
            throw NoSurface("GPU adapter unavailable");
        auto backend = info.backendType;
        wgpuAdapterInfoFreeMembers(info);
        if (backend == WGPUBackendType_Null)
            throw NoSurface("No hardware GPU adapter");
        auto* window = context->createWindow(config);
        if (!window)
            throw NoSurface("No embedded GPU surface");
        id = window->id();
#ifdef __APPLE__
        for (NSView* child in view.subviews) {
            child.frame = view.bounds;
            child.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        }
#endif
        resize(view, window);
        js = std::make_unique<mgfx::JsContext>(context.get(), window);
        js->setBasePath(entry.parent_path());
        js->setResourceManager(&resources);
        widgets = std::make_unique<mgfx::WidgetContext>(window);
        mgfx::registerWidgetBindings(*js, *widgets);
        js->setErrorCallback([this](auto& message, auto& stack) {
            failed = true;
            logError(message, stack);
        });
        window->setSkiaRenderCallback([this, window](SkCanvas* surface) {
            if (failed)
                return;
            lastRender = saverTime();
            SkAutoCanvasRestore restore(surface, true);
            float scale = window->effectiveScale();
            surface->scale(scale, scale);
            mgfx::Canvas2D canvas(surface);
            bool gpu = js->isWebGPUModeActive();
            if (!gpu)
                js->setCurrentCanvas(&canvas);
            js->processTimers();
            if (!failed)
                js->processAnimationFrame((saverTime() - start) * 1000);
            if (!gpu) {
                if (!failed)
                    widgets->drawAll(canvas);
                js->setCurrentCanvas(nullptr);
            }
        });
        window->setOverlayRenderCallback([this, window](SkCanvas* surface) {
            if (failed)
                return;
            SkAutoCanvasRestore restore(surface, true);
            float scale = window->effectiveScale();
            surface->scale(scale, scale);
            mgfx::Canvas2D overlay(surface);
            js->setOverlayCanvas(&overlay);
            js->callOverlayRender();
            js->setOverlayCanvas(nullptr);
        });
        window->setEventCallback([this](const mgfx::Event& event) {
#if !defined(_WIN32) && !defined(__APPLE__)
            // Only a Linux saver's own window delivers these. Hosts own the others.
            if (event.type == mgfx::Event::Type::WindowCloseRequested) {
                // runFrame() retires this window before returning to tick().
                closed = true;
                js.reset();
                return;
            }
            if (dismiss && dismiss(event)) {
                closed = true;
                return;
            }
#endif
            if (!failed)
                js->dispatchEvent(event);
        });
        start = saverTime();
        if (mode.starts_with("p5")) {
            if (!loadP5(entry, mode == "p5-sound"))
                failed = true;
        } else if (!loadEntry(*js, entry))
            failed = true;
    }
    bool loadP5(const std::filesystem::path& entry, bool sound) {
        auto run = [&](const char* name, std::string before, std::string after) {
            std::ifstream in(entry.parent_path() / name);
            if (!in)
                throw std::runtime_error(std::string("Missing ") + name);
            std::string code(std::istreambuf_iterator<char>(in), {});
            return js->executeScript(before + code + after, name);
        };
        auto lib = [&](const char* name) {
            return run(name, "(function(window,self){\n",
                       "\n}).call(globalThis,globalThis,globalThis);");
        };
        return run("../p5/host.js", "", "") && lib("p5.min.js") &&
               (!sound || (run("../p5/sound.js", "", "") && lib("p5.sound.js"))) &&
               run("main.js", "__installP5Resize();\n(function(window,self){\n",
                   "\n__startP5(name=>eval(name)); }).call(globalThis,globalThis,globalThis);");
    }
    void resize(SaverView view, mgfx::Window* window) {
#ifdef _WIN32
        RECT rect{};
        GetClientRect(view, &rect);
        if (width == rect.right && height == rect.bottom)
            return;
        width = rect.right;
        height = rect.bottom;
        window->setSizePixels(width, height, width, height);
#elif !defined(__APPLE__)
        // SDL tracks the size of a window it created. XScreenSaver's window is
        // external, and SDL doesn't watch it for changes.
        if (!view.window || (width == view.width && height == view.height))
            return;
        width = view.width;
        height = view.height;
        window->setSizePixels(width, height, width, height);
#else
        NSSize s = view.bounds.size, p = [view convertSizeToBacking:s];
        if (NSEqualSizes(size, s) && NSEqualSizes(backing, p))
            return;
        size = s;
        backing = p;
        window->setSizePixels(std::max(1, int(s.width)), std::max(1, int(s.height)),
                              std::max(1, int(round(p.width))), std::max(1, int(round(p.height))));
#endif
        // The host owns the event loop. Embedded runFrame() doesn't pump SDL.
        // Initial sizing precedes JS creation. Later listeners must see the
        // updated logical dimensions, including when reading canvas.width.
        if (js) {
            mgfx::Event event{};
            event.type = mgfx::Event::Type::WindowResized;
            event.windowID = window->id();
            event.window.data1 = window->width();
            event.window.data2 = window->height();
            js->dispatchEvent(event);
        }
    }
    void tick(SaverView view) {
        if (failed)
            return;
        auto* window = context->windowById(id);
        if (!window) {
            failed = true;
            return;
        }
        resize(view, window);
        if (closed)
            return;
        window->invalidate();
        // Surface acquisition can time out without invoking the render callback.
        if (!lastRender)
            lastRender = saverTime();
        context->runFrame();
        if (!closed && saverTime() - lastRender > 2.0)
            throw NoSurface("No drawable for two seconds");
    }
};
}  // namespace
