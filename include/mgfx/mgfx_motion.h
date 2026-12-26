#pragma once

/**
 * @ingroup Core
 * @file mgfx_motion.h
 * @brief The device's own motion sensors: acceleration, rotation rate, orientation
 *
 * Reads the accelerometer and gyroscope built into the computer, phone or
 * tablet (for those in a game controller, see mgfx_gamepad.h). Units, axes and
 * angles are those of the W3C Device Orientation and Motion specification.
 * Scripts get the same data as `devicemotion` and `deviceorientation` events.
 *
 * Axes: x points right, y up the screen and z out of it, for a phone or tablet
 * in its natural orientation. On a laptop they belong to the keyboard, not the
 * screen: x right, y towards the hinge, z up out of the keys.
 *
 * @code
 * mgfx::motion::acquire();                    // the sensors are off until asked for
 * if (auto m = mgfx::motion::state()) {       // e.g. once per frame
 *     float right = -m->accelerationIncludingGravity[0];  // m/s², downhill
 * }
 * mgfx::motion::release();
 * @endcode
 *
 * Platforms:
 * - macOS: MacBooks with Apple silicon that have the sensor. Apple does not
 *   document it, so a macOS update could take it away. No root access needed.
 * - iOS, Android and Windows: through SDL, if the device has the sensors.
 * - Web: the browser's devicemotion event.
 * - Linux and desktop computers: Status::Unavailable.
 */

#include "mgfx_types.h"

#include <array>
#include <cstdint>
#include <optional>

namespace mgfx {

/// Latest motion of the device (see the axes at the top of mgfx_motion.h)
struct MotionState {
    /// m/s², with the reaction to gravity: (0, 0, 9.8) lying flat and still
    std::array<float, 3> accelerationIncludingGravity{};
    /// m/s², gravity removed
    std::array<float, 3> acceleration{};
    /// Degrees per second around x, y, z (right-hand rule); 0 without a gyroscope
    std::array<float, 3> rotationRate{};
    bool hasRotationRate = false;
    /// Orientation in degrees: turned by alpha around z (0..360, from an
    /// arbitrary start), then beta around x (-180..180), then gamma around y
    /// (-90..90). Beta and gamma are 0 when the device lies flat.
    float alpha = 0.0f;
    float beta = 0.0f;
    float gamma = 0.0f;
    float intervalMs = 0.0f;  ///< Time between two readings of the hardware
    uint64_t sequence = 0;    ///< Goes up with every reading
};

/// Combines accelerometer and gyroscope readings into a MotionState: the
/// gyroscope follows quick turns, and gravity corrects its drift.
class MGFX_API MotionFilter {
public:
    /// accel in m/s² including gravity, gyro in degrees per second (null if
    /// there is none), seconds since the previous reading
    void update(const std::array<float, 3>& accel, const std::array<float, 3>* gyro, float seconds);
    void reset() { *this = MotionFilter(); }
    const MotionState& state() const { return state_; }

private:
    MotionState state_;
    std::array<double, 4> q_{1.0, 0.0, 0.0, 0.0};  // device to world: w, x, y, z
    std::array<double, 3> bias_{};                 // gyroscope offset at rest
};

namespace motion {

enum class Status : uint8_t {
    Off,          ///< nobody has asked for the sensors
    Starting,     ///< waiting for the first reading
    Running,
    Unavailable,  ///< no sensor, or it gives no readings
};

/// Turn the sensors on. Calls are counted: each needs a release().
MGFX_API void acquire();
MGFX_API void release();
MGFX_API Status status();
/// Latest reading; nullopt unless Running
MGFX_API std::optional<MotionState> state();

// ---- Virtual sensor (testing without hardware) ----

/// Take readings from sendVirtual() in place of the device's sensors
MGFX_API void attachVirtual();
MGFX_API void detachVirtual();
/// Same units as MotionFilter::update()
MGFX_API void sendVirtual(const std::array<float, 3>& accel, const std::array<float, 3>& gyro,
                          float seconds);

} // namespace motion
} // namespace mgfx
