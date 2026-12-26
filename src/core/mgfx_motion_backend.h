#pragma once

#include "mgfx_motion.h"

#include <memory>

namespace mgfx::motion {

// One source of readings. It runs from construction to destruction, and
// reports through the functions below, from any thread.
class Backend {
public:
    virtual ~Backend() = default;
    // Called before the state is read, for sources that have to be polled
    virtual void poll() {}
};

void onReading(const std::array<float, 3>& accel, const std::array<float, 3>* gyro, float seconds,
               float intervalMs);
void onUnavailable();

std::unique_ptr<Backend> createBackend();

inline constexpr float kGravity = 9.80665f;

} // namespace mgfx::motion
