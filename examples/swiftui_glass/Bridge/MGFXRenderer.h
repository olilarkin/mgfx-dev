#import <Foundation/Foundation.h>
#import "MGFXCodeEditor.h"
#include "oscilloscope_settings.h"

NS_ASSUME_NONNULL_BEGIN
// Main-thread-only. SwiftUI owns parameters and the host view's lifetime.
@interface MGFXRenderer : NSObject
- (nullable instancetype)initWithView:(void *)view width:(int)width height:(int)height;
@property(nonatomic, readonly) NSString *failure;
@property(nonatomic, readonly) NSString *javaScriptError;
- (BOOL)loadJavaScript:(NSString*)code;
@property(nonatomic, readonly) BOOL scopeArmed;
@property(nonatomic, readonly) BOOL scopeTriggered;
@property(nonatomic, readonly) BOOL scopeHolding;
@property(nonatomic, readonly) BOOL generatorAudible;
@property(nonatomic, readonly) BOOL audioPlaying;
@property(nonatomic, readonly) float audioPosition;
@property(nonatomic, readonly) float audioDuration;
- (void)resizeWidth:(int)width height:(int)height pixelWidth:(int)pixelWidth pixelHeight:(int)pixelHeight;
- (void)drawScene:(int)scene settings:(MGFXOscilloscopeSettings)settings speed:(double)speed frequency:(double)frequency hue:(double)hue paused:(BOOL)paused;
- (void)setScopeSuspended:(BOOL)suspended;
- (void)armScope;
- (BOOL)loadAudioPath:(NSString *)path;
- (void)audioCommand:(int)command position:(float)position;
@end
NS_ASSUME_NONNULL_END
