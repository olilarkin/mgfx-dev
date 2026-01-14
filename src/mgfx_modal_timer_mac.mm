#include "mgfx_modal_timer.h"

#import <Foundation/Foundation.h>

// Forward declare the C++ type for use in Objective-C
namespace mgfx {
    class ModalTimer;
}

// Objective-C helper class to bridge NSTimer to C++ callback
// Must be at global scope (outside C++ namespace)
@interface MGFXTimerTarget : NSObject {
    std::function<void()> _callback;
}
- (instancetype)initWithCallback:(std::function<void()>)callback;
- (void)timerFired:(NSTimer*)timer;
@end

@implementation MGFXTimerTarget

- (instancetype)initWithCallback:(std::function<void()>)callback {
    self = [super init];
    if (self) {
        _callback = std::move(callback);
    }
    return self;
}

- (void)timerFired:(NSTimer*)timer {
    (void)timer;
    if (_callback) {
        _callback();
    }
}

@end

// C++ implementation
namespace mgfx {

struct ModalTimer::Impl {
    NSTimer* timer = nil;
    MGFXTimerTarget* target = nil;
};

ModalTimer::ModalTimer() : impl_(std::make_unique<Impl>()) {}

ModalTimer::~ModalTimer() {
    stop();
}

ModalTimer::ModalTimer(ModalTimer&&) noexcept = default;
ModalTimer& ModalTimer::operator=(ModalTimer&&) noexcept = default;

void ModalTimer::start(Callback callback) {
    stop();  // Stop any existing timer

    // Create Objective-C target to receive timer callbacks
    impl_->target = [[MGFXTimerTarget alloc] initWithCallback:std::move(callback)];

    // Create timer at ~60fps (1/60 seconds interval)
    // Using timerWithTimeInterval so we can add to specific run loop mode
    impl_->timer = [NSTimer timerWithTimeInterval:1.0/60.0
                                           target:impl_->target
                                         selector:@selector(timerFired:)
                                         userInfo:nil
                                          repeats:YES];

    // Add to run loop with NSRunLoopCommonModes
    // This ensures the timer fires during modal loops (menu tracking, window dragging)
    [[NSRunLoop currentRunLoop] addTimer:impl_->timer forMode:NSRunLoopCommonModes];
}

void ModalTimer::stop() {
    if (impl_->timer) {
        [impl_->timer invalidate];  // Breaks retain cycle with target
        impl_->timer = nil;
    }
    impl_->target = nil;
}

} // namespace mgfx
