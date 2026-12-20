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
#include "Colony.h"

namespace {
struct Sketch {
    SkBitmap pixels;
    std::unique_ptr<SkCanvas> surface;
    std::unique_ptr<mgfx::Canvas2D> canvas;
    Colony colony;
    bool failed=false;
    mgfx::JsContext js{nullptr};
    double start=0,last=-1,clock=0,credit=0;

    Sketch(int w,int h,std::filesystem::path entry,bool preview):colony(w,h) {
        if (!pixels.tryAllocN32Pixels(w,h)) throw std::bad_alloc();
        pixels.eraseColor(SK_ColorBLACK);
        surface=std::make_unique<SkCanvas>(pixels);
        canvas=std::make_unique<mgfx::Canvas2D>(surface.get());
        js.setCurrentCanvas(canvas.get());
        js.setErrorCallback([this](auto& message,auto& stack){
            failed=true;
            NSLog(@"Mycelium: %s %s",message.c_str(),stack.c_str());
        });
        if(!js.executeScript(std::string("delete navigator.gpu; globalThis.myceliumPreview=")+(preview?"true;":"false;")) ||
           !loadEntry(js,entry)) failed=true;
        start=CACurrentMediaTime();
    }
    void tick() {
        double now=CACurrentMediaTime()-start;
        double dt=last<0?1./60:std::clamp(now-last,0.,.1);
        last=now;
        clock+=dt;
        credit=std::min(2.,credit+60*dt);
        if(credit<.999) return;
        colony.controls(js,clock);
        while(credit>=.999) { colony.step(); credit-=1; }
        colony.paint(pixels,clock);
    }
};
}

