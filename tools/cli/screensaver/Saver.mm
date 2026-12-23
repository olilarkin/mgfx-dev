#import <ScreenSaver/ScreenSaver.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>
#include "RasterSketch.h"
#include <cmath>

// One per loaded image. Runtime-created subclasses have no bundle of their own.
static NSBundle* sketchBundle;

@interface MGFXSketchSaverBase : ScreenSaverView
@end
@implementation MGFXSketchSaverBase {
    std::unique_ptr<RasterSketch> _sketch;
    BOOL _failed, _fallback, _busy;
    std::unique_ptr<GPU> _gpu;
    NSView* _host;
    NSTimer* _pulse;
    double _lastHostTick;
    BOOL _active;
}
+ (void)load {
    // macOS keeps several savers loaded in one process. Register each CLI export
    // under its own principal class name before NSBundle looks it up by name.
    sketchBundle = [NSBundle bundleForClass:self];
    NSString* name = [sketchBundle objectForInfoDictionaryKey:@"NSPrincipalClass"];
    if ([name hasPrefix:@"MGFXSketchSaverView"]) {
        Class principal = objc_allocateClassPair(self, name.UTF8String, 0);
        if (principal)
            objc_registerClassPair(principal);
    }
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
    __weak MGFXSketchSaverBase* weakSelf = self;
    _pulse = [NSTimer
        timerWithTimeInterval:0.25
                      repeats:YES
                        block:^(NSTimer* timer) {
                          MGFXSketchSaverBase* view = weakSelf;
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
    NSBundle* bundle = sketchBundle;
    NSString* mode = [bundle objectForInfoDictionaryKey:@"MGFXMode"];
    NSString* entry = [bundle objectForInfoDictionaryKey:@"MGFXEntry"] ?: @"main.js";
    NSString* path = [[bundle.resourcePath stringByAppendingPathComponent:@"sketch"]
        stringByAppendingPathComponent:entry];
    if (!_fallback && ![mode isEqualToString:@"raster"]) {
        try {
            if (!_gpu) {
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
            _sketch = std::make_unique<RasterSketch>(w, h, path.fileSystemRepresentation);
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
- (BOOL)mgfxObserveResize {
    return _gpu && _gpu->js->executeScript(
        "globalThis.__saverResizes = [];"
        "canvas.addEventListener('resize', e => "
        "__saverResizes.push([e.width, e.height, canvas.width, canvas.height]));");
}
- (NSString*)mgfxResizeLog {
    std::string result;
    if (!_gpu || !_gpu->js->evaluateString("JSON.stringify(__saverResizes)", result))
        return nil;
    return [NSString stringWithUTF8String:result.c_str()];
}
#endif
// Explicit readback for packaging and tests. Normal animation presents directly to Metal.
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
    // Convert the padded GPU rows to the RGBA layout expected by the PNG encoder.
    auto format = capture.getFormat();
    bool bgra = format == WGPUTextureFormat_BGRA8Unorm || format == WGPUTextureFormat_BGRA8UnormSrgb;
    if (!bgra && format != WGPUTextureFormat_RGBA8Unorm && format != WGPUTextureFormat_RGBA8UnormSrgb)
        return nil;
    auto info = SkImageInfo::Make(capture.getWidth(), capture.getHeight(),
                                  bgra ? kBGRA_8888_SkColorType : kRGBA_8888_SkColorType,
                                  kPremul_SkAlphaType);
    SkPixmap pixels(info, capture.getBufferData(), capture.getBytesPerRow());
    NSBitmapImageRep* rep =
        [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                pixelsWide:capture.getWidth()
                                                pixelsHigh:capture.getHeight()
                                             bitsPerSample:8
                                           samplesPerPixel:4
                                                  hasAlpha:YES
                                                  isPlanar:NO
                                            colorSpaceName:NSDeviceRGBColorSpace
                                              bitmapFormat:0
                                               bytesPerRow:0
                                              bitsPerPixel:32];
    if (!rep || !pixels.readPixels(info.makeColorType(kRGBA_8888_SkColorType), rep.bitmapData,
                                   rep.bytesPerRow))
        return nil;
    capture.clearReady();
    return [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
}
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
