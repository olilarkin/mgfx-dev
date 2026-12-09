#import "MGFXRenderer.h"
#include "mgfx.h"
#include "oscilloscope.h"
#include "JavaScriptScene.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkShader.h"
#include <chrono>
#include <algorithm>
#include <optional>

@implementation MGFXRenderer {
    std::unique_ptr<mgfx::Context> _context;
    std::optional<mgfx::RuntimeShader> _shader;
    std::unique_ptr<Oscilloscope> _scope;
    std::unique_ptr<JavaScriptScene> _javascript;
    double _javascriptTime;
    bool _javascriptPaused;
    std::optional<MGFXOscilloscopeSettings> _scopeSettings;
    int _scene;
    bool _needsScopeUpdate, _scopeSuspended, _resumeAudio;
    std::chrono::steady_clock::time_point _previous;
    float _time, _frequency, _hue;
    NSString *_failure;
}
- (instancetype)initWithView:(void *)view width:(int)width height:(int)height {
    if (!(self = [super init])) return nil;
    _failure = @"";
    _scene = -1;
    mgfx::Config config;
    config.nativeView = view;
    config.width = width;
    config.height = height;
    _context = mgfx::Context::Create(config);
    if (!_context) { [self release]; return nil; }
    auto result = mgfx::RuntimeShader::MakeShader(R"(
        uniform float2 resolution;
        uniform float time;
        uniform float frequency;
        uniform float hue;
        half4 main(float2 p) {
            float2 uv = (p - resolution * .5) / min(resolution.x, resolution.y);
            float z = 0.;
            for (int i = 0; i < 5; ++i) {
                float f = float(i) + 1.;
                uv += .12 * float2(sin(uv.y * frequency + time / f), cos(uv.x * frequency - time / f));
                z += sin(uv.x * f * 2. + time * .3) * cos(uv.y * f * 2. - time * .2) / f;
            }
            float3 color = .5 + .5 * cos(z * 2. + hue * 6.28318 + float3(0., 2.1, 4.2));
            color *= .55 + .45 * (1. - smoothstep(0., 1.2, length(uv)));
            return half4(half3(color), 1.);
        }
    )");
    if (!result) {
        _failure = [[NSString stringWithUTF8String:result.error.c_str()] copy];
    } else {
        _shader.emplace(std::move(*result));
    }
    _previous = std::chrono::steady_clock::now();
    return self;
}
- (void)selectScene:(int)scene {
    if (_scene == scene) return;
    auto *window = _context->windows()[0];
    window->setSkiaRenderCallback({});
    window->setRenderCallback({});
    _scope.reset();
    _javascript.reset();
    _scopeSettings.reset();
    _scopeSuspended = false;
    _resumeAudio = false;
    _scene = scene;
    if (scene == 0) {
        _scope = std::make_unique<Oscilloscope>(*_context);
        _needsScopeUpdate = true;
        window->setRenderCallback([self](WGPURenderPassEncoder pass) { _scope->onRender(pass); });
    } else if (scene == 2) {
        _javascript = std::make_unique<JavaScriptScene>(window);
        _javascriptTime = 0;
        window->setSkiaRenderCallback([self](SkCanvas* canvas) {
            _javascript->render(canvas, _javascriptTime, _javascriptPaused);
        });
    } else {
        window->setSkiaRenderCallback([self](SkCanvas *canvas) {
            canvas->clear(SK_ColorBLACK);
            if (!_shader) return;
            auto *window = _context->windows()[0];
            mgfx::UniformData uniforms;
            uniforms.set("resolution", float(window->width()), float(window->height()));
            uniforms.set("time", _time).set("frequency", _frequency).set("hue", _hue);
            SkPaint paint;
            paint.setShader(_shader->makeShader(uniforms));
            canvas->drawPaint(paint);
        });
    }
}
- (NSString *)failure { return _failure; }
- (void)resizeWidth:(int)width height:(int)height pixelWidth:(int)pixelWidth pixelHeight:(int)pixelHeight {
    _context->windows()[0]->setSizePixels(width, height, pixelWidth, pixelHeight);
    _needsScopeUpdate = true;
    if (_javascript) _javascript->resize();
}
- (void)drawScene:(int)scene settings:(MGFXOscilloscopeSettings)settings speed:(double)speed frequency:(double)frequency hue:(double)hue paused:(BOOL)paused {
    [self selectScene:scene];
    const auto now = std::chrono::steady_clock::now();
    const float dt = float(std::min(0.1, std::chrono::duration<double>(now - _previous).count()));
    _previous = now;
    if (_scope) {
        [self setScopeSuspended:paused];
        if (settings.signalSource != 7 && _scope->audioPlayer()) {
            _scope->audioPlayer()->pause();
            _resumeAudio = false;
        }
        if (paused || settings.signalSource == 7) settings.audioOutputEnabled = false;
        if (!_scopeSettings || !(*_scopeSettings == settings)) {
            _scope->applySettings(settings);
            _scopeSettings = settings;
            _needsScopeUpdate = true;
        }
        // Offscreen phosphor/bloom preparation is submitted before the window
        // frame starts. Pausing holds the captured trace, including particles.
        if (!paused || _needsScopeUpdate) _scope->onUpdate(paused ? 0.f : dt);
        _needsScopeUpdate = false;
    } else if (_javascript) {
        _javascriptPaused = paused;
        if (!paused) _javascriptTime += double(dt) * 1000.0;
    } else {
        if (!paused) _time += dt * float(speed);
        _frequency = float(frequency);
        _hue = float(hue);
    }
    // The host dispatches native events; SDL polling disrupts native sliders.
    _context->invalidateAll();
    _context->runFrame();
}
- (void)setScopeSuspended:(BOOL)suspended {
    if (!_scope || _scopeSuspended == bool(suspended)) return;
    _scopeSuspended = suspended;
    auto *player = _scope->audioPlayer();
    if (suspended) {
        _resumeAudio = player && player->isPlaying();
        if (_resumeAudio) player->pause();
        if (_scopeSettings) {
            auto quiet = *_scopeSettings;
            quiet.audioOutputEnabled = false;
            _scope->applySettings(quiet);
        }
    } else if (_resumeAudio && player) {
        player->play();
        _resumeAudio = false;
    }
    _scopeSettings.reset();
}
- (BOOL)loadJavaScript:(NSString*)code {
    [self selectScene:2];
    _javascriptTime = 0;
    return _javascript->load(code.UTF8String);
}
- (NSString*)javaScriptError {
    return _javascript ? [NSString stringWithUTF8String:_javascript->error().c_str()] : @"";
}
- (void)armScope { if (_scope) { _scope->armTrigger(); _needsScopeUpdate = true; } }
- (BOOL)scopeArmed { return _scope && _scope->armed(); }
- (BOOL)scopeTriggered { return _scope && _scope->triggered(); }
- (BOOL)scopeHolding { return _scope && _scope->holdingTrace(); }
- (BOOL)generatorAudible { return _scope && _scope->audioOutputEnabled(); }
- (BOOL)audioPlaying { return _scope && _scope->audioPlayer() && _scope->audioPlayer()->isPlaying(); }
- (float)audioPosition { return _scope && _scope->audioPlayer() ? _scope->audioPlayer()->position() : 0.f; }
- (float)audioDuration { return _scope && _scope->audioPlayer() ? _scope->audioPlayer()->duration() : 0.f; }
- (BOOL)loadAudioPath:(NSString *)path {
    [self selectScene:0];
    _needsScopeUpdate = true;
    _scopeSettings.reset();
    return _scope->loadAudioPath(path.UTF8String);
}
- (void)audioCommand:(int)command position:(float)position {
    if (!_scope || !_scope->audioPlayer()) return;
    auto *player = _scope->audioPlayer();
    switch (command) {
        case 0: player->play(); break;
        case 1: player->pause(); _resumeAudio = false; break;
        case 2: player->stop(); _resumeAudio = false; break;
        case 3: player->seek(position); break;
    }
}
- (void)dealloc {
    // Callback captures a non-owning self (this translation unit uses MRC).
    if (_context) {
        _context->windows()[0]->setSkiaRenderCallback({});
        _context->windows()[0]->setRenderCallback({});
    }
    _scope.reset();
    _javascript.reset();
    _context.reset();
    [_failure release];
    [super dealloc];
}
@end
