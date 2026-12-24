#import <Foundation/Foundation.h>
#import <TargetConditionals.h>

#if TARGET_OS_OSX
#import <AppKit/AppKit.h>
typedef NSView MGFXHostView;
#else
#import <UIKit/UIKit.h>
typedef UIView MGFXHostView;
#endif

NS_ASSUME_NONNULL_BEGIN

/// One embedded MGFX context per script. Call on the main thread.
NS_SWIFT_UI_ACTOR
@interface MGFXRenderer : NSObject
- (instancetype)init NS_UNAVAILABLE;
- (instancetype)initWithScriptURL:(NSURL *)url;
- (instancetype)initWithJavaScript:(NSString *)source baseURL:(NSURL *)baseURL;
- (nullable NSString *)drawInView:(MGFXHostView *)view atTime:(double)milliseconds;
@end

NS_ASSUME_NONNULL_END
