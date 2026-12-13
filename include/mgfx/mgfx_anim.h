#pragma once

// MGFX Animation System
//
// Provides easing functions and animation utilities for widgets.
//
// Usage:
//   widget->startAnimation(
//       anim::Tween()
//           .from(0.0).to(1.0)
//           .duration(300)
//           .easing(anim::easeOutQuad)
//           .onUpdate([widget](double v) { widget->setOpacity(v); })
//           .build(),
//       300
//   );

#include "mgfx_widget.h"

#include <cmath>
#include <functional>
#include <numbers>

namespace mgfx {
namespace anim {

// ─────────────────────────────────────────────────────────────────────────────
// Easing Functions
// ─────────────────────────────────────────────────────────────────────────────

/// Easing function type - takes time [0,1], returns progress [0,1]
using EasingFunc = std::function<double(double t)>;

/// Linear interpolation (no easing)
inline double linear(double t) { return t; }

// Quadratic
inline double easeInQuad(double t) { return t * t; }
inline double easeOutQuad(double t) { return t * (2.0 - t); }
inline double easeInOutQuad(double t) {
    return t < 0.5 ? 2.0 * t * t : -1.0 + (4.0 - 2.0 * t) * t;
}

// Cubic
inline double easeInCubic(double t) { return t * t * t; }
inline double easeOutCubic(double t) {
    double t1 = t - 1.0;
    return t1 * t1 * t1 + 1.0;
}
inline double easeInOutCubic(double t) {
    return t < 0.5 ? 4.0 * t * t * t : (t - 1.0) * (2.0 * t - 2.0) * (2.0 * t - 2.0) + 1.0;
}

// Quartic
inline double easeInQuart(double t) { return t * t * t * t; }
inline double easeOutQuart(double t) {
    double t1 = t - 1.0;
    return 1.0 - t1 * t1 * t1 * t1;
}
inline double easeInOutQuart(double t) {
    double t1 = t - 1.0;
    return t < 0.5 ? 8.0 * t * t * t * t : 1.0 - 8.0 * t1 * t1 * t1 * t1;
}

// Quintic
inline double easeInQuint(double t) { return t * t * t * t * t; }
inline double easeOutQuint(double t) {
    double t1 = t - 1.0;
    return 1.0 + t1 * t1 * t1 * t1 * t1;
}
inline double easeInOutQuint(double t) {
    double t1 = t - 1.0;
    return t < 0.5 ? 16.0 * t * t * t * t * t : 1.0 + 16.0 * t1 * t1 * t1 * t1 * t1;
}

// Sine
inline double easeInSine(double t) {
    return 1.0 - std::cos(t * std::numbers::pi * 0.5);
}
inline double easeOutSine(double t) {
    return std::sin(t * std::numbers::pi * 0.5);
}
inline double easeInOutSine(double t) {
    return 0.5 * (1.0 - std::cos(std::numbers::pi * t));
}

// Exponential
inline double easeInExpo(double t) {
    return t == 0.0 ? 0.0 : std::pow(2.0, 10.0 * (t - 1.0));
}
inline double easeOutExpo(double t) {
    return t == 1.0 ? 1.0 : 1.0 - std::pow(2.0, -10.0 * t);
}
inline double easeInOutExpo(double t) {
    if (t == 0.0) return 0.0;
    if (t == 1.0) return 1.0;
    if (t < 0.5) return 0.5 * std::pow(2.0, 20.0 * t - 10.0);
    return 1.0 - 0.5 * std::pow(2.0, -20.0 * t + 10.0);
}

// Circular
inline double easeInCirc(double t) {
    return 1.0 - std::sqrt(1.0 - t * t);
}
inline double easeOutCirc(double t) {
    double t1 = t - 1.0;
    return std::sqrt(1.0 - t1 * t1);
}
inline double easeInOutCirc(double t) {
    if (t < 0.5) {
        return 0.5 * (1.0 - std::sqrt(1.0 - 4.0 * t * t));
    }
    double t1 = 2.0 * t - 2.0;
    return 0.5 * (std::sqrt(1.0 - t1 * t1) + 1.0);
}

// Back (overshoots)
inline double easeInBack(double t) {
    constexpr double s = 1.70158;
    return t * t * ((s + 1.0) * t - s);
}
inline double easeOutBack(double t) {
    constexpr double s = 1.70158;
    double t1 = t - 1.0;
    return t1 * t1 * ((s + 1.0) * t1 + s) + 1.0;
}
inline double easeInOutBack(double t) {
    constexpr double s = 1.70158 * 1.525;
    if (t < 0.5) {
        return 0.5 * (4.0 * t * t * ((s + 1.0) * 2.0 * t - s));
    }
    double t1 = 2.0 * t - 2.0;
    return 0.5 * (t1 * t1 * ((s + 1.0) * t1 + s) + 2.0);
}

// Elastic
inline double easeInElastic(double t) {
    if (t == 0.0 || t == 1.0) return t;
    return -std::pow(2.0, 10.0 * t - 10.0) *
           std::sin((t * 10.0 - 10.75) * (2.0 * std::numbers::pi / 3.0));
}
inline double easeOutElastic(double t) {
    if (t == 0.0 || t == 1.0) return t;
    return std::pow(2.0, -10.0 * t) *
           std::sin((t * 10.0 - 0.75) * (2.0 * std::numbers::pi / 3.0)) + 1.0;
}
inline double easeInOutElastic(double t) {
    if (t == 0.0 || t == 1.0) return t;
    if (t < 0.5) {
        return -0.5 * std::pow(2.0, 20.0 * t - 10.0) *
               std::sin((20.0 * t - 11.125) * (2.0 * std::numbers::pi / 4.5));
    }
    return 0.5 * std::pow(2.0, -20.0 * t + 10.0) *
           std::sin((20.0 * t - 11.125) * (2.0 * std::numbers::pi / 4.5)) + 1.0;
}

// Bounce
inline double easeOutBounce(double t) {
    constexpr double n1 = 7.5625;
    constexpr double d1 = 2.75;

    if (t < 1.0 / d1) {
        return n1 * t * t;
    } else if (t < 2.0 / d1) {
        double t1 = t - 1.5 / d1;
        return n1 * t1 * t1 + 0.75;
    } else if (t < 2.5 / d1) {
        double t1 = t - 2.25 / d1;
        return n1 * t1 * t1 + 0.9375;
    } else {
        double t1 = t - 2.625 / d1;
        return n1 * t1 * t1 + 0.984375;
    }
}
inline double easeInBounce(double t) {
    return 1.0 - easeOutBounce(1.0 - t);
}
inline double easeInOutBounce(double t) {
    return t < 0.5
        ? 0.5 * (1.0 - easeOutBounce(1.0 - 2.0 * t))
        : 0.5 * (1.0 + easeOutBounce(2.0 * t - 1.0));
}

// ─────────────────────────────────────────────────────────────────────────────
// Tween Builder
// ─────────────────────────────────────────────────────────────────────────────

/// Fluent builder for creating animations.
class Tween {
public:
    /// Set the starting value.
    Tween& from(double start) {
        mStart = start;
        return *this;
    }

