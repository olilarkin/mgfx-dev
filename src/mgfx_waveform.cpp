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
// Lanczos Sinc Interpolation
// =============================================================================

// Normalized sinc function: sin(pi*t) / (pi*t)
static double sinc(double t) {
    if (std::abs(t) < 1e-10) return 1.0;
    double x = M_PI * t;
    return std::sin(x) / x;
}

// Lanczos kernel: sinc(t) * sinc(t/a) for |t| < a, else 0
static double lanczos(double t, int a) {
    if (std::abs(t) >= a) return 0.0;
    return sinc(t) * sinc(t / a);
}

// Lanczos interpolation at fractional position
// data: sample buffer, count: number of samples, pos: fractional position, radius: kernel radius (typically 3-6)
static double lanczosInterpolate(const float* data, size_t count, double pos, int radius = 6) {
    int i0 = static_cast<int>(std::floor(pos));
    double sum = 0.0;
    double sumWeights = 0.0;

    for (int i = i0 - radius + 1; i <= i0 + radius; ++i) {
        if (i >= 0 && i < static_cast<int>(count)) {
            double t = pos - i;
            double w = lanczos(t, radius);
            sum += data[i] * w;
            sumWeights += w;
        }
    }

    return sumWeights > 0.0 ? sum / sumWeights : 0.0;
}

// Threshold: above this samples-per-pixel, use vertical bars; below, use sinc interpolation
constexpr double BAR_PIXEL_BOUNDARY = 32.0;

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

    // Interaction state
    bool isDragging = false;
    bool isSelecting = false;
    float lastMouseX = 0;
    float lastMouseY = 0;
    uint64_t selectionAnchor = 0;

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
    impl_->cachePath.clear();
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

        // Calculate samples per pixel for this view
        double samplesPerPixel = impl_->view.samplesPerPixel(width);

        // Select LOD level and get mips
        auto [lodLevel, samplesPerMip] = impl_->view.selectLOD(width);
        if (lodLevel < impl_->data.channels[ch].lodLevels.size()) {
            std::vector<WaveformMip> mips;
            impl_->data.getMipsForRange(static_cast<uint32_t>(ch),
                                        static_cast<uint64_t>(impl_->view.startSample),
                                        static_cast<uint64_t>(impl_->view.endSample),
                                        lodLevel, mips);

            if (!mips.empty()) {
                float yCenter = channelY + channelHeight / 2.0f;
                // Scale to fill vertical space, normalized by peak value
                float peakValue = impl_->data.channels[ch].peakValue;
                float yScale = (channelHeight / 2.0f * 0.95f) / peakValue;

                SkPaint waveformPaint;
                waveformPaint.setColor(toSkColor(impl_->style.waveformColor));
                waveformPaint.setAntiAlias(true);

                SkPaint rmsPaint;
                rmsPaint.setColor(toSkColor(impl_->style.rmsColor));
                rmsPaint.setAntiAlias(true);

                if (samplesPerPixel > BAR_PIXEL_BOUNDARY) {
                    // =========================================================
                    // LOW ZOOM: Vertical bars from center outward (Cool Edit style)
                    // Each bar extends from center line to peak value
                    // =========================================================
                    float mipWidth = width / mips.size();

                    // Scale stroke width to fill the space - solid look
                    float strokeWidth = std::max(1.0f, mipWidth * 0.95f);

                    waveformPaint.setStyle(SkPaint::kStroke_Style);
                    waveformPaint.setStrokeWidth(strokeWidth);

                    for (size_t i = 0; i < mips.size(); ++i) {
                        float px = x + (i + 0.5f) * mipWidth;
                        // Draw from center to max (positive peak)
                        float yMax = yCenter - mips[i].max * yScale;
                        // Draw from center to min (negative peak)
                        float yMin = yCenter - mips[i].min * yScale;

                        // Single line from min to max covers both directions from center
                        canvas->drawLine(px, yMin, px, yMax, waveformPaint);
                    }

                    // Optional RMS overlay
                    if (impl_->style.showRMS) {
                        float rmsStrokeWidth = std::max(1.0f, strokeWidth * 0.5f);
                        rmsPaint.setStyle(SkPaint::kStroke_Style);
                        rmsPaint.setStrokeWidth(rmsStrokeWidth);

                        for (size_t i = 0; i < mips.size(); ++i) {
                            float px = x + (i + 0.5f) * mipWidth;
                            float yRmsTop = yCenter - mips[i].rms * yScale;
                            float yRmsBot = yCenter + mips[i].rms * yScale;
                            canvas->drawLine(px, yRmsTop, px, yRmsBot, rmsPaint);
                        }
                    }
                } else {
                    // =========================================================
                    // HIGH ZOOM: Connected line graph
                    // Use same LOD-selected mips but draw as connected lines
                    // =========================================================
                    waveformPaint.setStyle(SkPaint::kStroke_Style);
                    waveformPaint.setStrokeWidth(1.5f);

                    float mipWidth = width / mips.size();

                    SkPathBuilder pathBuilder;

                    // Draw as connected line using average of min/max
                    for (size_t i = 0; i < mips.size(); ++i) {
                        float px = x + (i + 0.5f) * mipWidth;
                        float avgValue = (mips[i].min + mips[i].max) / 2.0f;
                        float py = yCenter - avgValue * yScale;

                        if (i == 0) {
                            pathBuilder.moveTo(px, py);
                        } else {
                            pathBuilder.lineTo(px, py);
                        }
                    }

                    canvas->drawPath(pathBuilder.detach(), waveformPaint);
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

            if (event.wheel.y != 0) {
                // Zoom - proportional to scroll amount for smooth trackpad zooming
                // Use exponential scaling: factor = e^(scroll * sensitivity)
                // Negate direction so scroll-up (fingers up) zooms in
                float sensitivity = 0.3f;
                float factor = std::exp(-event.wheel.y * sensitivity);

                double pivotSample = impl_->view.sampleAtPixel(mouseX - x, width);
                impl_->view.zoomAt(pivotSample, factor, impl_->data.totalSamples);
            }

            if (event.wheel.x != 0) {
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
                // Start selection
                impl_->isSelecting = true;
                uint64_t sample = static_cast<uint64_t>(impl_->view.sampleAtPixel(mouseX - x, width));
                impl_->selectionAnchor = sample;
                impl_->view.selection = {sample, sample};
            } else if (event.button.button == 2) { // Middle button
                impl_->isDragging = true;
            }

            return true;
        }

        case Event::Type::MouseButtonUp: {
            if (event.button.button == 1 && impl_->isSelecting) {
                impl_->isSelecting = false;

                // If selection is very small, treat as click
                if (impl_->view.selection) {
                    uint64_t range = impl_->view.selection->second - impl_->view.selection->first;
                    if (range < 10) {
                        clearSelection();
                        if (impl_->clickCallback) {
                            impl_->clickCallback(impl_->selectionAnchor);
                        }
                    } else if (impl_->selectionCallback) {
                        impl_->selectionCallback(impl_->view.selection);
                    }
                }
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

void WaveformEditor::setClickCallback(ClickCallback callback) {
    impl_->clickCallback = std::move(callback);
}

} // namespace mgfx
