#pragma once

// MGFX Meter and Visualization Controls
//
// Controls for displaying audio-related data: meters, scopes, spectrums.
// All values can be updated thread-safely from audio threads.

#include "mgfx_controls_vector.h"

#include <atomic>
#include <deque>
#include <functional>
#include <mutex>
#include <vector>

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// MeterBase - Thread-Safe Meter Base Class
// ─────────────────────────────────────────────────────────────────────────────

/// Base class for meter controls with thread-safe value updates.
///
/// Not parameter-bound (display-only). Values typically set from audio thread.
class MGFX_API MeterBase : public Widget {
public:
    enum class Direction { Vertical, Horizontal };

    explicit MeterBase(const Rect& bounds);
    ~MeterBase() override;

    // ─────────────────────────────────────────────────────────────────────────
    // Configuration
    // ─────────────────────────────────────────────────────────────────────────

    Direction direction() const { return mDirection; }
    void setDirection(Direction dir) { mDirection = dir; setDirty(); }

    /// Range in dB (default: -60 to +6)
    double minValue() const { return mMinValue; }
    double maxValue() const { return mMaxValue; }
    void setRange(double minVal, double maxVal);

    // ─────────────────────────────────────────────────────────────────────────
    // Value Access
    // ─────────────────────────────────────────────────────────────────────────

    /// Get current value (in dB)
    double value() const { return mValue.load(std::memory_order_relaxed); }

    /// Set value (UI thread)
    void setValue(double v);

    /// Thread-safe value update (audio thread)
    void setValueFromAudio(double v);

protected:
    /// Convert dB value to 0-1 normalized range
    double normalizedValue() const;

    Direction mDirection = Direction::Vertical;
    std::atomic<double> mValue{-60.0};
    double mMinValue = -60.0;
    double mMaxValue = 6.0;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorMeter - Linear Peak Meter
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered linear peak meter.
class MGFX_API VectorMeter : public VectorMixin<MeterBase> {
public:
    explicit VectorMeter(const Rect& bounds);

    /// Clip indicator
    double clipThreshold() const { return mClipThreshold.load(std::memory_order_relaxed); }
    void setClipThreshold(double dB) { mClipThreshold.store(dB, std::memory_order_relaxed); }

    bool isClipping() const { return mClipping.load(std::memory_order_relaxed); }
    void clearClip() { mClipping.store(false, std::memory_order_relaxed); setDirty(); }

    void draw(Canvas2D& canvas) override;

    /// Override to check for clipping
    void setValue(double v);
    void setValueFromAudio(double v);

private:
    std::atomic<double> mClipThreshold{0.0};
    std::atomic<bool> mClipping{false};
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorPeakAvgMeter - Peak + Average Meter
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered meter with both peak and average display.
class MGFX_API VectorPeakAvgMeter : public VectorMixin<MeterBase> {
public:
    explicit VectorPeakAvgMeter(const Rect& bounds);

    /// Set both peak and average values
    void setValues(double peak, double average);
    void setValuesFromAudio(double peak, double average);

    double peakValue() const { return mPeak.load(std::memory_order_relaxed); }
    double avgValue() const { return mAverage.load(std::memory_order_relaxed); }

    /// Peak hold configuration
    double peakHoldTimeMs() const { return mPeakHoldMs; }
    void setPeakHoldTimeMs(double ms) { mPeakHoldMs = ms; }

    void draw(Canvas2D& canvas) override;

private:
    double normalizedPeak() const;
    double normalizedAvg() const;

    std::atomic<double> mPeak{-60.0};
    std::atomic<double> mAverage{-60.0};
    double mHeldPeak = -60.0;
    std::chrono::steady_clock::time_point mPeakHoldTime;
    double mPeakHoldMs = 2000.0;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorLEDMeter - Segmented LED Meter
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered segmented LED meter display.
class MGFX_API VectorLEDMeter : public VectorMixin<MeterBase> {
public:
    explicit VectorLEDMeter(const Rect& bounds, int numSegments = 12);

    int numSegments() const { return mNumSegments; }
    void setNumSegments(int n) { mNumSegments = std::max(1, n); setDirty(); }

    /// LED colors by range
    void setSegmentColors(uint32_t low, uint32_t mid, uint32_t high);

    /// Thresholds in dB
    void setThresholds(double midThreshold, double highThreshold);

    void draw(Canvas2D& canvas) override;

private:
    int mNumSegments = 12;
    uint32_t mLowColor = 0xFF2ECC71;   // Green
    uint32_t mMidColor = 0xFFF1C40F;   // Yellow
    uint32_t mHighColor = 0xFFE74C3C;  // Red
    double mMidThreshold = -12.0;
    double mHighThreshold = -3.0;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorScope - Oscilloscope Waveform Display
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered oscilloscope for waveform display.
class MGFX_API VectorScope : public VectorMixin<Widget> {
public:
    enum class Mode { Waveform, XY, Lissajous };

    explicit VectorScope(const Rect& bounds, size_t bufferSize = 1024);
    ~VectorScope() override;

    // ─────────────────────────────────────────────────────────────────────────
    // Data Input (call from UI thread only - uses mutex internally)
    // ─────────────────────────────────────────────────────────────────────────

    /// Push mono samples.
    /// @note NOT audio-thread-safe (uses mutex). Use a BufferSender to transfer
    ///       data from the audio thread, then call this from UI thread.
    void pushSamples(const float* samples, size_t count);

    /// Push stereo samples.
    /// @note NOT audio-thread-safe (uses mutex).
    void pushSamplesStereo(const float* left, const float* right, size_t count);

