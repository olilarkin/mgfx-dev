#import <Foundation/Foundation.h>
#import "MGFXCodeEditor.h"
#include "oscilloscope_settings.h"
#include "deferred_settings.h"
#include "chladni_settings.h"
#include "synth_settings.h"

NS_ASSUME_NONNULL_BEGIN
// Main-thread-only. SwiftUI owns parameters and the host view's lifetime.
@interface MGFXRenderer : NSObject
- (nullable instancetype)initWithView:(void *)view width:(int)width height:(int)height;
@property(nonatomic, readonly) NSString *failure;
@property(nonatomic, readonly) NSString *javaScriptError;
- (BOOL)loadJavaScript:(NSString*)code;
// Empty diagnostic means the new shader replaced the previous one.
- (NSString*)loadShader:(NSString*)code;
@property(nonatomic, readonly) NSArray<NSDictionary<NSString*, id>*>* shaderUniforms;
- (void)setShaderUniform:(NSString*)name values:(NSArray<NSNumber*>*)values;
- (void)setParagraphPage:(int)page scroll:(float)scroll;
@property(nonatomic, readonly) float paragraphScrollRange;
@property(nonatomic, readonly) BOOL scopeArmed;
@property(nonatomic, readonly) BOOL scopeTriggered;
@property(nonatomic, readonly) BOOL scopeHolding;
@property(nonatomic, readonly) BOOL generatorAudible;
@property(nonatomic, readonly) BOOL audioPlaying;
@property(nonatomic, readonly) float audioPosition;
@property(nonatomic, readonly) float audioDuration;
- (void)resizeWidth:(int)width height:(int)height pixelWidth:(int)pixelWidth pixelHeight:(int)pixelHeight;
- (void)drawScene:(int)scene settings:(MGFXOscilloscopeSettings)settings speed:(double)speed paused:(BOOL)paused;
- (void)setParticleShape:(int)shape morph:(float)morph size:(float)size falloff:(float)falloff threshold:(float)threshold intensity:(float)intensity blur:(int)blur resetCamera:(BOOL)reset;
- (NSString*)applyParticleSource:(NSString*)source kind:(int)kind;
- (void)restoreParticleShape:(int)shape;
- (void)particleLookX:(float)x y:(float)y;
- (void)particleZoom:(float)amount;
@property(nonatomic, readonly) float sponzaTimeOfDay;
- (void)setSponzaSettings:(MGFXDeferredSettings)settings resetCamera:(BOOL)reset;
- (void)sponzaLookX:(float)x y:(float)y;
- (void)sponzaZoom:(float)amount;
// 0/1 forward/back, 2/3 left/right, 4/5 up/down.
- (void)sponzaMove:(int)direction pressed:(BOOL)pressed;
- (void)clearSponzaInput;
- (void)setChladniSettings:(MGFXChladniSettings)settings;
- (void)setChladniControlsVisible:(BOOL)visible;
- (void)setChladniSuspended:(BOOL)suspended;
- (void)chladniAction:(int)action;
- (void)chladniPointer:(int)phase x:(float)x y:(float)y driver:(BOOL)driver;
@property(nonatomic, readonly) BOOL chladniTour;
@property(nonatomic, readonly) BOOL chladniDrive;
@property(nonatomic, readonly) float chladniFrequency;
@property(nonatomic, readonly) BOOL chladniAudioAvailable;
- (void)setScopeSuspended:(BOOL)suspended;
- (void)setSynthSettings:(MGFXSynthSettings)settings;
- (void)setSynthSuspended:(BOOL)suspended;
- (void)setSynthControlsVisible:(BOOL)visible;
- (void)synthPointer:(int)phase x:(float)x y:(float)y;
- (void)strumSynth;
@property(nonatomic, readonly) int synthChord;
@property(nonatomic, readonly) NSArray<NSString*>* synthChords;
@property(nonatomic, readonly) BOOL synthAudioAvailable;
@property(nonatomic, readonly) float synthComputeTime;
@property(nonatomic, readonly) float synthBufferUsage;
@property(nonatomic, readonly) uint64_t synthUnderruns;
@property(nonatomic, readonly) int synthVoices;
- (void)armScope;
- (BOOL)loadAudioPath:(NSString *)path;
- (void)audioCommand:(int)command position:(float)position;
@end
NS_ASSUME_NONNULL_END
