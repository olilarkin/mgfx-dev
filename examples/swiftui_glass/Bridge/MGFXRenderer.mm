#import "MGFXRenderer.h"
#include <mgfx/mgfx.h>
#include "oscilloscope.h"
#include "JavaScriptScene.h"
#include "SponzaScene.h"
#include "ParticleScene.h"
#include "ParagraphScene.h"
#include "ShaderScene.h"
#include "chladni_demo.h"
#include "wgpu_synth.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkShader.h"
#include <chrono>
#include <algorithm>
#include <optional>

@implementation MGFXRenderer {
    std::unique_ptr<mgfx::Context> _context;
    std::unique_ptr<ShaderScene> _shader;
    std::unique_ptr<Oscilloscope> _scope;
    std::unique_ptr<JavaScriptScene> _javascript;
    std::unique_ptr<SponzaScene> _sponza;
    std::unique_ptr<ParticleScene> _particles;
    std::unique_ptr<ParagraphScene> _paragraph;
    std::unique_ptr<mgfx::ChladniDemo> _chladni;
    std::unique_ptr<mgfx::GPUAudioSynthDemo> _synth;
    bool _synthControlsVisible;
    double _javascriptTime;
    bool _javascriptPaused;
    std::optional<MGFXOscilloscopeSettings> _scopeSettings;
    int _scene;
    bool _needsScopeUpdate, _scopeSuspended, _resumeAudio;
    std::chrono::steady_clock::time_point _previous;
    float _time;
    NSString *_failure;
}
- (instancetype)initWithView:(void *)view width:(int)width height:(int)height {
    if (!(self = [super init])) return nil;
    _failure = [@"" copy];
    _scene = -1;
    mgfx::Config config;
    config.nativeView = view;
    config.width = width;
    config.height = height;
    _context = mgfx::Context::Create(config);
    if (!_context) { [self release]; return nil; }
    _shader = std::make_unique<ShaderScene>();
    _previous = std::chrono::steady_clock::now();
    return self;
}
- (void)selectScene:(int)scene {
    if (_scene == scene) return;
    auto *window = _context->windows()[0];
    window->setSkiaRenderCallback({});
    window->setRenderCallback({});
    window->setEventCallback({});
    _paragraph.reset();
    _chladni.reset();
    _synth.reset();
    _particles.reset();
    _sponza.reset();
    _scope.reset();
    _javascript.reset();
    _scopeSettings.reset();
    _scopeSuspended = false;
    _resumeAudio = false;
    _scene = scene;
    [_failure release];
    _failure = [@"" copy];
    if (scene == 0) {
        _scope = std::make_unique<Oscilloscope>(*_context);
        _needsScopeUpdate = true;
        window->setRenderCallback([self](WGPURenderPassEncoder pass) { _scope->onRender(pass); });
    } else if (scene == 7) {
        _synth = std::make_unique<mgfx::GPUAudioSynthDemo>(*_context, window);
        _synthControlsVisible = true;
        if (!_synth->isValid()) {
            [_failure release];
            _failure = [@"Could not initialize the string synthesizer." copy];
        }
        window->setSkiaRenderCallback([self](SkCanvas* canvas) {
            auto* target = _context->windows()[0];
            _synth->renderNative(canvas, target->pixelWidth(), target->pixelHeight(), _synthControlsVisible);
        });
    } else if (scene == 6) {
        NSString *path = [[[NSBundle mainBundle] resourcePath] stringByAppendingPathComponent:@"ParagraphFonts"];
        if (![[NSFileManager defaultManager] fileExistsAtPath:[path stringByAppendingPathComponent:@"Roboto-Regular.ttf"]]) {
            [_failure release];
            _failure = [@"The bundled paragraph fonts are missing. Rebuild the app." copy];
            return;
        }
        _paragraph = std::make_unique<ParagraphScene>(*_context, path.UTF8String);
        window->setSkiaRenderCallback([self](SkCanvas* canvas) { _paragraph->render(canvas); });
    } else if (scene == 5) {
        _chladni = std::make_unique<mgfx::ChladniDemo>(*_context, window);
        _chladni->setNativeHost(true);
        if (!_chladni->isValid()) {
            [_failure release];
            _failure = [@"Could not initialize the Chladni GPU simulation." copy];
        }
        window->setSkiaRenderCallback([self](SkCanvas* canvas) {
            auto* target = _context->windows()[0];
            _chladni->renderSkia(canvas, target->pixelWidth(), target->pixelHeight());
        });
        window->setRenderCallback([self](WGPURenderPassEncoder pass) { _chladni->renderGpu(pass); });
    } else if (scene == 4) {
        _particles = std::make_unique<ParticleScene>(*_context);
        window->setRenderCallback([self](WGPURenderPassEncoder pass) { _particles->render(pass); });
    } else if (scene == 3) {
        NSString *path = [[NSBundle mainBundle] pathForResource:@"Sponza" ofType:@"gltf" inDirectory:@"Sponza"];
        if (!path) {
            [_failure release];
            _failure = [@"The bundled Sponza scene is missing. Rebuild with MGFX_FETCH_SPONZA=ON." copy];
            return;
        }
        _sponza = std::make_unique<SponzaScene>(*_context, path.UTF8String);
        if (!_sponza->loaded()) {
            [_failure release];
            _failure = [@"Could not load the bundled Sponza scene." copy];
            _sponza.reset();
            return;
        }
        window->setRenderCallback([self](WGPURenderPassEncoder pass) { _sponza->render(pass); });
    } else if (scene == 2) {
        _javascript = std::make_unique<JavaScriptScene>(window);
        _javascriptTime = 0;
        window->setSkiaRenderCallback([self](SkCanvas* canvas) {
            _javascript->render(canvas, _javascriptTime, _javascriptPaused);
        });
    } else {
        window->setSkiaRenderCallback([self](SkCanvas *canvas) {
            auto *window = _context->windows()[0];
            _shader->render(canvas, window->width(), window->height(),
                            window->pixelWidth(), window->pixelHeight(), _time);
        });
    }
}
- (NSString *)failure { return _failure; }
- (NSString*)loadShader:(NSString*)code {
    return [NSString stringWithUTF8String:_shader->load(code.UTF8String).c_str()];
}
- (NSArray<NSDictionary<NSString*, id>*>*)shaderUniforms {
    NSMutableArray* uniforms = [NSMutableArray array];
    for (const auto& parameter : _shader->parameters()) {
        NSMutableArray* values = [NSMutableArray array];
        for (auto value : parameter.values) [values addObject:@(value)];
        [uniforms addObject:@{
            @"name": [NSString stringWithUTF8String:parameter.uniform.name.c_str()],
            @"integer": @(parameter.integer), @"automatic": @(parameter.automatic),
            @"type": @(static_cast<int>(parameter.uniform.type)),
            @"count": @(parameter.uniform.count), @"matrixDimension": @(parameter.matrixDimension),
            @"minimum": @(parameter.minimum), @"maximum": @(parameter.maximum), @"values": values
        }];
    }
    return uniforms;
}
- (void)setShaderUniform:(NSString*)name values:(NSArray<NSNumber*>*)values {
    std::vector<float> components;
    for (NSNumber* value in values) components.push_back(value.floatValue);
    _shader->setUniform(name.UTF8String, components);
}
- (void)setParagraphPage:(int)page scroll:(float)scroll {
    [self selectScene:6];
    if (_paragraph) _paragraph->settings(page, scroll);
}
- (float)paragraphScrollRange { return _paragraph ? _paragraph->scrollRange() : 0.f; }
- (void)resizeWidth:(int)width height:(int)height pixelWidth:(int)pixelWidth pixelHeight:(int)pixelHeight {
    _context->windows()[0]->setSizePixels(width, height, pixelWidth, pixelHeight);
    _needsScopeUpdate = true;
    if (_javascript) _javascript->resize();
}
- (void)drawScene:(int)scene settings:(MGFXOscilloscopeSettings)settings speed:(double)speed paused:(BOOL)paused {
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
    } else if (_synth) {
        _synth->setSuspended(paused);
        _synth->update(dt);
    } else if (_chladni) {
        _chladni->setSuspended(paused);
        _chladni->update(paused ? 0.f : dt);
    } else if (_particles) {
        _particles->update(dt, paused);
    } else if (_sponza) {
        _sponza->update(paused ? 0.f : dt);
    } else if (_javascript) {
        _javascriptPaused = paused;
        if (!paused) _javascriptTime += double(dt) * 1000.0;
    } else {
        if (!paused) _time += dt * float(speed);
    }
    // The host dispatches native events; SDL polling disrupts native sliders.
    _context->invalidateAll();
    _context->runFrame();
}
- (void)setParticleShape:(int)shape morph:(float)morph size:(float)size falloff:(float)falloff threshold:(float)threshold intensity:(float)intensity blur:(int)blur resetCamera:(BOOL)reset {
    [self selectScene:4];
    _particles->settings(shape, morph, size, falloff, threshold, intensity, blur, reset);
}
- (NSString*)applyParticleSource:(NSString*)source kind:(int)kind {
    [self selectScene:4];
    return [NSString stringWithUTF8String:_particles->apply(kind, source.UTF8String).c_str()];
}
- (void)restoreParticleShape:(int)shape { if (_particles) _particles->restoreShape(shape); }
- (void)particleLookX:(float)x y:(float)y { if (_particles) _particles->look(x, y); }
- (void)particleZoom:(float)amount { if (_particles) _particles->zoom(amount); }
- (float)sponzaTimeOfDay { return _sponza ? _sponza->timeOfDay() : 12.f; }
- (void)setSponzaSettings:(MGFXDeferredSettings)settings resetCamera:(BOOL)reset {
    [self selectScene:3];
    if (_sponza) _sponza->applySettings(settings, reset);
}
- (void)sponzaLookX:(float)x y:(float)y { if (_sponza) _sponza->look(x, y); }
- (void)sponzaZoom:(float)amount { if (_sponza) _sponza->zoom(amount); }
- (void)sponzaMove:(int)direction pressed:(BOOL)pressed { if (_sponza) _sponza->move(direction, pressed); }
- (void)clearSponzaInput { if (_sponza) _sponza->clearInput(); }
- (void)setChladniSettings:(MGFXChladniSettings)settings {
    [self selectScene:5];
    _chladni->applySettings(settings);
}
- (void)setChladniSuspended:(BOOL)suspended { if (_chladni) _chladni->setSuspended(suspended); }
- (void)setChladniControlsVisible:(BOOL)visible { if (_chladni) _chladni->setControlPanelVisible(visible); }
- (void)chladniAction:(int)action { if (_chladni) _chladni->nativeAction(action); }
- (BOOL)chladniTour { return _chladni && _chladni->tourEnabled(); }
- (BOOL)chladniDrive { return _chladni && _chladni->driveEnabled(); }
- (float)chladniFrequency { return _chladni ? _chladni->driveFrequency() : 0.f; }
- (BOOL)chladniAudioAvailable { return _chladni && _chladni->audioAvailable(); }
- (void)chladniPointer:(int)phase x:(float)x y:(float)y driver:(BOOL)driver {
    if (!_chladni) return;
    mgfx::Event event{};
    event.type = phase == 0 ? mgfx::Event::Type::MouseButtonDown :
                 phase == 1 ? mgfx::Event::Type::MouseMotion : mgfx::Event::Type::MouseButtonUp;
    if (phase == 1) { event.motion.x = x; event.motion.y = y; }
    else { event.button.x = x; event.button.y = y; event.button.button = driver ? 3 : 1; }
    _chladni->onEvent(event);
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
- (void)setSynthSettings:(MGFXSynthSettings)settings {
    [self selectScene:7];
    _synth->applySettings(settings);
}
- (void)setSynthSuspended:(BOOL)suspended { if (_synth) _synth->setSuspended(suspended); }
- (void)setSynthControlsVisible:(BOOL)visible { _synthControlsVisible = visible; }
- (void)synthPointer:(int)phase x:(float)x y:(float)y { if (_synth) _synth->nativePointer(phase, x, y); }
- (void)strumSynth { if (_synth) _synth->strum(); }
- (int)synthChord { return _synth ? _synth->settings().chord : 0; }
- (NSArray<NSString*>*)synthChords {
    NSMutableArray* names = [NSMutableArray array];
    if (_synth) for (const auto& chord : _synth->chords())
        [names addObject:[NSString stringWithUTF8String:chord.name.c_str()]];
    return names;
}
- (BOOL)synthAudioAvailable { return _synth && _synth->audioAvailable(); }
- (float)synthComputeTime { return _synth ? _synth->gpuComputeTimeMs() : 0; }
- (float)synthBufferUsage { return _synth ? _synth->audioBufferUsage() : 0; }
- (uint64_t)synthUnderruns { return _synth ? _synth->audioUnderruns() : 0; }
- (int)synthVoices { return _synth ? _synth->activeVoiceCount() : 0; }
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
        _context->windows()[0]->setEventCallback({});
    }
    _paragraph.reset();
    _chladni.reset();
    _synth.reset();
    _particles.reset();
    _sponza.reset();
    _scope.reset();
    _javascript.reset();
    _context.reset();
    [_failure release];
    [super dealloc];
}
@end
