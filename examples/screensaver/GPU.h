#pragma once
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#include <mgfx/mgfx_context.h>
#include <mgfx/mgfx_js.h>
#include <mgfx/mgfx_canvas.h>
#include <mgfx/mgfx_resources.h>
#include <mgfx/mgfx_widget_context.h>
#include <include/core/SkCanvas.h>
#include <mgfx/mgfx_framecapture.h>
#include <fstream>

namespace {
bool loadEntry(mgfx::JsContext& js, const std::filesystem::path& entry) {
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
    NSSize size{}, backing{};
    double lastRender = 0;

    GPU(NSView* view, std::filesystem::path entry, NSString* mode)
        : resources(entry.parent_path().string()) {
        mgfx::Config config;
        config.nativeView = (__bridge void*)view;
        config.width = std::max(1, int(view.bounds.size.width));
        config.height = std::max(1, int(view.bounds.size.height));
#ifdef MGFX_HAS_IMGUI
        config.enableImGui = true;
#endif
        context = mgfx::Context::Create(mgfx::ContextOptions{.pluginMode = true});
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
        for (NSView* child in view.subviews) {
            child.frame = view.bounds;
            child.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        }
        resize(view, window);
        js = std::make_unique<mgfx::JsContext>(context.get(), window);
        js->setBasePath(entry.parent_path());
        js->setResourceManager(&resources);
        widgets = std::make_unique<mgfx::WidgetContext>(window);
        mgfx::registerWidgetBindings(*js, *widgets);
        js->setErrorCallback([this](auto& message, auto& stack) {
            failed = true;
            NSLog(@"MGFXSaver: %s\n%s", message.c_str(), stack.c_str());
        });
        window->setSkiaRenderCallback([this, window](SkCanvas* surface) {
            if (failed)
                return;
            lastRender = CACurrentMediaTime();
            SkAutoCanvasRestore restore(surface, true);
            float scale = window->effectiveScale();
            surface->scale(scale, scale);
            mgfx::Canvas2D canvas(surface);
            bool gpu = js->isWebGPUModeActive();
            if (!gpu)
                js->setCurrentCanvas(&canvas);
            js->processTimers();
            if (!failed)
                js->processAnimationFrame((CACurrentMediaTime() - start) * 1000);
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
#ifdef MGFX_HAS_IMGUI
        window->setImGuiCallback([this] {
            if (!failed)
                js->callImGuiRender();
        });
#endif
        window->setEventCallback([this](const mgfx::Event& event) {
            if (!failed)
                js->dispatchEvent(event);
        });
        start = CACurrentMediaTime();
        if ([mode hasPrefix:@"p5"]) {
            if (!loadP5(entry, [mode isEqualToString:@"p5-sound"]))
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
    void resize(NSView* view, mgfx::Window* window) {
        NSSize s = view.bounds.size, p = [view convertSizeToBacking:s];
        if (NSEqualSizes(size, s) && NSEqualSizes(backing, p))
            return;
        size = s;
        backing = p;
        window->setSizePixels(std::max(1, int(s.width)), std::max(1, int(s.height)),
                              std::max(1, int(round(p.width))), std::max(1, int(round(p.height))));
        // AppKit owns the event loop. Embedded runFrame() doesn't pump SDL.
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
    void tick(NSView* view) {
        if (failed)
            return;
        auto* window = context->windowById(id);
        if (!window) {
            failed = true;
            return;
        }
        resize(view, window);
        window->invalidate();
        // Surface acquisition can time out without invoking the render callback.
        if (!lastRender)
            lastRender = CACurrentMediaTime();
        context->runFrame();
        if (CACurrentMediaTime() - lastRender > 2.0)
            throw NoSurface("No drawable for two seconds");
    }
};
}  // namespace