    // ─────────────────────────────────────────────────────────────────────────
    // Configuration
    // ─────────────────────────────────────────────────────────────────────────

    Mode mode() const { return mMode; }
    void setMode(Mode mode) { mMode = mode; setDirty(); }

    bool showGrid() const { return mShowGrid; }
    void setShowGrid(bool show) { mShowGrid = show; setDirty(); }

    uint32_t lineColor() const { return mLineColor; }
    void setLineColor(uint32_t color) { mLineColor = color; setDirty(); }

    void draw(Canvas2D& canvas) override;

private:
    std::vector<float> mBufferL;
    std::vector<float> mBufferR;
    size_t mWritePos = 0;
    std::mutex mBufferMutex;

    Mode mMode = Mode::Waveform;
    bool mShowGrid = true;
    uint32_t mLineColor = 0xFF3498DB;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorDisplay - Rolling Historical Plot
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered rolling display for historical values.
class MGFX_API VectorDisplay : public VectorMixin<Widget> {
public:
    explicit VectorDisplay(const Rect& bounds, size_t historySize = 256);
    ~VectorDisplay() override;

    /// Push a new value.
    /// @note NOT audio-thread-safe (uses mutex). Call from UI thread only.
    void pushValue(double value);

    /// Range configuration
    void setRange(double minVal, double maxVal);
    double minValue() const { return mMinValue; }
    double maxValue() const { return mMaxValue; }

    /// Display options
    bool isFilled() const { return mFilled; }
    void setFilled(bool filled) { mFilled = filled; setDirty(); }

    bool showGrid() const { return mShowGrid; }
    void setShowGrid(bool show) { mShowGrid = show; setDirty(); }

    void draw(Canvas2D& canvas) override;

private:
    std::deque<double> mHistory;
    size_t mHistorySize;
    std::mutex mHistoryMutex;

    double mMinValue = 0.0;
    double mMaxValue = 1.0;
    bool mFilled = true;
    bool mShowGrid = true;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorPlot - Function Plotter
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered function/data plotter.
class MGFX_API VectorPlot : public VectorMixin<Widget> {
public:
    explicit VectorPlot(const Rect& bounds);

    /// Set Y values for X range [0, 1]
    void setPoints(const std::vector<float>& points);

    /// Set function to plot
    using PlotFunc = std::function<float(float x)>;
    void setFunction(PlotFunc func, int sampleCount = 256);

    /// Range configuration
    void setRangeY(float minY, float maxY);
    float minY() const { return mMinY; }
    float maxY() const { return mMaxY; }

    /// Display options
    bool showGrid() const { return mShowGrid; }
    void setShowGrid(bool show) { mShowGrid = show; setDirty(); }

    uint32_t fillColor() const { return mFillColor; }
    void setFillColor(uint32_t color) { mFillColor = color; setDirty(); }

    void draw(Canvas2D& canvas) override;

private:
    std::vector<float> mPoints;
    float mMinY = 0.f;
    float mMaxY = 1.f;
    bool mShowGrid = true;
    uint32_t mFillColor = 0;  // 0 = no fill
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorSpectrum - FFT Spectrum Analyzer
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered FFT spectrum analyzer.
class MGFX_API VectorSpectrum : public VectorMixin<Widget> {
public:
    enum class Scale { Linear, Logarithmic };
    enum class DisplayStyle { Bars, Line, FilledLine };

    explicit VectorSpectrum(const Rect& bounds, size_t numBins = 256);
    ~VectorSpectrum() override;

    // ─────────────────────────────────────────────────────────────────────────
    // Data Input (call from UI thread only - uses mutex internally)
    // ─────────────────────────────────────────────────────────────────────────

    /// Set spectrum magnitudes (in dB).
    /// @note NOT audio-thread-safe (uses mutex). Use a Sender or AudioDataBridge
    ///       to transfer data from the audio thread, then call this from UI thread.
    void setSpectrum(const float* magnitudes, size_t count);

    // ─────────────────────────────────────────────────────────────────────────
    // Configuration
    // ─────────────────────────────────────────────────────────────────────────

    Scale frequencyScale() const { return mFreqScale; }
    void setFrequencyScale(Scale scale) { mFreqScale = scale; setDirty(); }

    void setRangeDB(float minDB, float maxDB);
    float minDB() const { return mMinDB; }
    float maxDB() const { return mMaxDB; }

    /// Peak hold
    bool peakHoldEnabled() const { return mPeakHoldEnabled; }
    void setPeakHoldEnabled(bool enabled) { mPeakHoldEnabled = enabled; }
    void setPeakHoldDecayRate(float dbPerSecond) { mPeakDecayRate = dbPerSecond; }

    /// Display style
    DisplayStyle displayStyle() const { return mDisplayStyle; }
    void setDisplayStyle(DisplayStyle style) { mDisplayStyle = style; setDirty(); }

    void setGradient(uint32_t lowColor, uint32_t highColor);

    void draw(Canvas2D& canvas) override;

private:
    std::vector<float> mMagnitudes;
    std::vector<float> mPeakHold;
    std::mutex mSpectrumMutex;

    Scale mFreqScale = Scale::Logarithmic;
    DisplayStyle mDisplayStyle = DisplayStyle::Bars;
    float mMinDB = -96.f;
    float mMaxDB = 0.f;

    bool mPeakHoldEnabled = true;
    float mPeakDecayRate = 12.f;  // dB per second

    uint32_t mLowColor = 0xFF2ECC71;
    uint32_t mHighColor = 0xFFE74C3C;
};

} // namespace mgfx
