#include <mgfx/mgfx_context.h>
#include <mgfx/mgfx_framecapture.h>
#ifdef MGFX_HAS_JS
#include <mgfx/mgfx_js.h>
#include <mgfx/mgfx_postprocess_effects.h>
#include <mgfx/mgfx_window.h>
#endif

#include <SDL3/SDL.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <thread>

namespace {

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", message);
        std::exit(1);
    }
}

mgfx::Config hidden() {
    mgfx::Config config;
    config.hidden = true;
    config.width = 96;
    config.height = 96;
    return config;
}

void pushEvent(Uint32 type, mgfx::WindowID id = 0) {
    SDL_Event event{};
    event.type = type;
    event.window.windowID = id;
    check(SDL_PushEvent(&event), "push SDL event");
}

#ifdef MGFX_HAS_JS
void testScriptWindows(mgfx::Context& ctx) {
    auto* primary = ctx.createWindow(hidden());
    check(primary != nullptr, "create JS primary");
    {
        mgfx::JsContext js(&ctx, primary);
        check(js.executeScript(R"(
            if (!postprocess.addEffect('bloom', {threshold: 0.25, blurPasses: 6}))
                throw Error('failed to add bloom');
        )"), "add bloom with initial parameters");
        auto* pipeline = primary->postProcessPipeline();
        check(pipeline != nullptr, "attach post-processing pipeline");
        auto* bloom = dynamic_cast<mgfx::BloomPostEffect*>(pipeline->getEffect("bloom"));
        check(bloom && bloom->threshold == 0.25f && bloom->blurPasses == 6, "initial parameters");
        check(js.executeScript(R"(
            postprocess.setEffectParam('bloom', 'threshold', 0.5);
            postprocess.setEffectParam('bloom', 'blurPasses', 2);
        )"), "change bloom parameters");
        check(bloom->threshold == 0.5f && bloom->blurPasses == 2, "updated parameters");
        check(js.executeScript("postprocess.clearEffects()"), "clear bloom");

        const char* create = "var child = mgfx.createWindow({hidden:true,width:96,height:96});";
        check(js.executeScript(create) && ctx.windowCount() == 2, "create JS child");
        pushEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED, ctx.windows().back()->id());
        ctx.runFrame();
        check(js.executeScript("child.invalidate(); if (child.isValid) throw Error('stale');"),
              "native close invalidates script handle");
        check(ctx.windowCount() == 1, "native close removes script window");
        check(js.executeScript(create), "recreate JS child");
        js.reload();
        ctx.runFrame();
        check(ctx.windowCount() == 1 && js.context() == &ctx, "reload retires script windows");
        check(js.executeScript(create) && ctx.windowCount() == 2, "new script owns new child");
        primary->close();
        ctx.runFrame();
        check(!js.window(), "script observes expired primary");
    }
    ctx.runFrame();
    check(ctx.windowCount() == 0, "script teardown retires children");
}
#endif

void testThreadedHost() {
    mgfx::ContextOptions options;
    options.pluginMode = true;
    auto host = mgfx::Context::Create(options);
    check(host != nullptr, "create plugin context");
    auto* window = host->createWindow(hidden());
    check(window != nullptr, "create plugin window");
    const auto id = window->id();
    std::promise<void> entered;
    std::promise<void> resume;
    auto resumeSignal = resume.get_future();
    auto enteredSignal = entered.get_future();
    window->setRenderCallback([&](auto) {
        entered.set_value();
        resumeSignal.wait();
        check(window->shouldClose(), "render thread sees close request");
    });
    host->start();
    host->start();
    check(enteredSignal.wait_for(std::chrono::seconds(5)) == std::future_status::ready,
          "plugin render started");
    host->requestWindowClose(id);
    host->pollEvents();
    check(host->windowById(id) == window, "poll cannot retire active render target");
    resume.set_value();
    host->stop();
    host->flushPendingWindowDestruction();
    check(host->windowCount() == 0, "plugin close after stop");
    auto* replacement = host->createWindow(hidden());
    check(replacement != nullptr, "plugin can reopen");
    replacement->close();
    host->pollEvents();
    check(host->windowCount() == 0, "poll drains plugin closes on owner thread");
}

void testTeardown(mgfx::Context& ctx) {
    auto* a = ctx.createWindow(hidden());
    auto* b = ctx.createWindow(hidden());
    check(a && b, "create teardown pair");
    // The final copy of this resource is released by the window destructor.
    auto resource = std::shared_ptr<int>(new int(0), [&ctx, b](int* p) {
        delete p;
        b->close();
        ctx.flushPendingWindowDestruction();
        check(ctx.windowCount() == 1, "recursive flush deferred");
    });
    a->setRenderCallback([resource](auto) { (void)resource; });
    resource.reset();
    a->close();
    ctx.flushPendingWindowDestruction();
    check(ctx.windowCount() == 1 && b->shouldClose(), "close queued by destructor");
    ctx.flushPendingWindowDestruction();
    check(ctx.windowCount() == 0, "second destruction batch drained");
}

} // namespace

