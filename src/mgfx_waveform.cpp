#define _USE_MATH_DEFINES
#include <cmath>

#include "mgfx_waveform.h"
#include "mgfx_waveform_cache.h"
#include "mgfx_waveform_render.h"
#include "mgfx_context.h"
#include "mgfx_events.h"
#include "mgfx_dialogs.h"

#ifdef MGFX_HAS_GRAPHITE
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkImage.h"
#include "include/gpu/graphite/Recorder.h"
#include "mgfx_graphite.h"
#include "mgfx_fonts.h"
#endif

#include <chrono>

namespace mgfx {

namespace {
// The editor requests aligned chunks through its existing sample decoder and
// LRU. A raw cache can supply these after the build decoder has been released.
class CachedSamples final : public WaveformDecoder {
public:
    CachedSamples(WaveformCache& cache, const std::string& path, const WaveformDecoder& source)
        : cache_(cache), path_(path), rate_(source.sampleRate()),
          channels_(source.channelCount()), frames_(source.totalSamples()) {}

    uint32_t sampleRate() const override { return rate_; }
    uint32_t channelCount() const override { return channels_; }
    uint64_t totalSamples() const override { return frames_; }

    uint64_t decode(uint64_t start, uint64_t count, float* buffer, uint32_t channel) override {
        uint64_t copied = 0;
        while (copied < count && start < frames_) {
            WaveformChunk chunk;
            if (!cache_.loadChunk(path_, channel, start / WaveformConfig::CHUNK_SIZE, chunk).success)
                break;
            const auto offset = start - chunk.startSample;
            if (offset >= chunk.samples.size()) break;
            const auto n = std::min<uint64_t>(count - copied, chunk.samples.size() - offset);
            std::copy_n(chunk.samples.data() + offset, n, buffer + copied);
            copied += n;
            start += n;
        }
        return copied;
    }

private:
    WaveformCache& cache_;
    std::string path_;
    uint32_t rate_, channels_;
    uint64_t frames_;
};
} // namespace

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

// Calculate appropriate tick interval for time ruler
static double calculateTimeTickInterval(double visibleDuration, float widthPixels) {
    // Target: roughly one label every 80-100 pixels
    double targetTicks = widthPixels / 90.0;
    double rawInterval = visibleDuration / targetTicks;

    // Round to nice values: 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10...
    const double niceValues[] = {
        0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5,
        1, 2, 5, 10, 20, 30, 60, 120, 300, 600
    };
    for (double nice : niceValues) {
        if (nice >= rawInterval) return nice;
    }
    return 600.0;  // Max 10 minute intervals
}

// Format time for display based on selected format
static void formatTime(double seconds, double sampleRate, TimeFormat format,
                       char* buf, size_t bufSize) {
    switch (format) {
        case TimeFormat::Seconds:
            if (seconds < 1.0) {
                snprintf(buf, bufSize, "%.3f", seconds);
            } else if (seconds < 60.0) {
                snprintf(buf, bufSize, "%.2f", seconds);
            } else {
                snprintf(buf, bufSize, "%.1f", seconds);
            }
            break;
        case TimeFormat::Milliseconds:
            snprintf(buf, bufSize, "%dms", static_cast<int>(seconds * 1000));
            break;
        case TimeFormat::Samples:
            snprintf(buf, bufSize, "%llu", static_cast<unsigned long long>(seconds * sampleRate));
            break;
        case TimeFormat::HMS: {
            int mins = static_cast<int>(seconds) / 60;
            double secs = seconds - mins * 60;
            snprintf(buf, bufSize, "%d:%05.2f", mins, secs);
            break;
        }
    }
}

struct WaveformEditor::Impl {
    Context& ctx;
    WaveformData data;
    WaveformView view;
    WaveformStyle style;
    WaveformCache cache;
    std::unique_ptr<WaveformRenderer> renderer;
    WaveformChunkCache chunkCache;

