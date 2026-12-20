#import <ScreenSaver/ScreenSaver.h>
#import <QuartzCore/QuartzCore.h>
#include "RasterSketch.h"
#include <cmath>

@interface MGFXSketchSaverView : ScreenSaverView
@end
@implementation MGFXSketchSaverView {
    std::unique_ptr<RasterSketch> _sketch;
    BOOL _failed, _fallback, _busy;
    std::unique_ptr<GPU> _gpu;
    NSView* _host;
    NSTimer* _pulse;
    double _lastHostTick;
    BOOL _active;
}
- (instancetype)initWithFrame:(NSRect)frame isPreview:(BOOL)preview {
    if ((self = [super initWithFrame:frame isPreview:preview]))
        self.animationTimeInterval = 1.0 / (preview ? 30 : 60);
    return self;
}
- (void)startAnimation {
    [super startAnimation];
    _active = YES;
    [self animateOneFrame];
    if (self.isPreview || _pulse)
        return;
    __weak MGFXSketchSaverView* weakSelf = self;
    _pulse = [NSTimer
        timerWithTimeInterval:0.25
                      repeats:YES
                        block:^(NSTimer* timer) {
                          MGFXSketchSaverView* view = weakSelf;
                          if (!view || !view->_active) {
                              [timer invalidate];
                              return;
                          }
                          // Only supply ticks if the running host has stopped delivering them.
                          if (CACurrentMediaTime() - view->_lastHostTick > 0.5) {
                              [view renderIfIdle];
                              timer.fireDate =
                                  [NSDate dateWithTimeIntervalSinceNow:view.animationTimeInterval];
                          }
                        }];
    [[NSRunLoop mainRunLoop] addTimer:_pulse forMode:NSRunLoopCommonModes];
}
- (void)stopAnimation {
    _active = NO;
    [_pulse invalidate];
    _pulse = nil;
    [super stopAnimation];
    _gpu.reset();
    [_host removeFromSuperview];
    _host = nil;
    _sketch.reset();
    _failed = _fallback = NO;
}
- (void)animateOneFrame {
    _lastHostTick = CACurrentMediaTime();
    [self renderIfIdle];
}
- (void)renderIfIdle {
    if (_busy || !_active)
        return;
    _busy = YES;
    @try {
        [self renderFrame];
    } @finally {
        _busy = NO;
    }
}
- (void)renderFrame {
    NSSize s = self.bounds.size;
    if (_failed || s.width < 1 || s.height < 1)
        return;
    NSBundle* bundle = [NSBundle bundleForClass:[MGFXSketchSaverView class]];
    NSString* mode = [bundle objectForInfoDictionaryKey:@"MGFXMode"];
    if (!_fallback && ![mode isEqualToString:@"raster"]) {
        try {
            if (!_gpu) {
                NSString* path = [bundle pathForResource:@"main"
                                                  ofType:@"js"
                                             inDirectory:@"sketch"];
                if (!path)
                    throw std::runtime_error("Missing sketch/main.js");
                _host = [[NSView alloc] initWithFrame:self.bounds];
                _host.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
                [self addSubview:_host];
                _gpu = std::make_unique<GPU>(_host, path.fileSystemRepresentation, mode.UTF8String);
            }
            _gpu->tick(_host);
            _failed = _gpu->failed;
            return;
        } catch (const NoSurface& e) {
            NSLog(@"MGFXSaver: %s", e.what());
            _gpu.reset();
            [_host removeFromSuperview];
            _host = nil;
            if (![mode isEqual:@"auto"]) {
                _failed = YES;
                return;
            }
            _fallback = YES;
        } catch (const std::exception& e) {
            NSLog(@"MGFXSaver: %s", e.what());
            _failed = YES;
            return;
        }
    }
    bool independent = [[bundle objectForInfoDictionaryKey:@"MGFXIndependentFrames"] boolValue];
    double scale = std::min(self.window.backingScaleFactor ?: 1.0,
                            sqrt((self.isPreview ? 360000. : 2073600.) / (s.width * s.height)));
    int w = std::max(1, int(round(s.width * scale)));
    int h = std::max(1, int(round(s.height * scale)));
    try {
        if (!_sketch || w != _sketch->pixels.width() || h != _sketch->pixels.height()) {
            NSString* entry =
                [[NSBundle bundleForClass:[MGFXSketchSaverView class]] pathForResource:@"main"
                                                                                ofType:@"js"
                                                                           inDirectory:@"sketch"];
            if (!entry)
                throw std::runtime_error("Missing sketch/main.js");
            _sketch = std::make_unique<RasterSketch>(w, h, entry.fileSystemRepresentation);
        }
        if (!_sketch->failed)
            _sketch->tick(independent);
        _failed = _sketch->failed;
    } catch (const std::exception& e) {
        NSLog(@"MGFXSaver: %s", e.what());
        _failed = YES;
    }
    [self setNeedsDisplay:YES];
}
#ifdef MGFX_SAVER_TEST
// Explicit test readback. Normal animation presents directly to Metal.
- (BOOL)mgfxRaster {
    return _sketch && !_failed;
}
- (NSData*)mgfxSnapshot {
    if (!_gpu || _failed)
        return nil;
    auto* w = _gpu->context->windowById(_gpu->id);
    if (!w)
        return nil;
    mgfx::FrameCapture capture(w);
    capture.requestCapture();
    [self animateOneFrame];
    if (!capture.isReady() || _failed)
        return nil;
    auto fmt = NSBitmapFormatAlphaFirst | NSBitmapFormatThirtyTwoBitLittleEndian;
    NSBitmapImageRep* rep =
        [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                pixelsWide:capture.getWidth()
                                                pixelsHigh:capture.getHeight()
                                             bitsPerSample:8
                                           samplesPerPixel:4
                                                  hasAlpha:YES
                                                  isPlanar:NO
                                            colorSpaceName:NSDeviceRGBColorSpace
                                              bitmapFormat:fmt
                                               bytesPerRow:capture.getBytesPerRow()
                                              bitsPerPixel:32];
    if (!rep)
        return nil;
    memcpy(rep.bitmapData, capture.getBufferData(), capture.getHeight() * capture.getBytesPerRow());
    capture.clearReady();
    return [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
}
#endif
- (void)drawRect:(NSRect)dirty {
    [[NSColor blackColor] setFill];
    NSRectFill(dirty);
    if (!_sketch || _failed)
        return;
    auto& p = _sketch->pixels;
    CGColorSpaceRef rgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    const uint32_t format =
        p.colorType() == kRGBA_8888_SkColorType
            ? uint32_t(kCGBitmapByteOrder32Big) | uint32_t(kCGImageAlphaPremultipliedLast)
            : uint32_t(kCGBitmapByteOrder32Little) | uint32_t(kCGImageAlphaPremultipliedFirst);
    CGContextRef bitmap =
        CGBitmapContextCreate(p.getPixels(), p.width(), p.height(), 8, p.rowBytes(), rgb, format);
    CGColorSpaceRelease(rgb);
    if (!bitmap)
        return;
    CGImageRef image = CGBitmapContextCreateImage(bitmap);
    CGContextRelease(bitmap);
    if (image) {
        CGContextRef dest = NSGraphicsContext.currentContext.CGContext;
        CGContextSaveGState(dest);
        if (self.isFlipped) {
            CGContextTranslateCTM(dest, 0, self.bounds.size.height);
            CGContextScaleCTM(dest, 1, -1);
        }
        CGContextDrawImage(dest, self.bounds, image);
        CGContextRestoreGState(dest);
        CGImageRelease(image);
    }
}
@end
