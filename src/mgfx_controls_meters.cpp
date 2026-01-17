// MGFX Meter and Visualization Controls Implementation

#include "mgfx_controls_meters.h"

#include <algorithm>
#include <cmath>

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// MeterBase
// ─────────────────────────────────────────────────────────────────────────────

MeterBase::MeterBase(const Rect& bounds)
    : Widget(bounds)
{
}

MeterBase::~MeterBase() = default;

void MeterBase::setRange(double minVal, double maxVal)
{
    mMinValue = minVal;
    mMaxValue = maxVal;
    setDirty();
}

void MeterBase::setValue(double v)
{
    mValue.store(v, std::memory_order_relaxed);
    setDirty();
}

void MeterBase::setValueFromAudio(double v)
{
    mValue.store(v, std::memory_order_relaxed);
    // Note: setDirty() should be called from UI thread
}

double MeterBase::normalizedValue() const
{
    double v = value();
    if (mMaxValue <= mMinValue) return 0.0;
    return std::clamp((v - mMinValue) / (mMaxValue - mMinValue), 0.0, 1.0);
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorMeter
// ─────────────────────────────────────────────────────────────────────────────

VectorMeter::VectorMeter(const Rect& bounds)
    : VectorMixin<MeterBase>(bounds)
{
    mStyle.roundness = 0.1f;
}

void VectorMeter::setValue(double v)
{
    if (v >= mClipThreshold) {
        mClipping = true;
    }
    MeterBase::setValue(v);
}

void VectorMeter::setValueFromAudio(double v)
{
    if (v >= mClipThreshold) {
        mClipping = true;
    }
    MeterBase::setValueFromAudio(v);
}

void VectorMeter::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    bool vertical = (direction() == Direction::Vertical);

    // Draw background
    drawBackground(canvas, r);

    // Clip to rounded bounds before drawing fill
    pushClip(canvas, r);

    // Draw meter fill
    double nv = normalizedValue();
    Rect fillRect;

    if (vertical) {
        float fillHeight = static_cast<float>(nv) * r.height();
        fillRect = Rect(r.left, r.bottom - fillHeight, r.right, r.bottom);
    } else {
        float fillWidth = static_cast<float>(nv) * r.width();
        fillRect = Rect(r.left, r.top, r.left + fillWidth, r.bottom);
    }

    if (!fillRect.isEmpty()) {
        // Gradient from green to yellow to red
        uint32_t fillColor;
        if (nv < 0.6) {
            fillColor = 0xFF2ECC71;  // Green
        } else if (nv < 0.85) {
            fillColor = 0xFFF1C40F;  // Yellow
        } else {
            fillColor = 0xFFE74C3C;  // Red
        }

        canvas.setFillStyle(fillColor);
        canvas.beginPath();
        // Use simple rect - clipping handles the rounded corners
        canvas.rect(fillRect.left, fillRect.top, fillRect.width(), fillRect.height());
        canvas.fill();
    }

    // Draw clip indicator
    if (mClipping) {
        float indicatorSize = vertical ? r.width() : r.height();
        indicatorSize = std::min(indicatorSize, 10.f);

        Rect clipRect;
        if (vertical) {
            clipRect = Rect(r.left, r.top, r.right, r.top + indicatorSize);
        } else {
            clipRect = Rect(r.right - indicatorSize, r.top, r.right, r.bottom);
        }

        canvas.setFillStyle(0xFFE74C3C);  // Red
        canvas.beginPath();
        canvas.rect(clipRect.left, clipRect.top, clipRect.width(), clipRect.height());
        canvas.fill();
    }

    // End clipping
    popClip(canvas);

    // Draw frame
    drawFrame(canvas, r);
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorPeakAvgMeter
// ─────────────────────────────────────────────────────────────────────────────

VectorPeakAvgMeter::VectorPeakAvgMeter(const Rect& bounds)
    : VectorMixin<MeterBase>(bounds)
{
    mStyle.roundness = 0.1f;
    mPeakHoldTime = std::chrono::steady_clock::now();
}

void VectorPeakAvgMeter::setValues(double peak, double average)
{
    mPeak.store(peak, std::memory_order_relaxed);
    mAverage.store(average, std::memory_order_relaxed);

    // Update held peak
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        now - mPeakHoldTime).count();

    if (peak > mHeldPeak || elapsed > mPeakHoldMs) {
        mHeldPeak = peak;
        mPeakHoldTime = now;
    }

    setDirty();
}

