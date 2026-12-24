#pragma once

#include <memory>

namespace mgfx::detail {

// Holds the pointer still for as long as it exists, while the mouse keeps
// reporting movement. See Window::setPointerLocked(). UI thread only.
class PointerLock {
public:
    struct Delta {
        float x = 0.0f;
        float y = 0.0f;  // positive is down
    };

    // Returns null where locking isn't supported.
    static std::unique_ptr<PointerLock> create();

    virtual ~PointerLock() = default;
    PointerLock(const PointerLock&) = delete;
    PointerLock& operator=(const PointerLock&) = delete;

    // Movement since the last call, in SDL window units
    virtual Delta takeDelta() = 0;
    // The physical state of the button, whether or not its events reached us
    virtual bool isPrimaryButtonDown() const = 0;

protected:
    PointerLock() = default;
};

} // namespace mgfx::detail
