// Mouse handling in a window embedded in a host's NSView (plug-in editors)
#include <mgfx/mgfx_context.h>
#include <mgfx/mgfx_controls_vector.h>
#include <mgfx/mgfx_widget_context.h>

#include <SDL3/SDL.h>
#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

CGPoint gWarp;
int gWarpCount = 0;
bool gAssociated = true;
NSUInteger gPressedButtons = 0;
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

// These replace the system functions in the statically linked SDL and MGFX, so
// that the test records the calls and leaves the user's pointer alone.
extern "C" CGError CGWarpMouseCursorPosition(CGPoint point) {
    gWarp = point;
    ++gWarpCount;
    return kCGErrorSuccess;
}

extern "C" CGError CGAssociateMouseAndMouseCursorPosition(boolean_t connected) {
    gAssociated = connected;
    return kCGErrorSuccess;
}

namespace {

// Drags a knob in a UI drawn at twice its design size, past the edge of the view
void testLockedDrag(mgfx::Context& context, mgfx::Window& window, NSWindow* host, NSView* parent) {
    constexpr float kScale = 2.0f;
    NSView* view = parent.subviews.firstObject;
    Method pressed = class_getClassMethod([NSEvent class], @selector(pressedMouseButtons));
    method_setImplementation(pressed, imp_implementationWithBlock(^NSUInteger(id) { return gPressedButtons; }));

    auto mouse = [&](NSEventType type) {
        return [NSEvent mouseEventWithType:type
                                  location:[parent convertPoint:NSMakePoint(70, 200 - 90) toView:nil]
                             modifierFlags:0
                                 timestamp:NSProcessInfo.processInfo.systemUptime
                              windowNumber:host.windowNumber
                                   context:nil
                               eventNumber:0
                                clickCount:1
                                  pressure:1];
    };
    // Through the application, which is where local event monitors see it
    auto move = [&](int dx, int dy) {
        CGEventRef event = CGEventCreateMouseEvent(nullptr, kCGEventLeftMouseDragged, CGPointZero, kCGMouseButtonLeft);
        CGEventSetIntegerValueField(event, kCGMouseEventDeltaX, dx);
        CGEventSetIntegerValueField(event, kCGMouseEventDeltaY, dy);
        [NSApp sendEvent:[NSEvent eventWithCGEvent:event]];
        CFRelease(event);
    };

    mgfx::WidgetContext widgets(&window);
    widgets.root()->setBounds({0, 0, 150, 100});
    auto* knob = widgets.root()->createChild<mgfx::VectorKnob>(mgfx::Rect{10, 20, 60, 70});
    std::vector<mgfx::Event> events;
    window.setEventCallback([&](const mgfx::Event& event) {
        using Type = mgfx::Event::Type;
        const auto& b = event.button;
        if (event.type == Type::MouseMotion) {
            widgets.dispatchMouseMove(event.motion.x / kScale, event.motion.y / kScale, {});
        } else if (event.type == Type::MouseButtonDown || event.type == Type::MouseButtonUp) {
            const auto button = static_cast<mgfx::MouseButton>(1u << (b.button - 1));
            if (event.type == Type::MouseButtonDown) widgets.dispatchMouseDown(b.x / kScale, b.y / kScale, button, {});
            else widgets.dispatchMouseUp(b.x / kScale, b.y / kScale, button, {});
        } else {
            return;
        }
        events.push_back(event);
    });
    auto press = [&] {
        gPressedButtons = 1;
        [view mouseDown:mouse(NSEventTypeLeftMouseDown)];
        context.pollEvents();
    };
    auto release = [&] {
        gPressedButtons = 0;
        [view mouseUp:mouse(NSEventTypeLeftMouseUp)];
        context.pollEvents();
    };
    context.pollEvents();
    const int warps = gWarpCount;

    press();
    check(knob->isEditing(), "press starts a knob drag");
    check(window.pointerLocked() && !gAssociated, "drag locks the pointer");
    check(window.cursor() == mgfx::CursorType::Hidden, "drag hides the pointer");

    events.clear();
    move(0, -100);
    move(0, -100);
    context.pollEvents();
    check(events.size() == 1 && near(events[0].motion.x, 70) && near(events[0].motion.y, -110),
          "locked motion continues beyond the view");
    check(std::abs(knob->value() - 200.0 / kScale / knob->sensitivity()) < 1e-6, "drag turns the knob");

    events.clear();
    // Unlike NSEvent's own constructor, this sets the button number
    for (const CGEventType type : {kCGEventRightMouseDown, kCGEventRightMouseUp}) {
        CGEventRef event = CGEventCreateMouseEvent(nullptr, type, CGPointZero, kCGMouseButtonRight);
        NSEvent* click = [NSEvent eventWithCGEvent:event];
        CFRelease(event);
        if (type == kCGEventRightMouseDown) [view rightMouseDown:click];
        else [view rightMouseUp:click];
    }
    context.pollEvents();
    check(events.size() == 2 && events[1].button.button == 3, "right click arrives");
    check(knob->isEditing() && window.pointerLocked(), "another button doesn't end the drag");

    events.clear();
    move(0, 20);
    release();
    check(events.size() == 3 && events[0].type == mgfx::Event::Type::MouseMotion &&
              events[1].type == mgfx::Event::Type::MouseButtonUp && near(events[1].button.y, -90) &&
              near(events[2].motion.x, 70) && near(events[2].motion.y, 90),
          "motion, release, then the real position");
    check(!window.pointerLocked() && gAssociated, "release unlocks the pointer");
    check(window.cursor() == mgfx::CursorType::Arrow, "release shows the pointer");
    check(gWarpCount == warps, "a locked pointer needs no warp");

    // The release goes to another app, then turns up late
    press();
    check(window.pointerLocked(), "lock again");
    gPressedButtons = 0;
    context.pollEvents();
    check(!knob->isEditing() && !window.pointerLocked() && gAssociated, "a missing release ends the drag");
    events.clear();
    release();
    for (const auto& event : events) {
        check(event.type != mgfx::Event::Type::MouseButtonUp, "a late release isn't repeated");
    }

    press();
    check(window.pointerLocked(), "lock before removing the knob");
    widgets.releaseCapture();
    widgets.setFocus(nullptr);
    widgets.root()->removeChild(knob);
    check(!window.pointerLocked() && gAssociated, "removing the knob unlocks the pointer");
    window.setEventCallback(nullptr);
    release();

    // Left locked for the window's destructor
    check(window.setPointerLocked(true) && !gAssociated, "lock directly");
}

} // namespace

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

        testLockedDrag(*context, *window, host, parent);
        context.reset();
        check(gAssociated, "destroying the window unlocks the pointer");
    }
    return gFailures ? 1 : 0;
}
