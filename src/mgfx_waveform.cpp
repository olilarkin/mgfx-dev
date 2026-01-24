#include "mgfx_waveform.h"
#include "mgfx_waveform_cache.h"
#include "mgfx_waveform_render.h"
#include "mgfx_context.h"
#include "mgfx_events.h"

#ifdef MGFX_HAS_GRAPHITE
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkFont.h"
#include "include/core/SkImage.h"
#include "include/gpu/graphite/Recorder.h"
#include "mgfx_graphite.h"
#endif

#include <chrono>
#include <cmath>

namespace mgfx {

// =============================================================================
// Sinc Interpolation for Sample-Level Rendering
// =============================================================================

// Normalized sinc function: sin(pi*x) / (pi*x)
static double sinc(double x) {
    if (std::abs(x) < 1e-10) return 1.0;
    double px = M_PI * x;
    return std::sin(px) / px;
}

// Lanczos kernel: sinc(x) * sinc(x/a) for |x| < a, else 0
static double lanczos(double x, int a) {
    if (std::abs(x) >= a) return 0.0;
    return sinc(x) * sinc(x / a);
}

// Lanczos interpolation at fractional position
// samples: array of sample values, count: number of samples
// pos: fractional position to interpolate at, radius: kernel radius (typically 3-6)
static double lanczosInterpolate(const float* samples, size_t count, double pos, int radius = 4) {
    int i0 = static_cast<int>(std::floor(pos));
    double sum = 0.0;
    double weights = 0.0;

    for (int i = i0 - radius + 1; i <= i0 + radius; ++i) {
        if (i >= 0 && i < static_cast<int>(count)) {
            double t = pos - i;
            double w = lanczos(t, radius);
            sum += samples[i] * w;
            weights += w;
        }
    }

    return weights > 0.0 ? sum / weights : 0.0;
}

// Threshold: below this samples-per-pixel, switch to sample-level rendering
constexpr double SAMPLE_LEVEL_THRESHOLD = 0.5;

// Detail mode thresholds: between SAMPLE_LEVEL and DETAIL_MODE, use polyline
constexpr double DETAIL_MODE_THRESHOLD = 64.0;  // Above this, use envelope
constexpr int DETAIL_SAMPLES_PER_PIXEL = 4;     // Points per column
constexpr uint64_t MAX_DETAIL_SAMPLES = 1000000; // Performance safeguard

// Convert ARGB color to SkColor
static SkColor toSkColor(uint32_t argb) {
    return SkColorSetARGB(
        (argb >> 24) & 0xFF,
        (argb >> 16) & 0xFF,
        (argb >> 8) & 0xFF,
        argb & 0xFF
    );
}

struct WaveformEditor::Impl {
    Context& ctx;
    WaveformData data;
    WaveformView view;
    WaveformStyle style;
    WaveformCache cache;
    std::unique_ptr<WaveformRenderer> renderer;
    WaveformChunkCache chunkCache;

    std::unique_ptr<WaveformDecoder> decoder;
    std::string cachePath;

    // Decoder for sample-level access (kept alive after loading)
    std::unique_ptr<WaveformDecoder> sampleDecoder;

    // Interaction state
    bool isDragging = false;
    bool isSelecting = false;
    float lastMouseX = 0;
    float lastMouseY = 0;
    uint64_t selectionAnchor = 0;

    // Click vs drag detection
    float dragStartX = 0;
    float dragStartY = 0;
    bool potentialClick = true;
    static constexpr float CLICK_THRESHOLD = 3.0f;

    // Follow mode
    bool followMode = false;

    // Callbacks
    SelectionCallback selectionCallback;
    ClickCallback clickCallback;

    // Timing for animation
    std::chrono::steady_clock::time_point lastFrameTime;

