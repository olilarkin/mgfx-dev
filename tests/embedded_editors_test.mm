// A host with two NSWindows. Both embedded views can be first responder at once.
#import <Cocoa/Cocoa.h>
#include <mgfx/mgfx_context.h>
#include <SDL3/SDL.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>

namespace {

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", message);
        std::exit(1);
    }
}

struct Editor {
    NSWindow* host;
    NSView* view;
    std::atomic<int> frames{0};
    std::atomic<int> drawnWidth{0};
    int downs = 0, ups = 0, keys = 0, releases = 0, resizes = 0;
    std::unique_ptr<mgfx::Context> context;
    mgfx::Window* window = nullptr;

    Editor() {
        host = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 240, 160)
                                          styleMask:NSWindowStyleMaskTitled
                                            backing:NSBackingStoreBuffered defer:NO];
        host.releasedWhenClosed = NO;
        open();
    }

    void open() {
        mgfx::Config config;
        config.nativeView = (__bridge void*)host.contentView;
        config.width = 240;
        config.height = 160;
        context = mgfx::Context::Create(config);
        check(context && context->windowCount() == 1, "create embedded editor");
        window = context->windows().front();
        view = host.contentView.subviews.firstObject;
        check(view && [host makeFirstResponder:view], "select editor in its host");
        window->setEventCallback([this](const mgfx::Event& e) {
            using Type = mgfx::Event::Type;
            if (e.type == Type::MouseButtonDown) ++downs;
            if (e.type == Type::MouseButtonUp) ++ups;
            if (e.type == Type::KeyDown) ++keys;
            if (e.type == Type::KeyUp) ++releases;
            if (e.type == Type::WindowResized) ++resizes;
        });
        window->setRenderCallback([](auto) {});
        window->setPostRenderCallback([this](auto, int width, int) {
            drawnWidth = width;
            ++frames;
        });
        context->start();
    }

    void close() {
        context->stop();
        context.reset();
        check(!view.superview, "close detaches only this editor");
        view = nil;
        window = nullptr;
    }

    void draw() {
        int before = frames;
        window->invalidate();
        NSDate* deadline = [NSDate dateWithTimeIntervalSinceNow:5];
        while (frames == before && deadline.timeIntervalSinceNow > 0) {
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.005]];
        }
        check(frames > before, "render worker advances");
    }

    void mouse(bool down) {
        NSEvent* event = [NSEvent mouseEventWithType:down ? NSEventTypeLeftMouseDown : NSEventTypeLeftMouseUp
                                            location:NSMakePoint(50, 60) modifierFlags:0
                                           timestamp:NSProcessInfo.processInfo.systemUptime
                                        windowNumber:host.windowNumber context:nil eventNumber:1
                                          clickCount:1 pressure:down ? 1 : 0];
        if (down) [view mouseDown:event];
        else [view mouseUp:event];
    }

    void type() {
        auto key = [&](NSEventType type) {
            return [NSEvent keyEventWithType:type location:NSZeroPoint modifierFlags:0
                                   timestamp:NSProcessInfo.processInfo.systemUptime
                                windowNumber:host.windowNumber context:nil characters:@"a"
                 charactersIgnoringModifiers:@"a" isARepeat:NO keyCode:0];
        };
        [view keyDown:key(NSEventTypeKeyDown)];
        [view keyUp:key(NSEventTypeKeyUp)];
    }
};

} // namespace

int main() {
    @autoreleasepool {
        [NSApplication sharedApplication];
        Editor a, b;
        a.draw();
        b.draw();
        auto poll = [&] {
            a.context->pollEvents();
            b.context->pollEvents();
        };
        poll();
        check(a.host.firstResponder == a.view && b.host.firstResponder == b.view,
              "each window retains a responder");
        for (int i = 1; i <= 2; ++i) {
            a.type();
            poll();
            check(a.keys == i && a.releases == i && b.keys == i - 1, "keys only to A");
            b.type();
            poll();
            check(b.keys == i && b.releases == i && a.keys == i, "keys only to B");
        }
        NSNotificationCenter* center = NSNotificationCenter.defaultCenter;
        [center postNotificationName:NSWindowDidResignKeyNotification object:b.host];
        check(!SDL_GetKeyboardFocus(), "host resignation clears focus");
        [center postNotificationName:NSWindowDidBecomeKeyNotification object:a.host];
        check(SDL_GetKeyboardFocus() == a.window->sdlWindow(), "host reactivation restores focus");

        a.mouse(true);
        poll();
        a.mouse(false);
        b.mouse(true);
        b.context->pollEvents();
        check(a.downs == 1 && a.ups == 0 && b.downs == 1, "peer cannot drain release");
        b.mouse(false);
        poll();
        check(a.ups == 1 && b.ups == 1, "both releases arrive");

        int before = b.resizes;
        b.context->stop();
        [b.view setFrameSize:NSMakeSize(260, 180)];
        b.window->setSizePixels(260, 180, 520, 360);
        b.context->start();
        poll();
        b.draw();
        check(b.resizes > before && b.drawnWidth == 520, "resize notification and new drawable");

        for (int i = 0; i < 3; ++i) {
            a.close();
            b.draw();
            b.type();
            b.context->pollEvents();
            check(b.keys == 3 + i, "survivor still interactive");
            a.open();
            a.draw();
            a.type();
            poll();
            check(a.keys == 3 + i, "reopened editor gets its own keys");
        }
        a.close();
        b.close();
    }
    return 0;
}
