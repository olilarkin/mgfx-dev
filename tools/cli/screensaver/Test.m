#import "Capture.h"

static int testSaver(Class cls, const char* screenshot) {
    @autoreleasepool {
        if (![cls isSubclassOfClass:ScreenSaverView.class])
            return 1;
        for (int preview = 1; preview >= 0; --preview) {
            ScreenSaverView* v = [[cls alloc]
                initWithFrame:preview ? NSMakeRect(0, 0, 320, 180) : NSMakeRect(0, 0, 1280, 720)
                    isPreview:preview];
            __attribute__((objc_precise_lifetime)) NSWindow* host =
                [[NSWindow alloc] initWithContentRect:v.bounds
                                            styleMask:NSWindowStyleMaskBorderless
                                              backing:NSBackingStoreBuffered
                                                defer:NO];
            [host.contentView addSubview:v];
            [v startAnimation];
            NSData* first = capture(v);
            [NSThread sleepForTimeInterval:.12];
            [v animateOneFrame];
            NSData* second = capture(v);
            if (!first || !second || [first isEqual:second])
                return 2;
            if (!preview && screenshot)
                [second writeToFile:@(screenshot) atomically:YES];
            BOOL gpu = ![v mgfxRaster];
            if (gpu && ![v mgfxObserveResize])
                return 5;
            [v setFrameSize:NSMakeSize(400, 600)];
            [v animateOneFrame];
            // GPU capture ticks again at the same size. Expect just one event.
            NSData* portrait = capture(v);
            if (gpu && ![[v mgfxResizeLog] isEqualToString:@"[[400,600,400,600]]"]) {
                NSLog(@"Unexpected GPU resize events: %@", [v mgfxResizeLog]);
                return 6;
            }
            [v stopAnimation];
            [v startAnimation];
            [NSThread sleepForTimeInterval:.12];
            [v animateOneFrame];
            NSData* restarted = capture(v);
            if (!portrait || !restarted || [portrait isEqual:restarted])
                return 3;
            if (!preview && [v mgfxRaster]) {
                // AppKit runs, but the host stops calling animateOneFrame.
                [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:1.0]];
                NSData* recovered = capture(v);
                if (!recovered || [restarted isEqual:recovered])
                    return 4;
            }
            [v stopAnimation];
            NSLog(@"PASS %@ preview=%d", cls, preview);
        }
        return 0;
    }
}

int main(int argc, char** argv) {
    @autoreleasepool {
        if (argc < 2)
            return 1;
        [NSApplication sharedApplication];
        if (argc == 4 && !strcmp(argv[1], "--switch")) {
            Class first = [NSBundle bundleWithPath:@(argv[2])].principalClass;
            int status = testSaver(first, NULL);
            if (status)
                return status;
            Class second = [NSBundle bundleWithPath:@(argv[3])].principalClass;
            if (second == first) {
                NSLog(@"Both savers resolved to %@", first);
                return 7;
            }
            return testSaver(second, NULL);
        }
        return testSaver([NSBundle bundleWithPath:@(argv[1])].principalClass,
                         argc > 2 ? argv[2] : NULL);
    }
}
