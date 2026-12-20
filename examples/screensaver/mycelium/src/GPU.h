#pragma once
#include <mgfx/mgfx_context.h>
#include <mgfx/mgfx_framecapture.h>

#include <fstream>
#include "Watch.h"
#include <SDL3/SDL_hints.h>

namespace {
bool loadEntry(mgfx::JsContext& js,const std::filesystem::path& entry) {
    if (mgfx::JsContext::defaultEngineType()!=mgfx::JsEngineType::JavaScriptCore)
        return js.loadModule(entry);
    std::ifstream in(entry);
    if (!in) throw std::runtime_error("Cannot read main.js");
    return js.executeScript(std::string(std::istreambuf_iterator<char>(in),{}),entry.string());
}
struct NoSurface : std::runtime_error { using std::runtime_error::runtime_error; };
struct GPU {
    std::shared_ptr<Watch> watch;
    std::unique_ptr<mgfx::Context> context;
    mgfx::WindowID id;
    mgfx::ResourceManager resources;

    std::unique_ptr<mgfx::JsContext> js;
    struct Completion {
        std::weak_ptr<Watch> watch;
        std::atomic<int> pending{0};
        std::atomic<bool> error{false};
    };
    std::shared_ptr<Completion> queue=std::make_shared<Completion>();
    double start=0, lastProgress=0;
    std::string previous;
    bool submitted=false;

    void trackSubmission() {
        WGPUQueueWorkDoneCallbackInfo cb{};
        cb.mode=WGPUCallbackMode_AllowProcessEvents;
        cb.userdata1=new std::shared_ptr<Completion>(queue);
        cb.callback=[](WGPUQueueWorkDoneStatus status,WGPUStringView,void *data,void*) {
            std::unique_ptr<std::shared_ptr<Completion>> state(
                static_cast<std::shared_ptr<Completion>*>(data));
            if(status!=WGPUQueueWorkDoneStatus_Success) (*state)->error=true;
            else if (auto w=(*state)->watch.lock()) ++w->completions;
            --(*state)->pending;
        };
        ++queue->pending;
        wgpuQueueOnSubmittedWorkDone(context->queue(),cb);
    }
    bool failed = false;
    NSSize size{}, backing{};

    GPU(NSView *view, std::filesystem::path entry, bool preview, std::shared_ptr<Watch> tracker)
        : watch(std::move(tracker)), resources(entry.parent_path().string()) {
        mgfx::Config config;
        config.nativeView = (__bridge void*)view;
        config.width = std::max(1,int(view.bounds.size.width));
        config.height = std::max(1,int(view.bounds.size.height));
#ifdef MGFX_HAS_IMGUI
        config.enableImGui = false;
#endif
        queue->watch=watch;
        // The SDL video default holds a display sleep assertion in the host.
        SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER,"1");
        context = mgfx::Context::Create(mgfx::ContextOptions{.pluginMode=true});
        if (!context || !context->adapter()) throw NoSurface("No GPU context");
        WGPUAdapterInfo info{};
        if (wgpuAdapterGetInfo(context->adapter(),&info)!=WGPUStatus_Success)
            throw NoSurface("GPU adapter unavailable");
        auto backend = info.backendType;
        wgpuAdapterInfoFreeMembers(info);
        if (backend == WGPUBackendType_Null) throw NoSurface("No hardware GPU adapter");
        auto *window = context->createWindow(config);
        if (!window) throw NoSurface("No embedded GPU surface");
        id = window->id();
        for (NSView *child in view.subviews) {
            child.frame = view.bounds;
            child.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        }
        resize(view,window);
        js = std::make_unique<mgfx::JsContext>(context.get(),window);
        js->setBasePath(entry.parent_path());
        js->setResourceManager(&resources);
        js->setErrorCallback([this](auto& message, auto& stack) {
            failed = true;
            NSLog(@"Mycelium: %s\n%s", message.c_str(), stack.c_str());
        });
        // This sketch submits WebGPU directly. A Skia callback also forces
        // a synchronous Graphite submit on an embedded macOS window.
        window->setRawWgpuRenderCallback([this](WGPUTextureView,WGPUCommandEncoder) {
            if (watch) watch->stage="js-draw";
            if (failed) return;
            const double now=CACurrentMediaTime();
            const double ms=(now-start)*1000;
            js->setVirtualTime(ms);
            js->processTimers();
            std::string frame;
            if (!js->evaluateString("globalThis.myceliumGPUFailed ? 'error' : "
                "(globalThis.myceliumDraw ? String(myceliumDraw(_performance_now())) : 'waiting')",frame)
                || frame=="error") failed=true;
            // MGFX still needs to finish the WebGPU surface even without RAF callbacks.
            if (watch) watch->stage="finish-frame";
            js->processAnimationFrame(ms);
            if (watch) watch->stage="present";
            if (!failed && frame!="waiting" && frame!=previous && js->isWebGPUModeActive()) {
                previous=frame;
                lastProgress=now;
                submitted=true;
            }
        });
        start = CACurrentMediaTime();
        if (!js->executeScript(preview?"globalThis.myceliumPreview=true;":"globalThis.myceliumPreview=false;") ||
            !loadEntry(*js,entry)) failed=true;
        start=lastProgress=CACurrentMediaTime();
    }

    void resize(NSView *view,mgfx::Window *window) {
        NSSize s = view.bounds.size, p = [view convertSizeToBacking:s];
        if (NSEqualSizes(size,s) && NSEqualSizes(backing,p)) return;
        size = s;
        backing = p;
        window->setSizePixels(std::max(1,int(s.width)),std::max(1,int(s.height)),
                              std::max(1,int(round(p.width))),std::max(1,int(round(p.height))));
    }
    void tick(NSView *view) {
        if (failed) return;
        auto *window = context->windowById(id);
        if (!window) { failed = true; return; }
        if (watch) watch->stage="gpu-events";
        resize(view,window);
        wgpuInstanceProcessEvents(context->instance());
        if (queue->error) { failed=true; return; }
        // Keep at most two frames in flight. A saturated queue or repeating
        // surface timeouts should not leave a frozen frame on screen forever.
        if (queue->pending < 2) {
            submitted=false;
            window->invalidate();
            if (watch) watch->stage="acquire";
            context->runFrame();
            if (watch) watch->stage="track";
            if (submitted) trackSubmission();
        }
        if (CACurrentMediaTime()-lastProgress>2.0) {
            NSLog(@"Mycelium: no simulation progress for two seconds");
            failed=true;
        }
    }
};
}