@interface OLMyceliumView : ScreenSaverView
@end
@implementation OLMyceliumView {
    std::unique_ptr<Sketch> _sketch;
    BOOL _failed, _fallback, _busy;
    std::unique_ptr<GPU> _gpu;
    NSView *_host;
    NSTimer *_pulse;
    double _lastHostTick;
    BOOL _active;
    std::shared_ptr<Watch> _watch;
}
- (instancetype)initWithFrame:(NSRect)frame isPreview:(BOOL)preview {
    if ((self = [super initWithFrame:frame isPreview:preview]))
        self.animationTimeInterval = 1.0 / (preview ? 30 : 60);
    return self;
}
- (void)startAnimation {
    [super startAnimation];
    if (!_watch && !self.isPreview) _watch=Watch::start();
    _active=YES;
    [self animateOneFrame];
    if (self.isPreview || _pulse) return;
    __weak OLMyceliumView *weakSelf=self;
    _pulse=[NSTimer timerWithTimeInterval:0.25 repeats:YES block:^(NSTimer *timer) {
        OLMyceliumView *view=weakSelf;
        if (!view || !view->_active) { [timer invalidate]; return; }
        // Only supply ticks if the running host has stopped delivering them.
        if (CACurrentMediaTime()-view->_lastHostTick > 0.5) {
            if (view->_watch) ++view->_watch->backups;
            [view renderIfIdle];
            timer.fireDate=[NSDate dateWithTimeIntervalSinceNow:view.animationTimeInterval];
        }
    }];
    [[NSRunLoop mainRunLoop] addTimer:_pulse forMode:NSRunLoopCommonModes];
}
- (void)stopAnimation {
    if (_watch) _watch->stage="stop";
    _active=NO;
    [_pulse invalidate];
    _pulse=nil;
    [super stopAnimation];
    _gpu.reset();
    [_host removeFromSuperview];
    _host = nil;
    _sketch.reset();
    _failed = _fallback = NO;
    _watch.reset();
}
- (void)animateOneFrame {
    if (_watch) ++_watch->callbacks;
    _lastHostTick=CACurrentMediaTime();
    [self renderIfIdle];
}
- (void)renderIfIdle {
    if (_busy || !_active) return;
    _busy = YES;
    if (_watch) _watch->stage="begin";
    @try {
        @autoreleasepool { [self renderFrame]; }
    } @finally {
        _busy = NO;
        if (_watch) {
            _watch->stage = _failed ? "failed" : _gpu ? "idle-gpu" : "idle-cpu";
            _watch->last = CACurrentMediaTime();
            ++_watch->frames;
        }
    }
}
- (void)renderFrame {
    NSSize s = self.bounds.size;
    if (_failed || s.width < 1 || s.height < 1) return;
    NSBundle *bundle = [NSBundle bundleForClass:[OLMyceliumView class]];
    NSString *mode = [bundle objectForInfoDictionaryKey:@"MGFXMode"];
    if (!_fallback && ![mode isEqualToString:@"raster"]) {
        try {
            if (!_gpu) {
                NSString *path = [bundle pathForResource:@"main" ofType:@"js" inDirectory:@"sketch"];
                if (!path) throw std::runtime_error("Missing sketch/main.js");
                _host = [[NSView alloc] initWithFrame:self.bounds];
                _host.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
                [self addSubview:_host];
                if (_watch) _watch->stage="gpu-init";
                _gpu = std::make_unique<GPU>(_host,path.fileSystemRepresentation,self.isPreview,_watch);
            }
            _gpu->tick(_host);
            if (_gpu->failed && [mode isEqual:@"auto"]) throw NoSurface("Switching to native colony");
            _failed = _gpu->failed;
            return;
        } catch (const std::exception& e) {
            NSLog(@"Mycelium: %s",e.what());
            if (_watch) _watch->stage="gpu-teardown";
            _gpu.reset();
            [_host removeFromSuperview];
            _host = nil;
            if (![mode isEqual:@"auto"]) { _failed = YES; return; }
            _fallback = YES;
        }
    }
    if (_watch) _watch->stage="cpu";
    double scale = sqrt((self.isPreview ? 72000. : 360000.) / (s.width*s.height));
    int w = std::clamp(int(round(s.width*scale/4)),2,1024)*4;
    int h = std::clamp(int(round(s.height*scale/4)),2,1024)*4;
    try {
        if (!_sketch || w != _sketch->pixels.width() || h != _sketch->pixels.height()) {
            NSString *entry = [[NSBundle bundleForClass:[OLMyceliumView class]]
                pathForResource:@"main" ofType:@"js" inDirectory:@"sketch"];
            if (!entry) throw std::runtime_error("Missing sketch/main.js");
            _sketch = std::make_unique<Sketch>(w,h,entry.fileSystemRepresentation,self.isPreview);
        }
        if (!_sketch->failed) _sketch->tick();
        _failed = _sketch->failed;
    } catch (const std::exception& e) {
        NSLog(@"Mycelium: %s", e.what());
        _failed = YES;
    }
    [self setNeedsDisplay:YES];
}
// Explicit test readback. Normal animation presents directly to Metal.
- (BOOL)mgfxRaster { return _sketch && !_failed; }
- (NSData *)mgfxSnapshot {
    if (!_gpu || _failed) return nil;
    auto *w = _gpu->context->windowById(_gpu->id);
    if (!w) return nil;
    mgfx::FrameCapture capture(w);
    capture.requestCapture();
    [self animateOneFrame];
    if (!capture.isReady() || _failed) return nil;
    auto fmt = NSBitmapFormatAlphaFirst | NSBitmapFormatThirtyTwoBitLittleEndian;
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
        pixelsWide:capture.getWidth() pixelsHigh:capture.getHeight() bitsPerSample:8 samplesPerPixel:4
        hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bitmapFormat:fmt
        bytesPerRow:capture.getBytesPerRow() bitsPerPixel:32];
    if (!rep) return nil;
    memcpy(rep.bitmapData,capture.getBufferData(),capture.getHeight()*capture.getBytesPerRow());
    capture.clearReady();
    return [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
}
- (void)drawRect:(NSRect)dirty {
    [[NSColor blackColor] setFill];
    NSRectFill(dirty);
    if (!_sketch || _failed) return;
    auto& p = _sketch->pixels;
    CGColorSpaceRef rgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    const uint32_t format = p.colorType() == kRGBA_8888_SkColorType
        ? uint32_t(kCGBitmapByteOrder32Big) | uint32_t(kCGImageAlphaPremultipliedLast)
        : uint32_t(kCGBitmapByteOrder32Little) | uint32_t(kCGImageAlphaPremultipliedFirst);
    CGContextRef bitmap = CGBitmapContextCreate(p.getPixels(), p.width(), p.height(),
        8, p.rowBytes(), rgb, format);
    CGColorSpaceRelease(rgb);
    if (!bitmap) return;
    CGImageRef image = CGBitmapContextCreateImage(bitmap);
    CGContextRelease(bitmap);
    if (image) {
        CGContextRef dest = NSGraphicsContext.currentContext.CGContext;
        CGContextSaveGState(dest);
        if (self.isFlipped) {
            CGContextTranslateCTM(dest,0,self.bounds.size.height);
            CGContextScaleCTM(dest,1,-1);
        }
        CGContextDrawImage(dest,self.bounds,image);
        CGContextRestoreGState(dest);
        CGImageRelease(image);
    }
}
@end