    // Each load owns its queued work. The queue holds only weak references,
    // so cancelling also releases unpublished data when the context is idle.
    struct Load {
        Impl* editor;
        std::function<void(float)> progress;
        WaveformData result;
    };
    std::shared_ptr<Load> loading;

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

    // dB scale gain adjustment
    bool isDraggingGain = false;
    float gainDragStartY = 0;
    float gainDragStartValue = 1.0f;

    // Follow mode
    bool followMode = false;

    // Callbacks
    SelectionCallback selectionCallback;
    ClickCallback clickCallback;

    // Dialog context for popup menus (optional)
    dialogs::DialogContext* dialogContext = nullptr;

    // Timing for animation
    std::chrono::steady_clock::time_point lastFrameTime;

    void publish(WaveformData loaded) {
        data = std::move(loaded);
        view.channelVisible.resize(data.channels.size(), true);
        view.zoomFit(data.totalSamples);
        view.startSample = view.targetStartSample;
        view.endSample = view.targetEndSample;
        view.zoomProgress = 1.0f;
        renderer->initialize();
    }

    void cancelLoad() {
        cache.cancelAndWait();
        if (loading) loading->editor = nullptr;
        loading.reset();
    }

    ~Impl() { cancelLoad(); }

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

    if (!decoder) return;

    if (decoder->cacheRawSamples())
        impl_->sampleDecoder = std::make_unique<CachedSamples>(impl_->cache, cachePath, *decoder);

    WaveformData cached;
    if (impl_->cache.isCacheValidFor(cachePath, *decoder) &&
        impl_->cache.loadFromFile(cachePath, cached).success) {
        impl_->publish(std::move(cached));
        return;
    }

    auto load = std::make_shared<Impl::Load>();
    load->editor = impl_.get();
    load->progress = std::move(onProgress);
    std::weak_ptr<Impl::Load> weak = load;
    auto* context = &impl_->ctx;

