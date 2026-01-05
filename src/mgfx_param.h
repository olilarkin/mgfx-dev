#pragma once

// MGFX Parameter Interface
//
// Abstract interface for audio plugin parameters, decoupling widgets from
// specific plugin formats (VST3, AU, CLAP, etc.).
//
// Usage:
//   class MyVST3Parameter : public mgfx::IParameter {
//       // Implement virtual methods wrapping VST3 parameter
//   };
//
//   knob->setParameter(myVST3Parameter);

#include "mgfx_types.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace mgfx {

/// Abstract interface for audio plugin parameters.
///
/// This interface abstracts the underlying parameter implementation,
/// allowing widgets to work with VST3, AU, CLAP, or any other format.
///
/// All values use the normalized range [0, 1] for internal representation,
/// with display values converted using the parameter's value mapping.
class MGFX_API IParameter {
public:
    virtual ~IParameter() = default;

    // ─────────────────────────────────────────────────────────────────────────
    // Identity
    // ─────────────────────────────────────────────────────────────────────────

    /// Unique parameter index within the plugin.
    virtual int index() const = 0;

    /// Human-readable parameter name (e.g., "Filter Cutoff").
    virtual std::string_view name() const = 0;

    /// Unit label (e.g., "Hz", "dB", "%").
    virtual std::string_view label() const = 0;

    // ─────────────────────────────────────────────────────────────────────────
    // Normalized Value [0, 1]
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the current normalized value (0.0 to 1.0).
    virtual double normalizedValue() const = 0;

    /// Set the normalized value (0.0 to 1.0).
    /// Implementations should clamp to valid range.
    virtual void setNormalizedValue(double value) = 0;

    /// Get the default normalized value.
    virtual double normalizedDefault() const = 0;

    // ─────────────────────────────────────────────────────────────────────────
    // Display Value (in natural units)
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the current value in display units (e.g., Hz, dB).
    virtual double displayValue() const = 0;

    /// Set the value in display units.
    virtual void setDisplayValue(double value) = 0;

    /// Format the current value for display (includes label if appropriate).
    /// @return Formatted string like "440 Hz" or "-3.5 dB"
    virtual std::string displayString() const = 0;

    /// Format a specific normalized value for display.
    virtual std::string displayString(double normalizedValue) const = 0;

    // ─────────────────────────────────────────────────────────────────────────
    // Range (in display units)
    // ─────────────────────────────────────────────────────────────────────────

    /// Minimum value in display units.
    virtual double minValue() const = 0;

    /// Maximum value in display units.
    virtual double maxValue() const = 0;

    /// Default value in display units.
    virtual double defaultValue() const = 0;

    // ─────────────────────────────────────────────────────────────────────────
    // Stepping
    // ─────────────────────────────────────────────────────────────────────────

    /// Number of discrete steps. Returns 0 for continuous parameters.
    virtual int numSteps() const = 0;

    /// Whether this is a continuous (non-stepped) parameter.
    bool isContinuous() const { return numSteps() == 0; }

    /// Whether this is a stepped/discrete parameter.
    bool isStepped() const { return numSteps() > 0; }

    // ─────────────────────────────────────────────────────────────────────────
    // Type Hints
    // ─────────────────────────────────────────────────────────────────────────

    /// Whether this is a boolean/toggle parameter (2 states).
    virtual bool isToggle() const { return numSteps() == 2; }

    /// Whether this is an enumerated parameter with named values.
    virtual bool isEnum() const { return false; }

    /// Get enum string labels. Empty if not an enum.
    virtual std::vector<std::string> enumStrings() const { return {}; }

    /// Get the current enum string value. Empty if not an enum or out of range.
    virtual std::string enumString() const
    {
        if (!isEnum()) return {};
        auto strings = enumStrings();
        int idx = static_cast<int>(normalizedValue() * (strings.size() - 1) + 0.5);
        if (idx < 0 || static_cast<size_t>(idx) >= strings.size()) return {};
        return strings[idx];
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Automation / Host Communication
    // ─────────────────────────────────────────────────────────────────────────

    /// Begin a gesture (for automation recording).
    /// Call before starting a series of value changes (e.g., mouse down).
    virtual void beginEdit() {}

    /// End a gesture (for automation recording).
    /// Call after finishing value changes (e.g., mouse up).
    virtual void endEdit() {}

    /// Notify the host that the value changed.
    /// Some implementations call this automatically in setNormalizedValue.
    virtual void notifyValueChanged() {}

    // ─────────────────────────────────────────────────────────────────────────
    // Value Mapping Utilities
    // ─────────────────────────────────────────────────────────────────────────

    /// Convert display value to normalized [0,1].
    /// Default linear implementation; override for log/exp scales.
    virtual double toNormalized(double displayVal) const
    {
        double min = minValue();
        double max = maxValue();
        if (max <= min) return 0.0;
        return (displayVal - min) / (max - min);
    }

    /// Convert normalized [0,1] to display value.
    /// Default linear implementation; override for log/exp scales.
    virtual double fromNormalized(double normalized) const
    {
        double min = minValue();
        double max = maxValue();
        return min + normalized * (max - min);
    }
};

/// Convenience class for parameters that use exponential scaling (e.g., frequency).
class MGFX_API ExpParameter : public IParameter {
public:
    double toNormalized(double displayVal) const override
    {
        double min = minValue();
        double max = maxValue();
        if (max <= min || displayVal <= 0 || min <= 0) return 0.0;
        return std::log(displayVal / min) / std::log(max / min);
    }

    double fromNormalized(double normalized) const override
    {
        double min = minValue();
        double max = maxValue();
        if (min <= 0) return min;
        return min * std::pow(max / min, normalized);
    }
};

} // namespace mgfx