void VectorPeakAvgMeter::setValuesFromAudio(double peak, double average)
{
    mPeak.store(peak, std::memory_order_relaxed);
    mAverage.store(average, std::memory_order_relaxed);
}

double VectorPeakAvgMeter::normalizedPeak() const
{
    double v = peakValue();
    if (mMaxValue <= mMinValue) return 0.0;
    return std::clamp((v - mMinValue) / (mMaxValue - mMinValue), 0.0, 1.0);
}

double VectorPeakAvgMeter::normalizedAvg() const
{
    double v = avgValue();
    if (mMaxValue <= mMinValue) return 0.0;
    return std::clamp((v - mMinValue) / (mMaxValue - mMinValue), 0.0, 1.0);
}

void VectorPeakAvgMeter::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    bool vertical = (direction() == Direction::Vertical);

    // Draw background
    drawBackground(canvas, r);

    // Clip to rounded bounds before drawing fill
    pushClip(canvas, r);

    // Draw average fill
    double navg = normalizedAvg();
    if (navg > 0.001) {
        Rect avgRect;
        if (vertical) {
            float h = static_cast<float>(navg) * r.height();
            avgRect = Rect(r.left, r.bottom - h, r.right, r.bottom);
        } else {
            float w = static_cast<float>(navg) * r.width();
            avgRect = Rect(r.left, r.top, r.left + w, r.bottom);
        }

        canvas.setFillStyle(mStyle.fgColor);
        canvas.beginPath();
        // Use simple rect - clipping handles the rounded corners
        canvas.rect(avgRect.left, avgRect.top, avgRect.width(), avgRect.height());
        canvas.fill();
    }

    // Draw peak line
    double npeak = normalizedPeak();
    if (npeak > 0.001) {
        canvas.setStrokeStyle(mStyle.textColor);
        canvas.setLineWidth(2.f);
        canvas.beginPath();

        if (vertical) {
            float y = r.bottom - static_cast<float>(npeak) * r.height();
            canvas.moveTo(r.left + 2.f, y);
            canvas.lineTo(r.right - 2.f, y);
        } else {
            float x = r.left + static_cast<float>(npeak) * r.width();
            canvas.moveTo(x, r.top + 2.f);
            canvas.lineTo(x, r.bottom - 2.f);
        }
        canvas.stroke();
    }

    // Draw held peak marker
    double nheld = std::clamp((mHeldPeak - mMinValue) / (mMaxValue - mMinValue), 0.0, 1.0);
    if (nheld > 0.001) {
        canvas.setFillStyle(0xFFE74C3C);
        canvas.beginPath();

        if (vertical) {
            float y = r.bottom - static_cast<float>(nheld) * r.height();
            canvas.rect(r.left + 2.f, y - 1.f, r.width() - 4.f, 3.f);
        } else {
            float x = r.left + static_cast<float>(nheld) * r.width();
            canvas.rect(x - 1.f, r.top + 2.f, 3.f, r.height() - 4.f);
        }
        canvas.fill();
    }

    // End clipping
    popClip(canvas);

    // Draw frame
    drawFrame(canvas, r);
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorLEDMeter
// ─────────────────────────────────────────────────────────────────────────────

VectorLEDMeter::VectorLEDMeter(const Rect& bounds, int numSegments)
    : VectorMixin<MeterBase>(bounds)
    , mNumSegments(std::max(1, numSegments))
{
    mStyle.roundness = 0.2f;
}

void VectorLEDMeter::setSegmentColors(uint32_t low, uint32_t mid, uint32_t high)
{
    mLowColor = low;
    mMidColor = mid;
    mHighColor = high;
    setDirty();
}

void VectorLEDMeter::setThresholds(double midThreshold, double highThreshold)
{
    mMidThreshold = midThreshold;
    mHighThreshold = highThreshold;
    setDirty();
}

