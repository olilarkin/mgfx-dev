#import <ScreenSaver/ScreenSaver.h>
#import <QuartzCore/QuartzCore.h>
#include <mgfx/mgfx_js.h>
#include <mgfx/mgfx_resources.h>
#include <mgfx/mgfx_canvas.h>
#include <mgfx/mgfx_widget_context.h>
#include <include/core/SkBitmap.h>
#include <include/core/SkCanvas.h>
#include <cmath>
#include <include/core/SkPictureRecorder.h>
#include <include/core/SkPicture.h>
#include "GPU.h"
#include <algorithm>

namespace {
struct RasterSketch {
    SkBitmap pixels;
    std::unique_ptr<SkCanvas> surface;
    std::unique_ptr<mgfx::Canvas2D> canvas;
    mgfx::ResourceManager resources;
    mgfx::WidgetContext widgets{nullptr};
    bool failed = false;
    double start = 0;
    mgfx::JsContext js{nullptr};  // Destroy before the objects referenced by the bindings.

    RasterSketch(int w, int h, std::filesystem::path entry)
        : resources(entry.parent_path().string()) {
        if (!pixels.tryAllocN32Pixels(w, h))
            throw std::bad_alloc();
        pixels.eraseColor(SK_ColorBLACK);
        surface = std::make_unique<SkCanvas>(pixels);
        canvas = std::make_unique<mgfx::Canvas2D>(surface.get());
        js.setErrorCallback([this](auto& message, auto& stack) {
            failed = true;
            NSLog(@"MGFXSaver: %s\n%s", message.c_str(), stack.c_str());
        });
        js.setBasePath(entry.parent_path());
        js.setResourceManager(&resources);
        js.setCurrentCanvas(canvas.get());
        js.setVirtualTime(0);
        widgets.root()->setBounds({0, 0, float(w), float(h)});
        mgfx::registerWidgetBindings(js, widgets);
        if (!js.executeScript(R"JS({
            delete navigator.gpu;
            Object.defineProperty(window, 'devicePixelRatio', {value:1});
            canvas.getContext = type => type === '2d' ? ctx : null;
            const element = document.querySelector('canvas');
            element.width = canvas.width;
            element.height = canvas.height;
            element.getContext = canvas.getContext;
            globalThis.performance = {now: () => _performance_now(), timeOrigin: Date.now()};
        })JS") ||
            !loadEntry(js, entry))
            failed = true;
        start = CACurrentMediaTime();
    }
    // Only opt-in sketches that redraw the whole frame without pixel reads.
    // Run JS once, then replay immutable Skia commands into disjoint rows.
    void drawParallel(double ms) {
        const int w = pixels.width(), h = pixels.height();
        SkPictureRecorder recorder;
        {
            mgfx::Canvas2D frame(recorder.beginRecording(w, h));
            js.setCurrentCanvas(&frame);
            js.processAnimationFrame(ms);
            js.setCurrentCanvas(canvas.get());
        }
        auto picture = recorder.finishRecordingAsPicture();
        const int count = std::min(16, h);
        dispatch_apply(count, DISPATCH_APPLY_AUTO, ^(size_t i) {
          int top = h * i / count, bottom = h * (i + 1) / count;
          auto info = pixels.info().makeWH(w, bottom - top);
          auto tile = SkCanvas::MakeRasterDirect(info, pixels.getAddr(0, top), pixels.rowBytes());
          if (tile) {
              tile->translate(0, -top);
              picture->playback(tile.get());
          }
        });
    }
    void tick(bool independent) {
        double ms = (CACurrentMediaTime() - start) * 1000;
        js.setVirtualTime(ms);
        js.processTimers();
        if (failed)
            return;
        if (independent && pixels.width() * pixels.height() > 90000)
            drawParallel(ms);
        else
            js.processAnimationFrame(ms);
        if (failed)
            return;
        SkCanvas ui(pixels);
        mgfx::Canvas2D overlay(&ui);
        widgets.drawAll(overlay);
        js.setOverlayCanvas(&overlay);
        js.callOverlayRender();
        js.setOverlayCanvas(nullptr);
    }
};
}  // namespace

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
                _gpu = std::make_unique<GPU>(_host, path.fileSystemRepresentation, mode);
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
