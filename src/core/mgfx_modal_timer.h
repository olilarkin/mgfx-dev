#pragma once

#include <functional>
#include <memory>

namespace mgfx {

/**
 * Timer that fires during macOS modal loops (menu tracking, window dragging).
 *
 * On macOS, uses NSTimer with NSRunLoopCommonModes to continue rendering
 * while the system is in a modal event loop (e.g., when menus are open).
 *
 * On other platforms, this is a no-op.
 */
class ModalTimer {
public:
    using Callback = std::function<void()>;

    ModalTimer();
    ~ModalTimer();

    // Non-copyable
    ModalTimer(const ModalTimer&) = delete;
    ModalTimer& operator=(const ModalTimer&) = delete;

    // Movable
    ModalTimer(ModalTimer&&) noexcept;
    ModalTimer& operator=(ModalTimer&&) noexcept;

    /**
     * Start the timer with the given callback.
     * The callback will be invoked at ~60fps on the main thread.
     */
    void start(Callback callback);

    /**
     * Stop the timer and release resources.
     */
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
