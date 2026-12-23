#import "Capture.h"
#include <unistd.h>

int main(int argc, char** argv) {
    @autoreleasepool {
        if (argc != 3)
            return 1;
        // Bound packaging time even if a sketch never returns from draw().
        alarm(30);
        [NSApplication sharedApplication];
        NSURL* url = [NSURL fileURLWithPath:@(argv[1]) isDirectory:YES];
        Class cls = [NSBundle bundleWithURL:url].principalClass;
        if (![cls isSubclassOfClass:ScreenSaverView.class])
            return 1;

        NSRect bounds = NSMakeRect(0, 0, 540, 348);
        __attribute__((objc_precise_lifetime)) NSWindow* host =
            [[NSWindow alloc] initWithContentRect:bounds
                                        styleMask:NSWindowStyleMaskBorderless
                                          backing:NSBackingStoreBuffered
                                            defer:NO];
        ScreenSaverView* view = [[cls alloc] initWithFrame:bounds isPreview:YES];
        [host.contentView addSubview:view];
        [view startAnimation];
        // Let animations draw beyond their initial frame, including static sketches.
        for (int i = 0; i < 8; ++i) {
            @autoreleasepool {
                [NSThread sleepForTimeInterval:view.animationTimeInterval];
                [view animateOneFrame];
            }
        }
        NSData* png = capture(view);
        [view stopAnimation];
        return [png writeToFile:@(argv[2]) atomically:YES] ? 0 : 1;
    }
}
