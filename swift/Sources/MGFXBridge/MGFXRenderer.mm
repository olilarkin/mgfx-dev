#import "MGFXRenderer.h"

#include <cmath>
#include <mgfx/mgfx_canvas.h>
#include <mgfx/mgfx_context.h>
#include <mgfx/mgfx_js.h>
#include <mgfx/mgfx_resources.h>
#include "../../../tools/cli/widget_input.h"

namespace {
int rounded(CGFloat value) {
    return static_cast<int>(std::round(value));
}

struct Sketch {
    // Destruction runs in reverse order. JS can still refer to the window,
    // widgets and resources while its native objects are being finalized.
    std::string error;
    std::unique_ptr<mgfx::Context> context;
    mgfx::WindowRef window;
    std::unique_ptr<mgfx::ResourceManager> resources;
    std::shared_ptr<mgfx::WidgetContext> widgets;
    js_canvas::WidgetInput widgetInput;
    std::unique_ptr<mgfx::JsContext> js;
    double time = 0;

    void load(MGFXHostView *view, NSURL *url, NSString *source) {
        if (!url.isFileURL) {
            error = "MGFX requires a local file URL.";
            return;
        }
        const std::filesystem::path path(url.fileSystemRepresentation);
        const auto base = source ? path : path.parent_path();
        mgfx::Config config;
        config.nativeView = (__bridge void *)view;
        config.width = rounded(view.bounds.size.width);
        config.height = rounded(view.bounds.size.height);
#ifdef MGFX_HAS_IMGUI
        config.enableImGui = true;
#endif
        context = mgfx::Context::Create(config);
        if (!context || !context->windowCount()) {
            error = "MGFX could not create a graphics surface.";
            return;
        }
        window = context->windows().front();
        resize(view);

        resources = std::make_unique<mgfx::ResourceManager>(base.string());
        js = std::make_unique<mgfx::JsContext>(context.get(), window);
        js->setBasePath(base);
        js->setResourceManager(resources.get());
        js->setVirtualTime(0);
        js->setErrorCallback([this](const std::string& message, const std::string& stack) {
            if (error.empty()) error = stack.empty() ? message : message + "\n" + stack;
        });

        bindWidgets();
        window->setEventCallback([this](const mgfx::Event& event) {
            widgetInput.dispatch(widgets.get(), event);
            js->dispatchEvent(event);
        });
        window->setSkiaRenderCallback([this](SkCanvas *surface) {
            if (js->isWebGPUModeActive()) {
                advance();
            } else {
                drawCanvas(surface, false);
            }
        });
        window->setOverlayRenderCallback([this](SkCanvas *surface) {
            drawCanvas(surface, true);
        });
#ifdef MGFX_HAS_IMGUI
        window->setImGuiCallback([this] { js->callImGuiRender(); });
#endif
        const bool loaded = source ? js->executeScript(source.UTF8String) : js->loadModule(path);
        if (!loaded && error.empty()) error = "Could not load the script.";
    }

    void resize(MGFXHostView *view) {
        const CGSize size = view.bounds.size;
#if TARGET_OS_OSX
        const CGSize pixels = [view convertSizeToBacking:size];
#else
        const CGFloat scale = view.traitCollection.displayScale;
        const CGSize pixels = CGSizeMake(size.width * scale, size.height * scale);
#endif
        const int w = rounded(size.width), h = rounded(size.height);
        const int pw = rounded(pixels.width), ph = rounded(pixels.height);
        if (window->width() != w || window->height() != h ||
            window->pixelWidth() != pw || window->pixelHeight() != ph) {
            window->setSizePixels(w, h, pw, ph);
        }
        // SDL creates a child view without a window of its own in embedded mode.
        MGFXHostView *child = view.subviews.firstObject;
        if (!CGRectEqualToRect(child.frame, view.bounds)) child.frame = view.bounds;
    }

    void frame(MGFXHostView *view, double milliseconds) {
        time = milliseconds;
        js->setVirtualTime(time);
        context->pollEvents();
        if (window && error.empty()) {
            resize(view);
            context->runFrame();
        }
        if (!window && error.empty()) error = "The script closed its canvas.";
    }

    void advance() {
        js->processTimers();
        js->processAnimationFrame(time);
    }

    void drawCanvas(SkCanvas *surface, bool overlay) {
        // Canvas2D captures its initial transform for JS resetTransform().
        // Establish the backing scale before constructing the script's canvas.
        mgfx::Canvas2D target(surface);
        target.save();
        target.scale(float(window->pixelWidth()) / window->width(),
                     float(window->pixelHeight()) / window->height());
        mgfx::Canvas2D canvas(surface);
        if (overlay) {
            js->setOverlayCanvas(&canvas);
            js->callOverlayRender();
            js->setOverlayCanvas(nullptr);
        } else {
            js->setCurrentCanvas(&canvas);
            advance();
            if (widgets) widgets->drawAll(canvas);
            js->setCurrentCanvas(nullptr);
        }
        target.restore();
    }

    void bindWidgets() {
#ifndef MGFX_HAS_CONTEXT_LOCAL_WIDGETS
        // v0.0.3 routes every widget to the most recently registered sketch.
        // On the main actor, reserve its one binding until the owner is gone.
        static std::weak_ptr<mgfx::WidgetContext> owner;
        if (!owner.expired()) {
            js->run(R"(
                mgfx.getWidgetByTag = () => {
                    throw Error("Multiple widget views require an MGFX build with context-local widgets.");
                };
                Object.defineProperty(mgfx, "root", { get: mgfx.getWidgetByTag });
                mgfx.rect = (x, y, w, h) => ({left: x, top: y, right: x + w, bottom: y + h});
            )");
            return;
        }
#endif
        widgets = std::make_shared<mgfx::WidgetContext>(window);
#ifndef MGFX_HAS_CONTEXT_LOCAL_WIDGETS
        owner = widgets;
#endif
        mgfx::registerWidgetBindings(*js, *widgets);
    }
};
} // namespace

@implementation MGFXRenderer {
    NSURL *_url;
    NSString *_source;
    std::unique_ptr<Sketch> _sketch;
}

- (instancetype)initWithScriptURL:(NSURL *)url {
    if ((self = [super init])) _url = url;
    return self;
}

- (instancetype)initWithJavaScript:(NSString *)source baseURL:(NSURL *)baseURL {
    if ((self = [super init])) {
        _source = [source copy];
        _url = baseURL;
    }
    return self;
}

- (NSString *)drawInView:(MGFXHostView *)view atTime:(double)milliseconds {
    try {
        if (!_sketch) {
            _sketch = std::make_unique<Sketch>();
            _sketch->load(view, _url, _source);
        }
        if (_sketch->error.empty()) _sketch->frame(view, milliseconds);
        if (_sketch->error.empty()) return nil;
        return [NSString stringWithUTF8String:_sketch->error.c_str()] ?: @"JavaScript error";
    } catch (const std::exception& e) {
        return [NSString stringWithUTF8String:e.what()] ?: @"MGFX error";
    }
}
@end
