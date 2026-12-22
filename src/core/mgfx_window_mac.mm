#include "mgfx_window.h"
#import <ApplicationServices/ApplicationServices.h>

#import <AppKit/AppKit.h>
#import "mgfx_objc.h"
#include <SDL3/SDL.h>

extern "C" void MGFX_SetSDLKeyboardFocus(SDL_Window* window);

namespace {

// A DAW can have several NSWindows whose first responder is an embedded
// view. Switching key windows need not change either first responder, so
// SDL's responder callbacks alone cannot track the keyboard destination.
char embeddedWindowKey;
Class embeddedViewBase;

NSView* embeddedView(SDL_Window* window) {
    return (__bridge NSView*)SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_CONTENTVIEW_POINTER, nullptr);
}

void setEmbeddedFocus(NSView* view, bool focused) {
    NSValue* value = objc_getAssociatedObject(view, &embeddedWindowKey);
    auto* window = static_cast<SDL_Window*>(value.pointerValue);
    if (!window) return;
    auto* current = SDL_GetKeyboardFocus();
    if (focused && current != window) MGFX_SetSDLKeyboardFocus(window);
    if (!focused && current == window) MGFX_SetSDLKeyboardFocus(nullptr);
}

void keyWindowChanged(NSView* view, SEL, NSNotification* note) {
    if (note.object != view.window) return;
    if ([note.name isEqualToString:NSWindowDidResignKeyNotification]) {
        setEmbeddedFocus(view, false);
    } else if (view.window.firstResponder == view) {
        setEmbeddedFocus(view, true);
    }
}

void forwardInput(NSView* view, SEL selector, NSEvent* event) {
    // Some hosts forward keys directly and some reselect an already-current
    // responder on click. Sync before SDL translates the event, not at poll time.
    if (selector != @selector(mouseDown:) || view.window.firstResponder == view) {
        setEmbeddedFocus(view, true);
    }
    mgfx::objc::callSuper<void>(embeddedViewBase, view, selector, event);
}

} // namespace

namespace mgfx {

void platformAttachEmbeddedFocus(SDL_Window* window) {
    NSView* view = embeddedView(window);
    if (!view) return;
    // Subclass only SDL's own embedded view, never the parent or the host window.
    if (!embeddedViewBase) embeddedViewBase = object_getClass(view);
    if (object_getClass(view) != embeddedViewBase) return;
    static Class cls = MGFXCreateClass(embeddedViewBase, "MGFXEmbeddedView", ^(MGFXClassBuilder* c) {
        for (SEL sel : {@selector(mouseDown:), @selector(keyDown:), @selector(keyUp:),
                        @selector(flagsChanged:)}) {
            objc::addMethod(c, sel, forwardInput);
        }
        objc::addMethod(c, sel_registerName("mgfxKeyWindowChanged:"), keyWindowChanged);
    });
    if (!cls) return;
    object_setClass(view, cls);
    objc_setAssociatedObject(view, &embeddedWindowKey, [NSValue valueWithPointer:window],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    for (NSString* name in @[NSWindowDidBecomeKeyNotification, NSWindowDidResignKeyNotification]) {
        // The parent view can be attached to a host window after the editor opens.
        [[NSNotificationCenter defaultCenter] addObserver:view
            selector:sel_registerName("mgfxKeyWindowChanged:") name:name object:nil];
    }
}

void platformDetachEmbeddedFocus(SDL_Window* window) {
    NSView* view = embeddedView(window);
    if (!view || !objc_getAssociatedObject(view, &embeddedWindowKey)) return;
    for (NSString* name in @[NSWindowDidBecomeKeyNotification, NSWindowDidResignKeyNotification]) {
        [[NSNotificationCenter defaultCenter] removeObserver:view name:name object:nil];
    }
    objc_setAssociatedObject(view, &embeddedWindowKey, nil, OBJC_ASSOCIATION_ASSIGN);
}

} // namespace mgfx

#ifdef MGFX_HAS_GRAPHITE
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CATransaction.h>

// AppKit captures the resized view before SDL reports the new pixel size.
// Changing the Metal layer's gravity alone can still leave a cropped drawable
// in that snapshot. Let a plain, autoresizing layer scale the last frame while
// presentation is paused. No readback or additional drawable is needed.
static void transitionChanged(CALayer* self, SEL, NSNotification* note) {
    NSWindow* window = note.object;
    CALayer* layer = window.contentView.layer;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    [self removeFromSuperlayer];
    self.contents = nil;
    if ([note.name isEqualToString:NSWindowWillEnterFullScreenNotification] ||
        [note.name isEqualToString:NSWindowWillExitFullScreenNotification]) {
        if ([layer isKindOfClass:[CAMetalLayer class]] && layer.contents) {
            self.frame = layer.bounds;
            self.autoresizingMask = kCALayerWidthSizable | kCALayerHeightSizable;
            self.contents = layer.contents;
            [layer insertSublayer:self atIndex:0]; // Keep native subviews above the preview.
        }
    }
    [CATransaction commit];
}

static Class previewClass() {
    static Class cls = MGFXCreateClass([CALayer class], "MGFXFullscreenPreview", ^(MGFXClassBuilder* c) {
        mgfx::objc::addMethod(c, sel_registerName("transitionChanged:"), transitionChanged);
    });
    return cls;
}

namespace mgfx {
void platformPrepareFullscreenTransitions(SDL_Window* window) {
    if (![NSThread isMainThread]) return;
    NSWindow* native = (__bridge NSWindow*)SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
    if (!native) return; // Embedded views belong to the host.

    // Scope the preview and its notification registrations to this window.
    CALayer* preview = [previewClass() layer];
    if (!preview) return;
    static char previewKey;
    objc_setAssociatedObject(native, &previewKey, preview, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    for (NSString* name in @[NSWindowWillEnterFullScreenNotification, NSWindowWillExitFullScreenNotification,
                             NSWindowDidEnterFullScreenNotification, NSWindowDidExitFullScreenNotification,
                             @"NSWindowDidFailToEnterFullScreenNotification",
                             @"NSWindowDidFailToExitFullScreenNotification"]) {
        [[NSNotificationCenter defaultCenter] addObserver:preview selector:sel_registerName("transitionChanged:")
                                                    name:name object:native];
    }
}
} // namespace mgfx
#endif

namespace mgfx {

void platformHideCursor() {
    CGDisplayHideCursor(kCGDirectMainDisplay);
}

void platformShowCursor() {
    CGDisplayShowCursor(kCGDirectMainDisplay);
}

} // namespace mgfx
