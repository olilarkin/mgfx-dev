// Mouse handling in a window embedded in a host's NSView (plug-in editors)
#include <mgfx/mgfx_context.h>

#include <SDL3/SDL.h>
#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>

#include <cmath>
#include <cstdio>

namespace {

CGPoint gWarp;
int gWarpCount = 0;
int gFailures = 0;

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", message);
        ++gFailures;
    }
}

bool near(double a, double b) {
    return std::abs(a - b) < 1.0;
}

} // namespace

// Replaces the system function in the statically linked SDL, so that the test
// records the warp and leaves the user's pointer alone.
extern "C" CGError CGWarpMouseCursorPosition(CGPoint point) {
    gWarp = point;
    ++gWarpCount;
    return kCGErrorSuccess;
}

int main() {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSWindow* host = [[NSWindow alloc] initWithContentRect:NSMakeRect(220, 180, 500, 400)
                                                     styleMask:NSWindowStyleMaskTitled
                                                       backing:NSBackingStoreBuffered
                                                         defer:NO];
        host.releasedWhenClosed = NO;
        // Off-centre, so that a mirrored or window-relative result can't match
        NSView* parent = [[NSView alloc] initWithFrame:NSMakeRect(60, 30, 300, 200)];
        [host.contentView addSubview:parent];

        mgfx::Config config;
        config.width = 300;
        config.height = 200;
        config.nativeView = (__bridge void*)parent;
        auto context = mgfx::Context::Create(config);
        if (!context || !context->isValid() || context->windowCount() == 0) {
            std::fprintf(stderr, "FAILED: create embedded window\n");
            return 1;
        }

        auto* window = context->windows()[0];
        window->warpPointer(40.0f, 25.0f);

        // 25 below the top of the view, converted to Quartz's top-left origin
        const NSPoint screen =
            [host convertPointToScreen:[parent convertPoint:NSMakePoint(40, 200 - 25) toView:nil]];
        const double expectedY = CGDisplayBounds(CGMainDisplayID()).size.height - screen.y;
        std::printf("warped to %.0f,%.0f, expected %.0f,%.0f\n", gWarp.x, gWarp.y, screen.x, expectedY);
        check(gWarpCount == 1, "warps the pointer once");
        check(near(gWarp.x, screen.x) && near(gWarp.y, expectedY), "warps to the requested point");

        float x = -1.0f;
        float y = -1.0f;
        SDL_GetMouseState(&x, &y);
        std::printf("SDL mouse state %.0f,%.0f\n", x, y);
        check(SDL_GetMouseFocus() == window->sdlWindow(), "embedded window has mouse focus");
        check(near(x, 40) && near(y, 25), "mouse state is in view coordinates");

        // The host's event loop dequeues events and sends them straight to the
        // view, so SDL's own event pump may not have seen any
        const NSPoint target = [parent convertPoint:NSMakePoint(70, 200 - 90) toView:nil];
        const NSPoint pointer = [host convertPointToScreen:target];
        Method location = class_getClassMethod([NSEvent class], @selector(mouseLocation));
        method_setImplementation(location, imp_implementationWithBlock(^NSPoint(id) { return pointer; }));
        NSEvent* drag = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDragged
                                           location:target
                                      modifierFlags:0
                                          timestamp:NSProcessInfo.processInfo.systemUptime
                                       windowNumber:host.windowNumber
                                            context:nil
                                        eventNumber:0
                                         clickCount:1
                                           pressure:1];
        [parent.subviews.firstObject mouseDragged:drag];
        SDL_GetMouseState(&x, &y);
        std::printf("after host drag %.0f,%.0f, expected 70,90\n", x, y);
        check(near(x, 70) && near(y, 90), "drag delivered by the host moves the mouse");
    }
    return gFailures ? 1 : 0;
}