void VectorLEDMeter::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    bool vertical = (direction() == Direction::Vertical);

    double nv = normalizedValue();
    int litSegments = static_cast<int>(nv * mNumSegments);

    // Calculate segment geometry
    float gap = 2.f;
    float segSize;
    if (vertical) {
        segSize = (r.height() - gap * (mNumSegments - 1)) / mNumSegments;
    } else {
        segSize = (r.width() - gap * (mNumSegments - 1)) / mNumSegments;
    }

    // Normalize thresholds
    double nMid = (mMidThreshold - mMinValue) / (mMaxValue - mMinValue);
    double nHigh = (mHighThreshold - mMinValue) / (mMaxValue - mMinValue);
    int midSeg = static_cast<int>(nMid * mNumSegments);
    int highSeg = static_cast<int>(nHigh * mNumSegments);

    for (int i = 0; i < mNumSegments; ++i) {
        Rect segRect;
        if (vertical) {
            float y = r.bottom - (i + 1) * segSize - i * gap;
            segRect = Rect::xywh(r.left, y, r.width(), segSize);
        } else {
            float x = r.left + i * (segSize + gap);
            segRect = Rect::xywh(x, r.top, segSize, r.height());
        }

        // Determine color
        uint32_t color;
        if (i >= highSeg) {
            color = mHighColor;
        } else if (i >= midSeg) {
            color = mMidColor;
        } else {
            color = mLowColor;
        }

        // Dim unlit segments
        if (i >= litSegments) {
            uint8_t a = (color >> 24) & 0xFF;
            uint8_t r_ = ((color >> 16) & 0xFF) / 4;
            uint8_t g_ = ((color >> 8) & 0xFF) / 4;
            uint8_t b_ = (color & 0xFF) / 4;
            color = (a << 24) | (r_ << 16) | (g_ << 8) | b_;
        }

        canvas.setFillStyle(color);
        float cr = std::min(segRect.width(), segRect.height()) * 0.2f;
        canvas.beginPath();
        canvas.roundRect(segRect.left, segRect.top,
                         segRect.width(), segRect.height(), cr);
        canvas.fill();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorScope
// ─────────────────────────────────────────────────────────────────────────────

VectorScope::VectorScope(const Rect& bounds, size_t bufferSize)
    : VectorMixin<Widget>(bounds)
{
    mBufferL.resize(bufferSize, 0.f);
    mBufferR.resize(bufferSize, 0.f);
    mStyle.roundness = 0.02f;
}

VectorScope::~VectorScope() = default;

void VectorScope::pushSamples(const float* samples, size_t count)
{
    std::lock_guard<std::mutex> lock(mBufferMutex);
    for (size_t i = 0; i < count; ++i) {
        mBufferL[mWritePos] = samples[i];
        mBufferR[mWritePos] = samples[i];
        mWritePos = (mWritePos + 1) % mBufferL.size();
    }
}

void VectorScope::pushSamplesStereo(const float* left, const float* right, size_t count)
{
    std::lock_guard<std::mutex> lock(mBufferMutex);
    for (size_t i = 0; i < count; ++i) {
        mBufferL[mWritePos] = left[i];
        mBufferR[mWritePos] = right[i];
        mWritePos = (mWritePos + 1) % mBufferL.size();
    }
}

void VectorScope::draw(Canvas2D& canvas)
{
    Rect r = bounds();

    // Draw background
    drawBackground(canvas, r);

    // Clip to rounded bounds before drawing content
    pushClip(canvas, r);

    // Draw grid
    if (mShowGrid) {
        canvas.setStrokeStyle(mStyle.frameColor);
        canvas.setLineWidth(0.5f);

        // Center lines
        canvas.beginPath();
        canvas.moveTo(r.midX(), r.top);
        canvas.lineTo(r.midX(), r.bottom);
        canvas.moveTo(r.left, r.midY());
        canvas.lineTo(r.right, r.midY());
        canvas.stroke();
    }

    // Copy buffer for drawing (including write position for correct ordering)
    std::vector<float> bufL, bufR;
    size_t writePos;
    {
        std::lock_guard<std::mutex> lock(mBufferMutex);
        bufL = mBufferL;
        bufR = mBufferR;
        writePos = mWritePos;
    }

    // Draw waveform
    canvas.setStrokeStyle(mLineColor);
    canvas.setLineWidth(1.5f);
    canvas.beginPath();

    size_t n = bufL.size();
    if (mMode == Mode::Waveform) {
        // Time-domain waveform - start from writePos (oldest sample) to maintain continuity
        for (size_t i = 0; i < n; ++i) {
            size_t idx = (writePos + i) % n;
            float x = r.left + (static_cast<float>(i) / n) * r.width();
            float y = r.midY() - bufL[idx] * r.height() * 0.45f;
            if (i == 0) {
                canvas.moveTo(x, y);
            } else {
                canvas.lineTo(x, y);
            }
        }
    } else {
        // XY / Lissajous mode - start from writePos for continuity
        for (size_t i = 0; i < n; ++i) {
            size_t idx = (writePos + i) % n;
            float x = r.midX() + bufL[idx] * r.width() * 0.45f;
            float y = r.midY() - bufR[idx] * r.height() * 0.45f;
            if (i == 0) {
                canvas.moveTo(x, y);
            } else {
                canvas.lineTo(x, y);
            }
        }
    }
    canvas.stroke();

    // End clipping
    popClip(canvas);

    // Draw frame
    drawFrame(canvas, r);
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorDisplay
// ─────────────────────────────────────────────────────────────────────────────

VectorDisplay::VectorDisplay(const Rect& bounds, size_t historySize)
    : VectorMixin<Widget>(bounds)
    , mHistorySize(historySize)
{
    mStyle.roundness = 0.02f;
}

VectorDisplay::~VectorDisplay() = default;

void VectorDisplay::pushValue(double value)
{
    std::lock_guard<std::mutex> lock(mHistoryMutex);
    mHistory.push_back(value);
    while (mHistory.size() > mHistorySize) {
        mHistory.pop_front();
    }
}

void VectorDisplay::setRange(double minVal, double maxVal)
{
    mMinValue = minVal;
    mMaxValue = maxVal;
    setDirty();
}

void VectorDisplay::draw(Canvas2D& canvas)
{
    Rect r = bounds();

    // Draw background
    drawBackground(canvas, r);

    // Clip to rounded bounds before drawing content
    pushClip(canvas, r);

    // Draw grid
    if (mShowGrid) {
        canvas.setStrokeStyle(mStyle.frameColor);
        canvas.setLineWidth(0.5f);
        canvas.beginPath();
        canvas.moveTo(r.left, r.midY());
        canvas.lineTo(r.right, r.midY());
        canvas.stroke();
    }

    // Copy history for drawing
    std::deque<double> history;
    {
        std::lock_guard<std::mutex> lock(mHistoryMutex);
        history = mHistory;
    }

    if (history.empty()) {
        popClip(canvas);
        drawFrame(canvas, r);
        return;
    }

    // Draw waveform
    canvas.beginPath();
    size_t n = history.size();
    double range = mMaxValue - mMinValue;

    for (size_t i = 0; i < n; ++i) {
        float x = r.left + (static_cast<float>(i) / mHistorySize) * r.width();
        float nv = (range > 0) ? static_cast<float>((history[i] - mMinValue) / range) : 0.f;
        nv = std::clamp(nv, 0.f, 1.f);
        float y = r.bottom - nv * r.height();

        if (i == 0) {
            canvas.moveTo(x, y);
        } else {
            canvas.lineTo(x, y);
        }
    }

    if (mFilled) {
        // Close path for fill
        float lastX = r.left + (static_cast<float>(n - 1) / mHistorySize) * r.width();
        canvas.lineTo(lastX, r.bottom);
        canvas.lineTo(r.left, r.bottom);
        canvas.closePath();

        canvas.setFillStyle(mStyle.fgColor & 0x80FFFFFF);  // Semi-transparent
        canvas.fill();
    }

    canvas.setStrokeStyle(mStyle.fgColor);
    canvas.setLineWidth(1.5f);
    canvas.stroke();

    // End clipping
    popClip(canvas);

    // Draw frame
    drawFrame(canvas, r);
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorPlot
// ─────────────────────────────────────────────────────────────────────────────

VectorPlot::VectorPlot(const Rect& bounds)
    : VectorMixin<Widget>(bounds)
{
    mStyle.roundness = 0.02f;
}

void VectorPlot::setPoints(const std::vector<float>& points)
{
    mPoints = points;
    setDirty();
}

void VectorPlot::setFunction(PlotFunc func, int sampleCount)
{
    mPoints.resize(sampleCount);
    for (int i = 0; i < sampleCount; ++i) {
        float x = static_cast<float>(i) / (sampleCount - 1);
        mPoints[i] = func(x);
    }
    setDirty();
}

void VectorPlot::setRangeY(float minY, float maxY)
{
    mMinY = minY;
    mMaxY = maxY;
    setDirty();
}

void VectorPlot::draw(Canvas2D& canvas)
{
    Rect r = bounds();

    // Draw background
    drawBackground(canvas, r);

    // Clip to rounded bounds before drawing content
    pushClip(canvas, r);

    // Draw grid
    if (mShowGrid) {
        canvas.setStrokeStyle(mStyle.frameColor);
        canvas.setLineWidth(0.5f);

        // Horizontal center
        canvas.beginPath();
        float centerY = r.top + (mMaxY / (mMaxY - mMinY)) * r.height();
        canvas.moveTo(r.left, centerY);
        canvas.lineTo(r.right, centerY);
        canvas.stroke();

        // Vertical divisions
        for (int i = 1; i < 4; ++i) {
            float x = r.left + (i / 4.f) * r.width();
            canvas.beginPath();
            canvas.moveTo(x, r.top);
            canvas.lineTo(x, r.bottom);
            canvas.stroke();
        }
    }

    if (mPoints.empty()) {
        popClip(canvas);
        drawFrame(canvas, r);
        return;
    }

    // Build path
    canvas.beginPath();
    float range = mMaxY - mMinY;

    for (size_t i = 0; i < mPoints.size(); ++i) {
        float x = r.left + (static_cast<float>(i) / (mPoints.size() - 1)) * r.width();
        float nv = (range > 0) ? (mPoints[i] - mMinY) / range : 0.f;
        nv = std::clamp(nv, 0.f, 1.f);
        float y = r.bottom - nv * r.height();

        if (i == 0) {
            canvas.moveTo(x, y);
        } else {
            canvas.lineTo(x, y);
        }
    }

    // Optional fill
    if (mFillColor != 0) {
        canvas.lineTo(r.right, r.bottom);
        canvas.lineTo(r.left, r.bottom);
        canvas.closePath();

        canvas.setFillStyle(mFillColor);
        canvas.fill();
    }

    canvas.setStrokeStyle(mStyle.fgColor);
    canvas.setLineWidth(2.f);
    canvas.stroke();

    // End clipping
    popClip(canvas);

    // Draw frame
    drawFrame(canvas, r);
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorSpectrum
// ─────────────────────────────────────────────────────────────────────────────

VectorSpectrum::VectorSpectrum(const Rect& bounds, size_t numBins)
    : VectorMixin<Widget>(bounds)
{
    mMagnitudes.resize(numBins, mMinDB);
    mPeakHold.resize(numBins, mMinDB);
    mStyle.roundness = 0.02f;
}

VectorSpectrum::~VectorSpectrum() = default;

void VectorSpectrum::setSpectrum(const float* magnitudes, size_t count)
{
    std::lock_guard<std::mutex> lock(mSpectrumMutex);
    size_t n = std::min(count, mMagnitudes.size());
    for (size_t i = 0; i < n; ++i) {
        mMagnitudes[i] = magnitudes[i];
        if (mPeakHoldEnabled && magnitudes[i] > mPeakHold[i]) {
            mPeakHold[i] = magnitudes[i];
        }
    }
}

void VectorSpectrum::setSpectrumFromAudio(const float* magnitudes, size_t count)
{
    setSpectrum(magnitudes, count);
}

void VectorSpectrum::setRangeDB(float minDB, float maxDB)
{
    mMinDB = minDB;
    mMaxDB = maxDB;
    setDirty();
}

void VectorSpectrum::setGradient(uint32_t lowColor, uint32_t highColor)
{
    mLowColor = lowColor;
    mHighColor = highColor;
    setDirty();
}

void VectorSpectrum::draw(Canvas2D& canvas)
{
    Rect r = bounds();

    // Draw background
    drawBackground(canvas, r);

    // Clip to rounded bounds before drawing content
    pushClip(canvas, r);

    // Copy magnitudes for drawing
    std::vector<float> mags, peaks;
    {
        std::lock_guard<std::mutex> lock(mSpectrumMutex);
        mags = mMagnitudes;
        peaks = mPeakHold;
    }

    if (mags.empty()) {
        popClip(canvas);
        drawFrame(canvas, r);
        return;
    }

    float range = mMaxDB - mMinDB;
    size_t n = mags.size();

    if (mDisplayStyle == DisplayStyle::Bars) {
        // Bar style
        float barWidth = r.width() / n;
        float gap = std::max(1.f, barWidth * 0.1f);

        for (size_t i = 0; i < n; ++i) {
            float nv = (range > 0) ? std::clamp((mags[i] - mMinDB) / range, 0.f, 1.f) : 0.f;
            float barHeight = nv * r.height();

            float x;
            if (mFreqScale == Scale::Logarithmic && n > 1) {
                // Log frequency scale
                float logPos = std::log2(1.f + i) / std::log2(static_cast<float>(n));
                x = r.left + logPos * r.width();
            } else {
                x = r.left + i * barWidth;
            }

            // Interpolate color
            uint8_t lr = (mLowColor >> 16) & 0xFF;
            uint8_t lg = (mLowColor >> 8) & 0xFF;
            uint8_t lb = mLowColor & 0xFF;
            uint8_t hr = (mHighColor >> 16) & 0xFF;
            uint8_t hg = (mHighColor >> 8) & 0xFF;
            uint8_t hb = mHighColor & 0xFF;

            uint8_t cr = static_cast<uint8_t>(lr + nv * (hr - lr));
            uint8_t cg = static_cast<uint8_t>(lg + nv * (hg - lg));
            uint8_t cb = static_cast<uint8_t>(lb + nv * (hb - lb));
            uint32_t color = 0xFF000000 | (cr << 16) | (cg << 8) | cb;

            canvas.setFillStyle(color);
            canvas.beginPath();
            canvas.rect(x + gap / 2.f, r.bottom - barHeight,
                        barWidth - gap, barHeight);
            canvas.fill();
        }

        // Draw peak hold lines
        if (mPeakHoldEnabled) {
            canvas.setStrokeStyle(mStyle.textColor);
            canvas.setLineWidth(1.f);

            for (size_t i = 0; i < n; ++i) {
                float nv = (range > 0) ? std::clamp((peaks[i] - mMinDB) / range, 0.f, 1.f) : 0.f;
                float y = r.bottom - nv * r.height();

                float x;
                if (mFreqScale == Scale::Logarithmic && n > 1) {
                    float logPos = std::log2(1.f + i) / std::log2(static_cast<float>(n));
                    x = r.left + logPos * r.width();
                } else {
                    x = r.left + i * barWidth;
                }

                canvas.beginPath();
                canvas.moveTo(x, y);
                canvas.lineTo(x + barWidth, y);
                canvas.stroke();
            }
        }
    } else {
        // Line or filled line style
        canvas.beginPath();

        for (size_t i = 0; i < n; ++i) {
            float nv = (range > 0) ? std::clamp((mags[i] - mMinDB) / range, 0.f, 1.f) : 0.f;

            float x;
            if (mFreqScale == Scale::Logarithmic && n > 1) {
                float logPos = std::log2(1.f + i) / std::log2(static_cast<float>(n));
                x = r.left + logPos * r.width();
            } else {
                x = r.left + (static_cast<float>(i) / (n - 1)) * r.width();
            }
            float y = r.bottom - nv * r.height();

            if (i == 0) {
                canvas.moveTo(x, y);
            } else {
                canvas.lineTo(x, y);
            }
        }

        if (mDisplayStyle == DisplayStyle::FilledLine) {
            canvas.lineTo(r.right, r.bottom);
            canvas.lineTo(r.left, r.bottom);
            canvas.closePath();

            canvas.setFillStyle(mStyle.fgColor & 0x80FFFFFF);
            canvas.fill();
        }

        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(1.5f);
        canvas.stroke();
    }

    // End clipping
    popClip(canvas);

    // Draw frame
    drawFrame(canvas, r);
}

} // namespace mgfx