    explicit Impl(Context& context)
        : ctx(context)
        , renderer(std::make_unique<WaveformRenderer>(context))
        , lastFrameTime(std::chrono::steady_clock::now()) {
    }
};

WaveformEditor::WaveformEditor(Context& ctx)
    : impl_(std::make_unique<Impl>(ctx)) {
}

WaveformEditor::~WaveformEditor() = default;

WaveformEditor::WaveformEditor(WaveformEditor&&) noexcept = default;
WaveformEditor& WaveformEditor::operator=(WaveformEditor&&) noexcept = default;

void WaveformEditor::load(std::unique_ptr<WaveformDecoder> decoder,
                           const std::string& cachePath,
                           std::function<void(float)> onProgress) {
    unload();

    impl_->cachePath = cachePath;

    // Try to load from existing cache
    if (impl_->cache.isCacheValidFor(cachePath, *decoder)) {
        auto result = impl_->cache.loadFromFile(cachePath, impl_->data);
        if (result.success) {
            // Initialize view for loaded data
            impl_->view.channelVisible.resize(impl_->data.channels.size(), true);
            impl_->view.zoomFit(impl_->data.totalSamples);
            impl_->view.startSample = impl_->view.targetStartSample;
            impl_->view.endSample = impl_->view.targetEndSample;
            impl_->view.zoomProgress = 1.0f;

            // Initialize renderer
            impl_->renderer->initialize();
            return;
        }
    }

    // Build cache from decoder
    impl_->decoder = std::move(decoder);

    impl_->cache.buildFromDecoderAsync(
        std::move(impl_->decoder),
        cachePath,
        onProgress,
        [this](CacheResult result, WaveformData data) {
            if (result.success) {
                impl_->data = std::move(data);
                impl_->view.channelVisible.resize(impl_->data.channels.size(), true);
                impl_->view.zoomFit(impl_->data.totalSamples);
                impl_->view.startSample = impl_->view.targetStartSample;
                impl_->view.endSample = impl_->view.targetEndSample;
                impl_->view.zoomProgress = 1.0f;
                impl_->renderer->initialize();
            }
        }
    );
}

void WaveformEditor::unload() {
    impl_->cache.cancelBuild();
    impl_->data = WaveformData{};
    impl_->view = WaveformView{};
    impl_->chunkCache.clear();
    impl_->decoder.reset();
    impl_->sampleDecoder.reset();
    impl_->cachePath.clear();
}

void WaveformEditor::setSampleDecoder(std::unique_ptr<WaveformDecoder> decoder) {
    impl_->sampleDecoder = std::move(decoder);
}

bool WaveformEditor::isLoaded() const {
    return impl_->data.isLoaded();
}

bool WaveformEditor::isBuilding() const {
    return impl_->cache.isBuilding();
}

float WaveformEditor::buildProgress() const {
    return impl_->cache.buildProgress();
}

uint32_t WaveformEditor::sampleRate() const {
    return impl_->data.sampleRate;
}

uint64_t WaveformEditor::totalSamples() const {
    return impl_->data.totalSamples;
}

uint32_t WaveformEditor::channelCount() const {
    return static_cast<uint32_t>(impl_->data.channels.size());
}

double WaveformEditor::durationSeconds() const {
    return impl_->data.durationSeconds();
}

WaveformView& WaveformEditor::view() {
    return impl_->view;
}

const WaveformView& WaveformEditor::view() const {
    return impl_->view;
}

void WaveformEditor::zoomFit() {
    impl_->view.zoomFit(impl_->data.totalSamples);
}

void WaveformEditor::zoomToSelection() {
    impl_->view.zoomToSelection();
}

void WaveformEditor::zoomToRange(uint64_t startSample, uint64_t endSample) {
    impl_->view.targetStartSample = static_cast<double>(startSample);
    impl_->view.targetEndSample = static_cast<double>(endSample);
    impl_->view.zoomProgress = 0.0f;
}

void WaveformEditor::zoomIn(float factor) {
    double center = (impl_->view.startSample + impl_->view.endSample) / 2.0;
    impl_->view.zoomAt(center, factor, impl_->data.totalSamples);
}

void WaveformEditor::zoomOut(float factor) {
    double center = (impl_->view.startSample + impl_->view.endSample) / 2.0;
    impl_->view.zoomAt(center, 1.0 / factor, impl_->data.totalSamples);
}

void WaveformEditor::scrollTo(uint64_t sample) {
    double range = impl_->view.endSample - impl_->view.startSample;
    double newStart = static_cast<double>(sample) - range / 2.0;
    impl_->view.startSample = newStart;
    impl_->view.endSample = newStart + range;
    impl_->view.targetStartSample = impl_->view.startSample;
    impl_->view.targetEndSample = impl_->view.endSample;

    // Clamp
    if (impl_->view.startSample < 0) {
        impl_->view.endSample -= impl_->view.startSample;
        impl_->view.startSample = 0;
    }
    if (impl_->view.endSample > impl_->data.totalSamples) {
        impl_->view.startSample -= (impl_->view.endSample - impl_->data.totalSamples);
        impl_->view.endSample = impl_->data.totalSamples;
    }
}

void WaveformEditor::scrollBy(double deltaSamples) {
    impl_->view.pan(deltaSamples, impl_->data.totalSamples);
}

void WaveformEditor::setSelection(uint64_t startSample, uint64_t endSample) {
    impl_->view.selection = {startSample, endSample};
    if (impl_->selectionCallback) {
        impl_->selectionCallback(impl_->view.selection);
    }
}

void WaveformEditor::clearSelection() {
    impl_->view.selection.reset();
    if (impl_->selectionCallback) {
        impl_->selectionCallback(std::nullopt);
    }
}

std::optional<std::pair<uint64_t, uint64_t>> WaveformEditor::selection() const {
    return impl_->view.selection;
}

void WaveformEditor::setPlayhead(uint64_t sample) {
    impl_->view.playhead = sample;
}

void WaveformEditor::clearPlayhead() {
    impl_->view.playhead.reset();
}

std::optional<uint64_t> WaveformEditor::playhead() const {
    return impl_->view.playhead;
}

void WaveformEditor::updatePlayhead(uint64_t sample) {
    impl_->view.playhead = sample;

    if (!impl_->followMode) return;

    // Calculate visible range and margin
    double visibleRange = impl_->view.endSample - impl_->view.startSample;
    double margin = visibleRange * 0.1;
    double sampleD = static_cast<double>(sample);

    // Scroll when playhead approaches edge or goes past it
    if (sampleD > impl_->view.endSample - margin ||
        sampleD < impl_->view.startSample) {
        // Position playhead at 20% from left edge
        double newStart = sampleD - visibleRange * 0.2;
        impl_->view.targetStartSample = std::max(0.0, newStart);
        impl_->view.targetEndSample = impl_->view.targetStartSample + visibleRange;

        // Clamp end to total samples
        if (impl_->view.targetEndSample > impl_->data.totalSamples) {
            impl_->view.targetEndSample = static_cast<double>(impl_->data.totalSamples);
            impl_->view.targetStartSample = impl_->view.targetEndSample - visibleRange;
        }

        impl_->view.zoomProgress = 0.0f;  // Animate the scroll
    }
}

void WaveformEditor::setFollowMode(bool enabled) {
    impl_->followMode = enabled;
}

bool WaveformEditor::isFollowMode() const {
    return impl_->followMode;
}

void WaveformEditor::update(float deltaSeconds) {
    impl_->view.updateAnimation(deltaSeconds);
}

void WaveformEditor::render(SkCanvas* canvas, float x, float y, float width, float height) {
#ifdef MGFX_HAS_GRAPHITE
    if (!isLoaded() || width <= 0 || height <= 0) {
        // Draw loading state or empty background
        SkPaint bgPaint;
        bgPaint.setColor(toSkColor(impl_->style.backgroundColor));
        canvas->drawRect(SkRect::MakeXYWH(x, y, width, height), bgPaint);

        if (isBuilding()) {
            // Draw progress bar
            SkPaint progressBgPaint;
            progressBgPaint.setColor(toSkColor(0xFF333333));
            float barWidth = width * 0.6f;
            float barHeight = 8.0f;
            float barX = x + (width - barWidth) / 2.0f;
            float barY = y + height / 2.0f - barHeight / 2.0f;
            canvas->drawRect(SkRect::MakeXYWH(barX, barY, barWidth, barHeight), progressBgPaint);

            SkPaint progressPaint;
            progressPaint.setColor(toSkColor(impl_->style.waveformColor));
            float progress = buildProgress();
            canvas->drawRect(SkRect::MakeXYWH(barX, barY, barWidth * progress, barHeight), progressPaint);
        }
        return;
    }

    // Update timing
    auto now = std::chrono::steady_clock::now();
    float deltaSeconds = std::chrono::duration<float>(now - impl_->lastFrameTime).count();
    impl_->lastFrameTime = now;

    // Update animation
    impl_->view.updateAnimation(deltaSeconds);

    // Render waveform to offscreen texture
    impl_->renderer->render(impl_->data, impl_->view, impl_->style, width, height);

    // Get rendered image and draw to canvas
    // Note: This requires access to the Graphite recorder
    // For now, we'll do software fallback rendering

    // Draw background
    SkPaint bgPaint;
    bgPaint.setColor(toSkColor(impl_->style.backgroundColor));
    canvas->drawRect(SkRect::MakeXYWH(x, y, width, height), bgPaint);

    // Calculate channel layout
    uint32_t visibleChannels = 0;
    for (size_t i = 0; i < impl_->data.channels.size(); ++i) {
        if (impl_->view.channelVisible.empty() || impl_->view.channelVisible[i]) {
            ++visibleChannels;
        }
    }
    if (visibleChannels == 0) visibleChannels = static_cast<uint32_t>(impl_->data.channels.size());

    float totalSpacing = impl_->style.channelSpacing * (visibleChannels - 1);
    float channelHeight = (height - totalSpacing) / visibleChannels;
    float channelY = y;

    // Draw waveform using Skia (software fallback)
    for (size_t ch = 0; ch < impl_->data.channels.size(); ++ch) {
        if (!impl_->view.channelVisible.empty() && !impl_->view.channelVisible[ch]) continue;

        // Draw zero line
        if (impl_->style.showGrid) {
            SkPaint gridPaint;
            gridPaint.setColor(toSkColor(impl_->style.gridColor));
            gridPaint.setStrokeWidth(1.0f);
            float zeroY = channelY + channelHeight / 2.0f;
            canvas->drawLine(x, zeroY, x + width, zeroY, gridPaint);
        }

        // Always use finest LOD (level 0) for the best detail
        uint32_t renderLod = 0;
        if (renderLod < impl_->data.channels[ch].lodLevels.size()) {
            std::vector<WaveformMip> mips;
            impl_->data.getMipsForRange(static_cast<uint32_t>(ch),
                                        static_cast<uint64_t>(impl_->view.startSample),
                                        static_cast<uint64_t>(impl_->view.endSample),
                                        renderLod, mips);

            if (!mips.empty()) {
                float yCenter = channelY + channelHeight / 2.0f;
                // Scale to fill vertical space, normalized by peak value
                float peakValue = impl_->data.channels[ch].peakValue;
                float yScale = (channelHeight / 2.0f * 0.95f) / peakValue;

                float mipWidth = width / mips.size();

                // Calculate samples per pixel for mode selection
                double samplesPerPixel = impl_->view.samplesPerPixel(width);

                // Use sample-level rendering when zoomed in enough AND we have a decoder
                // Threshold: less than 0.5 samples per pixel (each sample spans 2+ pixels)
                bool sampleLevelMode = samplesPerPixel < SAMPLE_LEVEL_THRESHOLD && impl_->sampleDecoder;

                // Detail mode: between sample-level and envelope, preserves oscillation shape
                uint64_t viewStartForDetail = static_cast<uint64_t>(std::max(0.0, impl_->view.startSample));
                uint64_t viewEndForDetail = static_cast<uint64_t>(std::min(
                    static_cast<double>(impl_->data.totalSamples), impl_->view.endSample));
                uint64_t visibleSamples = viewEndForDetail - viewStartForDetail;

                bool detailMode = !sampleLevelMode &&
                                  samplesPerPixel < DETAIL_MODE_THRESHOLD &&
                                  impl_->sampleDecoder &&
                                  visibleSamples < MAX_DETAIL_SAMPLES;

                if (sampleLevelMode) {
                    // ==========================================================
                    // TRUE SAMPLE-LEVEL RENDERING: Raw samples from decoder
                    // ==========================================================

                    uint64_t viewStart = static_cast<uint64_t>(std::max(0.0, impl_->view.startSample));
                    uint64_t viewEnd = static_cast<uint64_t>(std::min(
                        static_cast<double>(impl_->data.totalSamples), impl_->view.endSample));

                    // Determine which chunks we need (with some padding for interpolation)
                    int interpRadius = 4;  // Lanczos radius
                    uint64_t paddedStart = viewStart > static_cast<uint64_t>(interpRadius) ?
                        viewStart - interpRadius : 0;
                    uint64_t paddedEnd = std::min(viewEnd + interpRadius, impl_->data.totalSamples);

                    uint64_t startChunk = paddedStart / WaveformConfig::CHUNK_SIZE;
                    uint64_t endChunk = paddedEnd / WaveformConfig::CHUNK_SIZE;

                    // Collect raw samples for the visible range
                    std::vector<float> rawSamples;
                    uint64_t rawSamplesStart = startChunk * WaveformConfig::CHUNK_SIZE;

                    for (uint64_t chunkIdx = startChunk; chunkIdx <= endChunk; ++chunkIdx) {
                        // Check cache first
                        WaveformChunk* cached = impl_->chunkCache.getChunk(
                            static_cast<uint32_t>(ch), chunkIdx);

                        if (!cached) {
                            // Load from decoder
                            WaveformChunk newChunk;
                            auto result = impl_->cache.loadChunkFromDecoder(
                                *impl_->sampleDecoder,
                                static_cast<uint32_t>(ch), chunkIdx, newChunk);

                            if (result.success) {
                                impl_->chunkCache.insertChunk(
                                    static_cast<uint32_t>(ch), chunkIdx, std::move(newChunk));
                                cached = impl_->chunkCache.getChunk(
                                    static_cast<uint32_t>(ch), chunkIdx);
                            }
                        }

                        if (cached) {
                            rawSamples.insert(rawSamples.end(),
                                cached->samples.begin(), cached->samples.end());
                        }
                    }

                    if (!rawSamples.empty()) {
                        // Draw sinc-interpolated curve through actual samples
                        SkPaint curvePaint;
                        curvePaint.setColor(toSkColor(impl_->style.waveformColor));
                        curvePaint.setAntiAlias(true);
                        curvePaint.setStyle(SkPaint::kStroke_Style);
                        curvePaint.setStrokeWidth(1.5f);

                        SkPathBuilder curvePath;
                        bool firstPoint = true;

                        // Interpolate at sub-pixel resolution for smooth curve
                        int pointsPerPixel = 4;
                        int totalPoints = static_cast<int>(width * pointsPerPixel);

                        for (int p = 0; p <= totalPoints; ++p) {
                            float px = x + (p / static_cast<float>(pointsPerPixel));

                            // Map pixel to sample position
                            double samplePos = impl_->view.sampleAtPixel(
                                p / static_cast<double>(pointsPerPixel), width);

                            // Convert to index within our rawSamples array
                            double localPos = samplePos - rawSamplesStart;

                            // Clamp to valid range for interpolation (allows edge rendering)
                            localPos = std::max(0.0, std::min(localPos,
                                static_cast<double>(rawSamples.size()) - 1.0));

                            double interpValue = lanczosInterpolate(
                                rawSamples.data(), rawSamples.size(), localPos, interpRadius);

                            float py = yCenter - static_cast<float>(interpValue) * yScale;

                            if (firstPoint) {
                                curvePath.moveTo(px, py);
                                firstPoint = false;
                            } else {
                                curvePath.lineTo(px, py);
                            }
                        }

                        canvas->drawPath(curvePath.detach(), curvePaint);

                        // Draw control points (dots) at actual sample positions
                        SkPaint dotPaint;
                        dotPaint.setColor(toSkColor(impl_->style.waveformColor));
                        dotPaint.setAntiAlias(true);
                        dotPaint.setStyle(SkPaint::kFill_Style);

                        // Calculate pixels per sample for dot sizing
                        double pixelsPerSample = width / (impl_->view.endSample - impl_->view.startSample);
                        float dotRadius = std::min(4.0f, static_cast<float>(pixelsPerSample * 0.2));
                        dotRadius = std::max(2.0f, dotRadius);

                        // Draw dots for visible samples
                        for (uint64_t sampleIdx = viewStart; sampleIdx <= viewEnd; ++sampleIdx) {
                            double px = x + impl_->view.pixelForSample(sampleIdx, width);

                            uint64_t localIdx = sampleIdx - rawSamplesStart;
                            if (localIdx < rawSamples.size()) {
                                float sampleValue = rawSamples[localIdx];
                                float py = yCenter - sampleValue * yScale;
                                canvas->drawCircle(static_cast<float>(px), py, dotRadius, dotPaint);
                            }
                        }
                    }

                } else if (detailMode) {
                    // ==========================================================
                    // DETAIL MODE: Polyline preserving oscillation shape
                    // Draws through actual sample values for mid-zoom levels
                    // ==========================================================

                    uint64_t viewStart = static_cast<uint64_t>(std::max(0.0, impl_->view.startSample));
                    uint64_t viewEnd = static_cast<uint64_t>(std::min(
                        static_cast<double>(impl_->data.totalSamples), impl_->view.endSample));

                    // Determine which chunks we need
                    uint64_t startChunk = viewStart / WaveformConfig::CHUNK_SIZE;
                    uint64_t endChunk = viewEnd / WaveformConfig::CHUNK_SIZE;

                    // Collect raw samples for the visible range
                    std::vector<float> rawSamples;
                    uint64_t rawSamplesStart = startChunk * WaveformConfig::CHUNK_SIZE;

                    for (uint64_t chunkIdx = startChunk; chunkIdx <= endChunk; ++chunkIdx) {
                        // Check cache first
                        WaveformChunk* cached = impl_->chunkCache.getChunk(
                            static_cast<uint32_t>(ch), chunkIdx);

                        if (!cached) {
                            // Load from decoder
                            WaveformChunk newChunk;
                            auto result = impl_->cache.loadChunkFromDecoder(
                                *impl_->sampleDecoder,
                                static_cast<uint32_t>(ch), chunkIdx, newChunk);

                            if (result.success) {
                                impl_->chunkCache.insertChunk(
                                    static_cast<uint32_t>(ch), chunkIdx, std::move(newChunk));
                                cached = impl_->chunkCache.getChunk(
                                    static_cast<uint32_t>(ch), chunkIdx);
                            }
                        }

                        if (cached) {
                            rawSamples.insert(rawSamples.end(),
                                cached->samples.begin(), cached->samples.end());
                        }
                    }

                    if (!rawSamples.empty()) {
                        // Draw polyline through sampled points
                        SkPaint polyPaint;
                        polyPaint.setColor(toSkColor(impl_->style.waveformColor));
                        polyPaint.setAntiAlias(true);
                        polyPaint.setStyle(SkPaint::kStroke_Style);
                        polyPaint.setStrokeWidth(1.0f);

                        SkPathBuilder polyPath;
                        bool firstPoint = true;

                        for (int col = 0; col <= static_cast<int>(width); ++col) {
                            double colStartSample = impl_->view.sampleAtPixel(col, width);
                            double colEndSample = impl_->view.sampleAtPixel(col + 1, width);
                            double colRange = colEndSample - colStartSample;
                            float px = x + col;

                            // Sample multiple points within this column
                            for (int s = 0; s < DETAIL_SAMPLES_PER_PIXEL; ++s) {
                                double samplePos = colStartSample + (colRange * s / DETAIL_SAMPLES_PER_PIXEL);
                                double localPos = samplePos - rawSamplesStart;

                                if (localPos >= 0 && localPos < static_cast<double>(rawSamples.size())) {
                                    // Linear interpolation
                                    size_t idx = static_cast<size_t>(localPos);
                                    float frac = static_cast<float>(localPos - idx);
                                    float sampleValue = (idx + 1 < rawSamples.size())
                                        ? rawSamples[idx] * (1.0f - frac) + rawSamples[idx + 1] * frac
                                        : rawSamples[idx];

                                    float subPx = px + (s / static_cast<float>(DETAIL_SAMPLES_PER_PIXEL));
                                    float py = yCenter - sampleValue * yScale;

                                    if (firstPoint) {
                                        polyPath.moveTo(subPx, py);
                                        firstPoint = false;
                                    } else {
                                        polyPath.lineTo(subPx, py);
                                    }
                                }
                            }
                        }

                        canvas->drawPath(polyPath.detach(), polyPaint);
                    }

                } else {
                    // ==========================================================
                    // ENVELOPE RENDERING: Vertical lines for zoomed-out view
                    // Each pixel column gets a vertical line from min to max,
                    // similar to Adobe Audition's approach for smooth envelopes
                    // ==========================================================

                    SkPaint linePaint;
                    linePaint.setColor(toSkColor(impl_->style.waveformColor));
                    linePaint.setAntiAlias(true);
                    linePaint.setStrokeWidth(1.0f);

                    for (size_t i = 0; i < mips.size(); ++i) {
                        float px = x + (i + 0.5f) * mipWidth;
                        float yMin = yCenter - mips[i].min * yScale;
                        float yMax = yCenter - mips[i].max * yScale;
                        canvas->drawLine(px, yMin, px, yMax, linePaint);
                    }

                    // Optional RMS overlay using vertical lines
                    if (impl_->style.showRMS) {
                        SkPaint rmsPaint;
                        rmsPaint.setColor(toSkColor(impl_->style.rmsColor));
                        rmsPaint.setAntiAlias(true);
                        rmsPaint.setStrokeWidth(1.0f);

                        for (size_t i = 0; i < mips.size(); ++i) {
                            float px = x + (i + 0.5f) * mipWidth;
                            float rmsTop = yCenter - mips[i].rms * yScale;
                            float rmsBottom = yCenter + mips[i].rms * yScale;
                            canvas->drawLine(px, rmsTop, px, rmsBottom, rmsPaint);
                        }
                    }
                }
            }
        }

        channelY += channelHeight + impl_->style.channelSpacing;
    }

    // Draw selection overlay
    if (impl_->view.selection) {
        float selStartX = static_cast<float>(impl_->view.pixelForSample(
            impl_->view.selection->first, width));
        float selEndX = static_cast<float>(impl_->view.pixelForSample(
            impl_->view.selection->second, width));

        SkPaint selPaint;
        selPaint.setColor(toSkColor(impl_->style.selectionColor));
        canvas->drawRect(SkRect::MakeXYWH(x + selStartX, y, selEndX - selStartX, height), selPaint);

        // Selection handles
        SkPaint handlePaint;
        handlePaint.setColor(toSkColor(impl_->style.waveformColor));
        float handleWidth = impl_->style.selectionHandleWidth;
        canvas->drawRect(SkRect::MakeXYWH(x + selStartX - handleWidth/2, y, handleWidth, height), handlePaint);
        canvas->drawRect(SkRect::MakeXYWH(x + selEndX - handleWidth/2, y, handleWidth, height), handlePaint);
    }

    // Draw playhead
    if (impl_->view.playhead) {
        float playheadX = static_cast<float>(impl_->view.pixelForSample(
            *impl_->view.playhead, width));

        SkPaint playheadPaint;
        playheadPaint.setColor(toSkColor(impl_->style.playheadColor));
        playheadPaint.setStrokeWidth(2.0f);
        canvas->drawLine(x + playheadX, y, x + playheadX, y + height, playheadPaint);
    }
#else
    (void)canvas; (void)x; (void)y; (void)width; (void)height;
#endif
}

bool WaveformEditor::handleEvent(const Event& event, float x, float y, float width, float height) {
    // Check if event is within bounds
    auto isInBounds = [&](float px, float py) {
        return px >= x && px < x + width && py >= y && py < y + height;
    };

    switch (event.type) {
        case Event::Type::MouseWheel: {
            float mouseX = event.wheel.mouseX;
            float mouseY = event.wheel.mouseY;
            if (!isInBounds(mouseX, mouseY)) return false;

            // Use dominant scroll direction to avoid accidental pan while zooming
            bool verticalDominant = std::abs(event.wheel.y) >= std::abs(event.wheel.x);

            if (verticalDominant && event.wheel.y != 0) {
                // Zoom - proportional to scroll amount for smooth trackpad zooming
                // Use exponential scaling: factor = e^(scroll * sensitivity)
                // Negate direction so scroll-up (fingers up) zooms in
                float sensitivity = 0.3f;
                float factor = std::exp(-event.wheel.y * sensitivity);

                double pivotSample = impl_->view.sampleAtPixel(mouseX - x, width);
                impl_->view.zoomAt(pivotSample, factor, impl_->data.totalSamples);
            } else if (!verticalDominant && event.wheel.x != 0) {
                // Horizontal scroll = pan
                double deltaSamples = event.wheel.x * impl_->view.samplesPerPixel(width) * 50.0;
                impl_->view.pan(deltaSamples, impl_->data.totalSamples);
            }

            return true;
        }

        case Event::Type::MouseButtonDown: {
            float mouseX = event.button.x;
            float mouseY = event.button.y;
            if (!isInBounds(mouseX, mouseY)) return false;

            impl_->lastMouseX = mouseX;
            impl_->lastMouseY = mouseY;

            if (event.button.button == 1) { // Left button
                // Record start position for click vs drag detection
                impl_->dragStartX = mouseX;
                impl_->dragStartY = mouseY;
                impl_->potentialClick = true;
                impl_->isSelecting = false;  // Not selecting until we detect drag

                uint64_t sample = static_cast<uint64_t>(impl_->view.sampleAtPixel(mouseX - x, width));
                impl_->selectionAnchor = sample;
            }
            // Middle-drag panning disabled while fixing scrolling
            // else if (event.button.button == 2) { // Middle button
            //     impl_->isDragging = true;
            // }

            return true;
        }

        case Event::Type::MouseButtonUp: {
            if (event.button.button == 1) {
                if (impl_->potentialClick) {
                    // This was a click, not a drag - set playhead
                    clearSelection();
                    setPlayhead(impl_->selectionAnchor);
                    if (impl_->clickCallback) {
                        impl_->clickCallback(impl_->selectionAnchor);
                    }
                } else if (impl_->isSelecting) {
                    // Finalize selection
                    impl_->isSelecting = false;
                    if (impl_->view.selection && impl_->selectionCallback) {
                        impl_->selectionCallback(impl_->view.selection);
                    }
                }
                impl_->potentialClick = false;
            } else if (event.button.button == 2) {
                impl_->isDragging = false;
            }
            return true;
        }

        case Event::Type::MouseMotion: {
            float mouseX = event.motion.x;
            float mouseY = event.motion.y;

            if (impl_->isDragging) {
                // Pan
                float deltaX = mouseX - impl_->lastMouseX;
                double deltaSamples = deltaX * impl_->view.samplesPerPixel(width);
                impl_->view.pan(deltaSamples, impl_->data.totalSamples);
            }

            // Check if we've exceeded the click threshold to start a drag/selection
            if (impl_->potentialClick &&
                (event.motion.state & MouseButton::Left) != MouseButton::None) {
                float dx = mouseX - impl_->dragStartX;
                float dy = mouseY - impl_->dragStartY;
                float distance = std::sqrt(dx * dx + dy * dy);

                if (distance >= impl_->CLICK_THRESHOLD) {
                    // Exceeded threshold - this is a drag, start selection
                    impl_->potentialClick = false;
                    impl_->isSelecting = true;
                    clearPlayhead();  // Clear playhead when starting selection
                    impl_->view.selection = {impl_->selectionAnchor, impl_->selectionAnchor};
                }
            }

            if (impl_->isSelecting) {
                // Update selection
                uint64_t sample = static_cast<uint64_t>(
                    std::max(0.0, impl_->view.sampleAtPixel(mouseX - x, width)));
                sample = std::min(sample, impl_->data.totalSamples);

                impl_->view.selection = {
                    std::min(impl_->selectionAnchor, sample),
                    std::max(impl_->selectionAnchor, sample)
                };
            }

            impl_->lastMouseX = mouseX;
            impl_->lastMouseY = mouseY;

            return impl_->isDragging || impl_->isSelecting;
        }

        case Event::Type::KeyDown: {
            switch (event.key.keycode) {
                case 1073741898: // SDLK_HOME
                    scrollTo(0);
                    return true;
                case 1073741901: // SDLK_END
                    scrollTo(impl_->data.totalSamples);
                    return true;
                case 61: // '=' / '+'
                case 1073741911: // SDLK_KP_PLUS
                    zoomIn();
                    return true;
                case 45: // '-'
                case 1073741910: // SDLK_KP_MINUS
                    zoomOut();
                    return true;
                case 102: // 'f'
                    zoomFit();
                    return true;
                case 115: // 's'
                    if (impl_->view.selection) {
                        zoomToSelection();
                        return true;
                    }
                    break;
            }
            break;
        }

        default:
            break;
    }

    return false;
}

void WaveformEditor::setStyle(const WaveformStyle& style) {
    impl_->style = style;
}

const WaveformStyle& WaveformEditor::style() const {
    return impl_->style;
}

void WaveformEditor::setChannelVisible(uint32_t channel, bool visible) {
    if (channel >= impl_->view.channelVisible.size()) {
        impl_->view.channelVisible.resize(channel + 1, true);
    }
    impl_->view.channelVisible[channel] = visible;
}

bool WaveformEditor::isChannelVisible(uint32_t channel) const {
    if (channel >= impl_->view.channelVisible.size()) return true;
    return impl_->view.channelVisible[channel];
}

void WaveformEditor::setSelectionCallback(SelectionCallback callback) {
    impl_->selectionCallback = std::move(callback);
}

void WaveformEditor::setPlayheadCallback(PlayheadCallback callback) {
    impl_->clickCallback = std::move(callback);
}

void WaveformEditor::setClickCallback(ClickCallback callback) {
    impl_->clickCallback = std::move(callback);
}

} // namespace mgfx