    impl_->cache.buildFromDecoderAsync(
        std::move(decoder), cachePath,
        [weak, context, lastPercent = 0](float progress) mutable {
            // Decoding can report millions of blocks. Bound queued notifications
            // and deliver 100% only after the editor has published the data.
            int percent = static_cast<int>(progress * 100);
            if (percent <= lastPercent || percent >= 100) return;
            lastPercent = percent;
            context->postUpdate([weak, progress] {
                auto pending = weak.lock();
                if (pending && pending->editor && pending->progress) pending->progress(progress);
            });
        },
        [weak, context](CacheResult result, WaveformData data) {
            if (auto pending = weak.lock()) pending->result = std::move(data);
            context->postUpdate([weak, success = result.success] {
                auto pending = weak.lock();
                if (!pending || !pending->editor) return;
                auto& editor = *pending->editor;
                pending->editor = nullptr;
                editor.loading.reset();
                if (!success) return;
                editor.publish(std::move(pending->result));
                // The callback may unload, replace or destroy the editor.
                if (pending->progress) pending->progress(1.0f);
            });
        });
    impl_->loading = std::move(load);
}

void WaveformEditor::unload() {
    impl_->cancelLoad();
    impl_->data = WaveformData{};
    impl_->view = WaveformView{};
    impl_->chunkCache.clear();
    impl_->sampleDecoder.reset();
}

void WaveformEditor::setSampleDecoder(std::unique_ptr<WaveformDecoder> decoder) {
    impl_->sampleDecoder = std::move(decoder);
}

bool WaveformEditor::isLoaded() const {
    return impl_->data.isLoaded();
}

bool WaveformEditor::isBuilding() const {
    return impl_->loading != nullptr;
}

float WaveformEditor::buildProgress() const {
    if (!isBuilding()) return isLoaded() ? 1.0f : 0.0f;
    return std::min(0.99f, impl_->cache.buildProgress());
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

// Render time ruler at top of waveform area
static void renderTimeRuler(SkCanvas* canvas, const WaveformStyle& style,
                            const WaveformView& view, const WaveformData& data,
                            float x, float y, float width, float height, float waveWidth) {
    // Background
    SkPaint bgPaint;
    bgPaint.setColor(toSkColor(style.rulerBackgroundColor));
    canvas->drawRect(SkRect::MakeXYWH(x, y, width, height), bgPaint);

    // Setup font
    auto fontMgr = mgfx::getFontManager();
    SkFont font(fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal()),
                style.rulerFontSize);

    SkPaint textPaint;
    textPaint.setColor(toSkColor(style.rulerTextColor));
    textPaint.setAntiAlias(true);

    SkPaint tickPaint;
    tickPaint.setColor(toSkColor(style.rulerTickColor));

    // Calculate appropriate tick interval based on zoom
    double visibleDuration = (view.endSample - view.startSample) / data.sampleRate;
    double tickInterval = calculateTimeTickInterval(visibleDuration, waveWidth);

    // Draw ticks and labels
    double startTime = view.startSample / data.sampleRate;
    double endTime = view.endSample / data.sampleRate;
    double firstTick = std::ceil(startTime / tickInterval) * tickInterval;

    for (double t = firstTick; t <= endTime; t += tickInterval) {
        double sample = t * data.sampleRate;
        float px = x + static_cast<float>(view.pixelForSample(sample, waveWidth));

        // Major tick
        canvas->drawLine(px, y + height - 6, px, y + height, tickPaint);

        // Label
        char buf[32];
        formatTime(t, data.sampleRate, style.timeFormat, buf, sizeof(buf));
        SkRect textBounds;
        font.measureText(buf, strlen(buf), SkTextEncoding::kUTF8, &textBounds);
        float textWidth = textBounds.width();
        canvas->drawString(buf, px - textWidth / 2, y + height - 8, font, textPaint);
    }
}

// Render dB scale on right side of waveform area
static void renderDbScale(SkCanvas* canvas, const WaveformStyle& style,
                          float x, float y, float width, float height) {
    (void)width;  // Reserved for future use

    // Background
    SkPaint bgPaint;
    bgPaint.setColor(toSkColor(style.rulerBackgroundColor));
    canvas->drawRect(SkRect::MakeXYWH(x, y, style.dbScaleWidth, height), bgPaint);

    // Setup font and paints
    auto fontMgr = mgfx::getFontManager();
    SkFont font(fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal()),
                style.rulerFontSize);

    SkPaint textPaint;
    textPaint.setColor(toSkColor(style.rulerTextColor));
    textPaint.setAntiAlias(true);

    SkPaint tickPaint;
    tickPaint.setColor(toSkColor(style.rulerTickColor));

    float yCenter = y + height / 2.0f;
    float yScale = height / 2.0f * 0.95f;  // Match waveform scaling

    // dB values to display (Adobe-style spacing)
    const float dbValues[] = {0, -3, -6, -12, -18, -24};

    for (float db : dbValues) {
        // Convert dB to linear amplitude: amplitude = 10^(dB/20)
        float amplitude = (db == 0) ? 1.0f : std::pow(10.0f, db / 20.0f);

        // Draw on both sides (positive and negative)
        for (int sign : {1, -1}) {
            float py = yCenter - sign * amplitude * yScale;

            // Tick mark
            canvas->drawLine(x, py, x + 4, py, tickPaint);

            // Label on both sides
            char buf[16];
            if (db == 0) {
                snprintf(buf, sizeof(buf), "0");
            } else {
                snprintf(buf, sizeof(buf), "%d", static_cast<int>(db));
            }
            canvas->drawString(buf, x + 6, py + 4, font, textPaint);
        }
    }

