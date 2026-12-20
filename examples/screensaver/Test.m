#import <ScreenSaver/ScreenSaver.h>
@interface ScreenSaverView (Snapshot)
- (NSData*)mgfxSnapshot;
- (BOOL)mgfxRaster;
- (BOOL)mgfxObserveResize;
- (NSString*)mgfxResizeLog;
@end
static NSData* capture(ScreenSaverView* v) {
    if (![v mgfxRaster])
        return [v mgfxSnapshot];
    NSRect r = v.bounds;
    NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                                    pixelsWide:r.size.width
                                                                    pixelsHigh:r.size.height
                                                                 bitsPerSample:8
                                                               samplesPerPixel:4
                                                                      hasAlpha:YES
                                                                      isPlanar:NO
                                                                colorSpaceName:NSDeviceRGBColorSpace
                                                                   bytesPerRow:0
                                                                  bitsPerPixel:32];
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [v drawRect:r];
    [NSGraphicsContext restoreGraphicsState];
    return [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
}
int main(int argc, char** argv) {
    @autoreleasepool {
        if (argc < 2)
            return 1;
        [NSApplication sharedApplication];
        NSBundle* bundle = [NSBundle bundleWithPath:@(argv[1])];
        Class cls = bundle.principalClass;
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
            if (!preview && argc > 2)
                [second writeToFile:@(argv[2]) atomically:YES];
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
            NSLog(@"PASS preview=%d", preview);
        }
    }
}
