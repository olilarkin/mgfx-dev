#pragma once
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