int main() {
    auto ctx = mgfx::Context::Create(hidden());
    check(ctx != nullptr, "create context");
    auto* first = ctx->windows().front();
    const auto firstId = first->id();
    mgfx::WindowRef observed = first;
    mgfx::FrameCapture capture(first);
    capture.requestCapture();
    ctx->runFrame();
    check(capture.isReady() && capture.getBufferData(), "capture on a live window");
    capture.clearReady();
    const auto& initialWindows = ctx->windows();
    auto* second = ctx->createWindow(hidden());
    check(initialWindows.size() == 1 && initialWindows.front() == first,
          "enumeration remains stable across window creation");
    check(second != nullptr, "create second window");
    int skipped = 0;
    int rendered = 0;
    second->setRenderCallback([&](auto) { ++skipped; });
    first->setRenderCallback([&](auto) {
        auto* added = ctx->createWindow(hidden());
        check(added != nullptr, "create during render");
        added->setRenderCallback([&](auto) { ++rendered; });
        second->close();
        ctx->destroyWindow(second);
        first->close();
        ctx->flushPendingWindowDestruction();
        check(ctx->windowById(firstId) == first, "flush deferred inside callback");
    });
    ctx->runFrame();
    check(!observed && !ctx->windowById(firstId), "closed primary expired");
    bool failed = false;
    capture.capture([&](const auto&, bool success) { failed = !success; });
    check(failed && !capture.isPending(), "expired capture fails cleanly");
    check(ctx->windowCount() == 1 && !skipped && !rendered, "render traversal membership");
    ctx->runFrame();
    check(rendered == 1, "new window rendered next frame");

    auto* survivor = ctx->windows().front();
    const auto id = survivor->id();
    int closes = 0;
    int broadcasts = 0;
    survivor->setEventCallback([&](const mgfx::Event& event) {
        if (event.type == mgfx::Event::Type::SystemThemeChanged) {
            auto* added = ctx->createWindow(hidden());
            check(added != nullptr, "create during broadcast");
            added->setEventCallback([&](const mgfx::Event& e) {
                if (e.type == mgfx::Event::Type::SystemThemeChanged) ++broadcasts;
            });
        } else if (event.type == mgfx::Event::Type::WindowCloseRequested) {
            ++closes;
            ctx->destroyWindow(survivor);
        }
    });
    pushEvent(SDL_EVENT_SYSTEM_THEME_CHANGED);
    pushEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED, id);
    pushEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED, id);
    ctx->runFrame();
    check(!broadcasts && closes == 1 && ctx->windowCount() == 1, "event traversal and close");
    ctx->requestWindowClose(id);
    auto* primary = ctx->windows().front();
    auto* other = ctx->createWindow(hidden());
    check(other != nullptr, "create standalone secondary");
    primary->setRenderCallback([&](auto) { primary->close(); });
    int frames = 0;
    int posts = 0;
    other->setRenderCallback([&](auto) { ++frames; });
    other->setPostRenderCallback([&](auto, int, int) { ++posts; });
    mgfx::RunOptions options;
    options.maxFrames = 3;
    options.screenshotFrame = 2;
    options.screenshotPath = "unexpected-secondary-capture.png";
    ctx->run(options);
    check(!std::filesystem::exists(options.screenshotPath), "capture did not switch targets");
    options.screenshotPath.clear();
    check(frames == 3 && posts == 3, "secondary survives primary in run");
    ctx->run(options);
    ctx->runFrame();
    check(posts == 7, "run preserves application post-render callback");
    const auto otherId = other->id();
    std::thread closer([&] {
        ctx->requestWindowClose(otherId);
        ctx->requestWindowClose(otherId);
    });
    closer.join();
    ctx->flushPendingWindowDestruction();
    check(ctx->windowCount() == 0, "cross-thread request");
    for (int i = 0; i < 10; ++i) {
        auto* w = ctx->createWindow(hidden());
        check(w != nullptr, "reopen");
        w->close();
        ctx->flushPendingWindowDestruction();
        check(ctx->windows().empty(), "registry emptied");
    }
    testTeardown(*ctx);
    auto* parent = ctx->createWindow(hidden());
    check(parent != nullptr, "create popup parent");
    auto popup = hidden();
    popup.popup = true;
    popup.parent = parent;
    mgfx::WindowRef child = ctx->createWindow(popup);
    check(child != nullptr, "create native popup");
    parent->close();
    check(child->shouldClose(), "closing parent closes popup");
    ctx->flushPendingWindowDestruction();
    check(!child && ctx->windowCount() == 0, "popup retired before parent");
    auto* last = ctx->createWindow(hidden());
    check(last != nullptr, "standalone final window");
    last->setRenderCallback([&](auto) { last->close(); });
    ctx->run();
    check(ctx->windowCount() == 0, "standalone exits on last close");
#ifdef MGFX_HAS_JS
    testScriptWindows(*ctx);
#endif
    testThreadedHost();
    auto* movedWindow = ctx->createWindow(hidden());
    check(movedWindow != nullptr, "create before move");
    mgfx::Context moved(std::move(*ctx));
    ctx.reset();
    movedWindow->close();
    moved.flushPendingWindowDestruction();
    check(moved.windowCount() == 0, "window follows moved context");
    return 0;
}
