#include "mgfx_pointer_lock.h"

#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>

#include <utility>

namespace mgfx::detail {
namespace {

// Detaches the pointer from the mouse. SDL's relative mode does this too, but
// it needs keyboard focus, which an embedded view may not have, and it moves
// the pointer to the middle of the window.
class MacPointerLock final : public PointerLock {
public:
    MacPointerLock() {
        constexpr NSEventMask mask = NSEventMaskMouseMoved | NSEventMaskLeftMouseDragged |
                                     NSEventMaskRightMouseDragged | NSEventMaskOtherMouseDragged;
        monitor_ = [NSEvent addLocalMonitorForEventsMatchingMask:mask handler:^NSEvent*(NSEvent* event) {
            delta_.x += static_cast<float>(event.deltaX);
            delta_.y += static_cast<float>(event.deltaY);
            return event;
        }];
        CGAssociateMouseAndMouseCursorPosition(false);
    }

    ~MacPointerLock() override {
        CGAssociateMouseAndMouseCursorPosition(true);
        if (monitor_) [NSEvent removeMonitor:monitor_];
    }

    Delta takeDelta() override { return std::exchange(delta_, {}); }
    bool isPrimaryButtonDown() const override { return (NSEvent.pressedMouseButtons & 1) != 0; }

private:
    id monitor_ = nil;
    Delta delta_;
};

} // namespace

std::unique_ptr<PointerLock> PointerLock::create() {
    if (!NSThread.isMainThread) return nullptr;
    return std::make_unique<MacPointerLock>();
}

} // namespace mgfx::detail