    /// Set the ending value.
    Tween& to(double end) {
        mEnd = end;
        return *this;
    }

    /// Set duration in milliseconds.
    Tween& duration(double ms) {
        mDuration = ms;
        return *this;
    }

    /// Set the easing function (default: linear).
    Tween& easing(EasingFunc func) {
        mEasing = std::move(func);
        return *this;
    }

    /// Set callback for each update (receives interpolated value).
    Tween& onUpdate(std::function<void(double)> callback) {
        mOnUpdate = std::move(callback);
        return *this;
    }

    /// Set callback for when animation completes.
    Tween& onComplete(std::function<void()> callback) {
        mOnComplete = std::move(callback);
        return *this;
    }

    /// Build the animation function for use with Widget::startAnimation().
    Widget::AnimationFunc build() {
        double start = mStart;
        double end = mEnd;
        EasingFunc easing = mEasing ? mEasing : linear;
        auto onUpdate = mOnUpdate;
        auto onComplete = mOnComplete;

        return [=](Widget*, double progress) {
            double easedProgress = easing(progress);
            double value = start + (end - start) * easedProgress;

            if (onUpdate) {
                onUpdate(value);
            }

            if (progress >= 1.0 && onComplete) {
                onComplete();
            }
        };
    }

    /// Get the configured duration.
    double getDuration() const { return mDuration; }

private:
    double mStart = 0.0;
    double mEnd = 1.0;
    double mDuration = 300.0;
    EasingFunc mEasing;
    std::function<void(double)> mOnUpdate;
    std::function<void()> mOnComplete;
};

// ─────────────────────────────────────────────────────────────────────────────
// Animation Helpers
// ─────────────────────────────────────────────────────────────────────────────

/// Linear interpolation between two values.
template<typename T>
inline T lerp(T a, T b, double t) {
    return static_cast<T>(a + (b - a) * t);
}

/// Clamp a value to a range.
template<typename T>
inline T clamp(T value, T minVal, T maxVal) {
    return value < minVal ? minVal : (value > maxVal ? maxVal : value);
}

/// Map a value from one range to another.
inline double mapRange(double value, double inMin, double inMax,
                       double outMin, double outMax) {
    return outMin + (value - inMin) * (outMax - outMin) / (inMax - inMin);
}

/// Smoothstep interpolation (smooth Hermite interpolation).
inline double smoothstep(double edge0, double edge1, double x) {
    double t = clamp((x - edge0) / (edge1 - edge0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

/// Smoother step (Ken Perlin's improved smoothstep).
inline double smootherstep(double edge0, double edge1, double x) {
    double t = clamp((x - edge0) / (edge1 - edge0), 0.0, 1.0);
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}

} // namespace anim
} // namespace mgfx
