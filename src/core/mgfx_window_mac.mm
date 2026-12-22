#include "mgfx_window.h"
#import <ApplicationServices/ApplicationServices.h>

#ifdef MGFX_HAS_GRAPHITE
#import <AppKit/AppKit.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CATransaction.h>
#import "mgfx_objc.h"
#include <SDL3/SDL.h>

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
