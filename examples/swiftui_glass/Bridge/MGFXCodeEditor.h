#import <Foundation/Foundation.h>
NS_ASSUME_NONNULL_BEGIN
// Reuses mgfx::WebView and its mgfx.send bridge. Called on the main thread.
@interface MGFXCodeEditor : NSObject
@property(nonatomic, copy, nullable) void (^messageHandler)(NSString*);
- (nullable instancetype)initWithView:(void*)view root:(NSString*)root width:(float)width height:(float)height;
- (void)resizeWidth:(float)width height:(float)height;
- (void)setSource:(NSString*)source path:(NSString*)path;
- (void)setAutoApply:(BOOL)enabled;
- (void)setRuntimeError:(NSString*)error appliedSource:(NSString*)source;
@end
NS_ASSUME_NONNULL_END
