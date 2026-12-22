#include "mgfx_modal_timer.h"

#import <Foundation/Foundation.h>

namespace mgfx {

struct ModalTimer::Impl {
    NSTimer* timer = nil;
};

ModalTimer::ModalTimer() : impl_(std::make_unique<Impl>()) {}

ModalTimer::~ModalTimer() {
    stop();
}

ModalTimer::ModalTimer(ModalTimer&&) noexcept = default;
ModalTimer& ModalTimer::operator=(ModalTimer&&) noexcept = default;

void ModalTimer::start(Callback callback) {
    stop();  // Stop any existing timer

    impl_->timer = [NSTimer timerWithTimeInterval:1.0/60.0 repeats:YES block:^(NSTimer*) {
        if (callback) callback();
    }];

    // Add to run loop with NSRunLoopCommonModes
    // This ensures the timer fires during modal loops (menu tracking, window dragging)
    [[NSRunLoop currentRunLoop] addTimer:impl_->timer forMode:NSRunLoopCommonModes];
}

void ModalTimer::stop() {
    if (impl_->timer) {
        [impl_->timer invalidate];
        impl_->timer = nil;
    }
}

} // namespace mgfx