    // Draw -∞ at center line (silence point)
    canvas->drawLine(x, yCenter, x + 4, yCenter, tickPaint);
    canvas->drawString("-\xE2\x88\x9E", x + 6, yCenter + 4, font, textPaint);  // UTF-8 for ∞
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

    // Calculate ruler offsets
    float rulerTop = impl_->style.showTimeRuler ? impl_->style.timeRulerHeight : 0;
    float rulerRight = impl_->style.showDbScale ? impl_->style.dbScaleWidth : 0;

    // Waveform area (excluding rulers)
    float waveX = x;
    float waveY = y + rulerTop;
    float waveW = width - rulerRight;
    float waveH = height - rulerTop;

    // Update timing
    auto now = std::chrono::steady_clock::now();
    float deltaSeconds = std::chrono::duration<float>(now - impl_->lastFrameTime).count();
    impl_->lastFrameTime = now;

    // Update animation
    impl_->view.updateAnimation(deltaSeconds);

    // Render waveform to offscreen texture
    impl_->renderer->render(impl_->data, impl_->view, impl_->style, waveW, waveH);

    // Get rendered image and draw to canvas
    // Note: This requires access to the Graphite recorder
    // For now, we'll do software fallback rendering

    // Draw background for entire area
    SkPaint bgPaint;
    bgPaint.setColor(toSkColor(impl_->style.backgroundColor));
    canvas->drawRect(SkRect::MakeXYWH(x, y, width, height), bgPaint);

    // Draw rulers first (background)
    if (impl_->style.showTimeRuler) {
        renderTimeRuler(canvas, impl_->style, impl_->view, impl_->data,
                        x, y, width, rulerTop, waveW);
    }
    if (impl_->style.showDbScale) {
        renderDbScale(canvas, impl_->style, x + waveW, waveY, rulerRight, waveH);
    }

    // Draw vertical grid lines aligned with time ruler ticks
    if (impl_->style.showGridLines && impl_->style.showTimeRuler) {
        SkPaint gridPaint;
        gridPaint.setColor(toSkColor(impl_->style.gridLineColor));
        gridPaint.setStrokeWidth(1.0f);
        gridPaint.setAntiAlias(false);  // Crisp 1px lines

        // Use same tick interval calculation as time ruler
        double visibleDuration = (impl_->view.endSample - impl_->view.startSample)
                               / impl_->data.sampleRate;
        double tickInterval = calculateTimeTickInterval(visibleDuration, waveW);

        double startTime = impl_->view.startSample / impl_->data.sampleRate;
        double endTime = impl_->view.endSample / impl_->data.sampleRate;
        double firstTick = std::ceil(startTime / tickInterval) * tickInterval;

        for (double t = firstTick; t <= endTime; t += tickInterval) {
            double sample = t * impl_->data.sampleRate;
            float px = waveX + static_cast<float>(impl_->view.pixelForSample(sample, waveW));
            canvas->drawLine(px, waveY, px, waveY + waveH, gridPaint);
        }
    }

    // Calculate channel layout
    uint32_t visibleChannels = 0;
    for (size_t i = 0; i < impl_->data.channels.size(); ++i) {
        if (impl_->view.channelVisible.empty() || impl_->view.channelVisible[i]) {
            ++visibleChannels;
        }
    }
    if (visibleChannels == 0) visibleChannels = static_cast<uint32_t>(impl_->data.channels.size());

    float totalSpacing = impl_->style.channelSpacing * (visibleChannels - 1);
    float channelHeight = (waveH - totalSpacing) / visibleChannels;
    float channelY = waveY;

    // Draw waveform using Skia (software fallback)
    for (size_t ch = 0; ch < impl_->data.channels.size(); ++ch) {
        if (!impl_->view.channelVisible.empty() && !impl_->view.channelVisible[ch]) continue;

        // Draw zero line
        if (impl_->style.showGrid) {
            SkPaint gridPaint;
            gridPaint.setColor(toSkColor(impl_->style.gridColor));
            gridPaint.setStrokeWidth(1.0f);
            float zeroY = channelY + channelHeight / 2.0f;
            canvas->drawLine(waveX, zeroY, waveX + waveW, zeroY, gridPaint);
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
                // Apply visual gain for amplitude zoom (display only)
                float peakValue = impl_->data.channels[ch].peakValue;
                float yScale = (channelHeight / 2.0f * 0.95f) / peakValue * impl_->view.visualGain;

                float mipWidth = waveW / mips.size();

                // Calculate samples per pixel for mode selection
                double samplesPerPixel = impl_->view.samplesPerPixel(waveW);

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
                        int totalPoints = static_cast<int>(waveW * pointsPerPixel);

                        for (int p = 0; p <= totalPoints; ++p) {
                            float px = waveX + (p / static_cast<float>(pointsPerPixel));

                            // Map pixel to sample position
                            double samplePos = impl_->view.sampleAtPixel(
                                p / static_cast<double>(pointsPerPixel), waveW);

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
                        double pixelsPerSample = waveW / (impl_->view.endSample - impl_->view.startSample);
                        float dotRadius = std::min(4.0f, static_cast<float>(pixelsPerSample * 0.2));
                        dotRadius = std::max(2.0f, dotRadius);

                        // Draw dots for visible samples
                        for (uint64_t sampleIdx = viewStart; sampleIdx <= viewEnd; ++sampleIdx) {
                            double px = waveX + impl_->view.pixelForSample(sampleIdx, waveW);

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

                        for (int col = 0; col <= static_cast<int>(waveW); ++col) {
                            double colStartSample = impl_->view.sampleAtPixel(col, waveW);
                            double colEndSample = impl_->view.sampleAtPixel(col + 1, waveW);
                            double colRange = colEndSample - colStartSample;
                            float px = waveX + col;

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
                        float px = waveX + (i + 0.5f) * mipWidth;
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
                            float px = waveX + (i + 0.5f) * mipWidth;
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

    // Draw selection overlay (clipped to waveform area)
    if (impl_->view.selection) {
        canvas->save();
        canvas->clipRect(SkRect::MakeXYWH(waveX, waveY, waveW, waveH));

        float selStartX = static_cast<float>(impl_->view.pixelForSample(
            impl_->view.selection->first, waveW));
        float selEndX = static_cast<float>(impl_->view.pixelForSample(
            impl_->view.selection->second, waveW));

        SkPaint selPaint;
        selPaint.setColor(toSkColor(impl_->style.selectionColor));
        canvas->drawRect(SkRect::MakeXYWH(waveX + selStartX, waveY, selEndX - selStartX, waveH), selPaint);

        // Selection handles (vertical lines with arrow indicators at top)
        SkPaint handlePaint;
        handlePaint.setColor(toSkColor(impl_->style.waveformColor));
        handlePaint.setAntiAlias(true);
        float handleWidth = impl_->style.selectionHandleWidth;

        // Left handle - vertical line
        canvas->drawRect(SkRect::MakeXYWH(waveX + selStartX - handleWidth/2, waveY, handleWidth, waveH), handlePaint);

        // Right handle - vertical line
        canvas->drawRect(SkRect::MakeXYWH(waveX + selEndX - handleWidth/2, waveY, handleWidth, waveH), handlePaint);

        // Marker dimensions - triangular flags pointing down, overlapping ruler
        float markerHeight = 10.0f;
        float markerWidth = 8.0f;
        float rulerOverlap = 4.0f;  // How far into the ruler the marker extends

        // Left handle marker (downward-pointing triangle)
        {
            SkPathBuilder markerPath;
            float mx = waveX + selStartX;
            float my = waveY - rulerOverlap;  // Start above waveform area (in ruler)
            markerPath.moveTo(mx - markerWidth/2, my);              // Top-left
            markerPath.lineTo(mx + markerWidth/2, my);              // Top-right
            markerPath.lineTo(mx, my + markerHeight);               // Bottom point
            markerPath.close();
            canvas->drawPath(markerPath.detach(), handlePaint);
        }

        // Right handle marker (downward-pointing triangle)
        {
            SkPathBuilder markerPath;
            float mx = waveX + selEndX;
            float my = waveY - rulerOverlap;  // Start above waveform area (in ruler)
            markerPath.moveTo(mx - markerWidth/2, my);              // Top-left
            markerPath.lineTo(mx + markerWidth/2, my);              // Top-right
            markerPath.lineTo(mx, my + markerHeight);               // Bottom point
            markerPath.close();
            canvas->drawPath(markerPath.detach(), handlePaint);
        }

        canvas->restore();
    }

    // Draw playhead
    if (impl_->view.playhead) {
        float playheadX = static_cast<float>(impl_->view.pixelForSample(
            *impl_->view.playhead, waveW));

        SkPaint playheadPaint;
        playheadPaint.setColor(toSkColor(impl_->style.playheadColor));
        playheadPaint.setStrokeWidth(2.0f);
        canvas->drawLine(waveX + playheadX, waveY, waveX + playheadX, waveY + waveH, playheadPaint);
    }
#else
    (void)canvas; (void)x; (void)y; (void)width; (void)height;
#endif
}

bool WaveformEditor::handleEvent(const Event& event, float x, float y, float width, float height) {
    // Calculate ruler offsets for waveform area
    float rulerTop = impl_->style.showTimeRuler ? impl_->style.timeRulerHeight : 0;
    float rulerRight = impl_->style.showDbScale ? impl_->style.dbScaleWidth : 0;

    // Waveform area bounds
    float waveX = x;
    float waveY = y + rulerTop;
    float waveW = width - rulerRight;
    float waveH = height - rulerTop;

    // Check if event is within waveform bounds
    auto isInWaveformBounds = [&](float px, float py) {
        return px >= waveX && px < waveX + waveW && py >= waveY && py < waveY + waveH;
    };

    switch (event.type) {
        case Event::Type::MouseWheel: {
            float mouseX = event.wheel.mouseX;
            float mouseY = event.wheel.mouseY;
            if (!isInWaveformBounds(mouseX, mouseY)) return false;

            // Use dominant scroll direction to avoid accidental pan while zooming
            bool verticalDominant = std::abs(event.wheel.y) >= std::abs(event.wheel.x);

            if (verticalDominant && event.wheel.y != 0) {
                // Zoom - proportional to scroll amount for smooth trackpad zooming
                // Use exponential scaling: factor = e^(scroll * sensitivity)
                // Negate direction so scroll-up (fingers up) zooms in
                float sensitivity = 0.3f;
                float factor = std::exp(-event.wheel.y * sensitivity);

                double pivotSample = impl_->view.sampleAtPixel(mouseX - waveX, waveW);
                impl_->view.zoomAt(pivotSample, factor, impl_->data.totalSamples);
            } else if (!verticalDominant && event.wheel.x != 0) {
                // Horizontal scroll = pan
                double deltaSamples = event.wheel.x * impl_->view.samplesPerPixel(waveW) * 50.0;
                impl_->view.pan(deltaSamples, impl_->data.totalSamples);
            }

            return true;
        }

        case Event::Type::MouseButtonDown: {
            float mouseX = event.button.x;
            float mouseY = event.button.y;

            // Check for right-click on time ruler (for format menu)
            if (event.button.button == 3) {  // Right-click
                bool inTimeRuler = impl_->style.showTimeRuler &&
                                   mouseX >= x && mouseX < x + width &&
                                   mouseY >= y && mouseY < y + rulerTop;
                if (inTimeRuler && impl_->dialogContext) {
                    // Show time format popup menu
                    using namespace mgfx::dialogs;

                    auto menu = PopupMenuBuilder("Time Format")
                        .item("Seconds (0.500)", static_cast<int>(TimeFormat::Seconds))
                        .item("Milliseconds (500ms)", static_cast<int>(TimeFormat::Milliseconds))
                        .item("Samples (22050)", static_cast<int>(TimeFormat::Samples))
                        .item("H:M:S (0:00.50)", static_cast<int>(TimeFormat::HMS))
                        .build();

                    // Mark current selection
                    menu->setRadioCheckedByTag(static_cast<int>(impl_->style.timeFormat));

                    auto selection = impl_->dialogContext->showPopupMenu(*menu, mouseX, mouseY);
                    if (selection.hasSelection()) {
                        impl_->style.timeFormat = static_cast<TimeFormat>(selection.tag);
                    }
                    return true;
                }
            }

            // Check for left-click on dB scale area (for gain adjustment)
            if (event.button.button == 1 && impl_->style.showDbScale) {
                bool inDbScale = mouseX >= x + waveW && mouseX < x + width &&
                                 mouseY >= waveY && mouseY < waveY + waveH;
                if (inDbScale) {
                    impl_->isDraggingGain = true;
                    impl_->gainDragStartY = mouseY;
                    impl_->gainDragStartValue = impl_->view.visualGain;
                    return true;
                }
            }

            if (!isInWaveformBounds(mouseX, mouseY)) return false;

            impl_->lastMouseX = mouseX;
            impl_->lastMouseY = mouseY;

            if (event.button.button == 1) { // Left button
                // Record start position for click vs drag detection
                impl_->dragStartX = mouseX;
                impl_->dragStartY = mouseY;
                impl_->potentialClick = true;
                impl_->isSelecting = false;  // Not selecting until we detect drag

                uint64_t sample = static_cast<uint64_t>(impl_->view.sampleAtPixel(mouseX - waveX, waveW));
                impl_->selectionAnchor = sample;

                // Immediately set playhead on mouse down
                clearSelection();
                setPlayhead(sample);
                if (impl_->clickCallback) {
                    impl_->clickCallback(sample);
                }
            }
            // Middle-drag panning disabled while fixing scrolling
            // else if (event.button.button == 2) { // Middle button
            //     impl_->isDragging = true;
            // }

            return true;
        }

        case Event::Type::MouseButtonUp: {
            if (event.button.button == 1) {
                // Stop gain dragging
                if (impl_->isDraggingGain) {
                    impl_->isDraggingGain = false;
                    return true;
                }

                if (impl_->isSelecting) {
                    // Finalize selection - move playhead to selection start
                    impl_->isSelecting = false;
                    if (impl_->view.selection) {
                        setPlayhead(impl_->view.selection->first);
                        if (impl_->clickCallback) {
                            impl_->clickCallback(impl_->view.selection->first);
                        }
                        if (impl_->selectionCallback) {
                            impl_->selectionCallback(impl_->view.selection);
                        }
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

            // Handle gain adjustment drag on dB scale
            if (impl_->isDraggingGain) {
                // Drag up = increase gain, drag down = decrease gain
                // Use exponential scaling for natural feel
                float deltaY = impl_->gainDragStartY - mouseY;  // Positive when dragging up
                float sensitivity = 0.01f;  // Adjust for desired responsiveness
                float factor = std::exp(deltaY * sensitivity);
                impl_->view.visualGain = std::clamp(impl_->gainDragStartValue * factor, 0.1f, 100.0f);
                return true;
            }

            if (impl_->isDragging) {
                // Pan
                float deltaX = mouseX - impl_->lastMouseX;
                double deltaSamples = deltaX * impl_->view.samplesPerPixel(waveW);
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
                    std::max(0.0, impl_->view.sampleAtPixel(mouseX - waveX, waveW)));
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

void WaveformEditor::setDialogContext(dialogs::DialogContext* ctx) {
    impl_->dialogContext = ctx;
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
