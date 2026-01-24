#include "waveform_demo.h"
#include "mgfx_context.h"
#include "mgfx_window.h"
#include "mgfx_events.h"

#ifdef MGFX_HAS_GRAPHITE
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "mgfx_fonts.h"
#endif

// CHOC audio file reader
#include "choc/audio/choc_AudioFileFormat_WAV.h"
#include "choc/audio/choc_AudioFileFormat_FLAC.h"
#include "choc/audio/choc_AudioFileFormat_Ogg.h"
#include "choc/audio/choc_AudioFileFormat_MP3.h"

#include <cstdio>
#include <algorithm>

// WaveformDecoder implementation using CHOC
class ChocDecoder : public mgfx::WaveformDecoder {
public:
    explicit ChocDecoder(const std::string& path) {
        // Create format list with common formats
        formatList_.addFormat<choc::audio::WAVAudioFileFormat<false>>();
        formatList_.addFormat<choc::audio::FLACAudioFileFormat<false>>();
        formatList_.addFormat<choc::audio::OggAudioFileFormat<false>>();
        formatList_.addFormat<choc::audio::MP3AudioFileFormat>();

        reader_ = formatList_.createReader(path);
        if (!reader_) {
            throw std::runtime_error("Failed to open audio file: " + path);
        }

        auto& props = reader_->getProperties();
        sampleRate_ = static_cast<uint32_t>(props.sampleRate);
        totalSamples_ = props.numFrames;
        channelCount_ = props.numChannels;
    }

    uint32_t sampleRate() const override { return sampleRate_; }
    uint64_t totalSamples() const override { return totalSamples_; }
    uint32_t channelCount() const override { return channelCount_; }

    uint64_t decode(uint64_t startSample, uint64_t count,
                    float* buffer, uint32_t channel) override {
        if (!reader_ || channel >= channelCount_) return 0;

        // Create a buffer to hold all channels
        choc::buffer::ChannelArrayBuffer<float> tempBuffer(channelCount_,
                                                            static_cast<choc::buffer::FrameCount>(count));

        // Read frames
        auto view = tempBuffer.getView();
        if (!reader_->readFrames(startSample, view)) {
            return 0;
        }

        // Extract the requested channel using getSample
        for (uint64_t i = 0; i < count; ++i) {
            buffer[i] = view.getSample(channel, static_cast<choc::buffer::FrameCount>(i));
        }

        return count;
    }

private:
    choc::audio::AudioFileFormatList formatList_;
    std::unique_ptr<choc::audio::AudioFileReader> reader_;
    uint32_t sampleRate_ = 0;
    uint64_t totalSamples_ = 0;
    uint32_t channelCount_ = 0;
};

WaveformDemo::WaveformDemo(mgfx::Context& ctx, mgfx::Window* window)
    : ctx_(ctx)
    , window_(window)
    , editor_(ctx) {

    // Suppress unused warning
    (void)ctx_;

    // Set up style (Cool Edit classic look)
    mgfx::WaveformStyle style;
    style.backgroundColor = 0xFF000000;     // Black
    style.waveformColor = 0xFF00FF00;       // Bright green
    style.rmsColor = 0xFF008800;            // Darker green
    style.selectionColor = 0x4000FF00;      // Green overlay
    style.playheadColor = 0xFFFF4444;       // Red
    style.gridColor = 0x20FFFFFF;
    style.showGrid = true;
    style.showRMS = false;                  // Classic look without RMS

    editor_.setStyle(style);

    // Set up callbacks
    editor_.setSelectionCallback([this](auto selection) {
        if (selection) {
            double startSec = static_cast<double>(selection->first) / editor_.sampleRate();
            double endSec = static_cast<double>(selection->second) / editor_.sampleRate();
            char buf[256];
            snprintf(buf, sizeof(buf), "Selection: %.3f - %.3f sec", startSec, endSec);
            statusMessage_ = buf;
        } else {
            statusMessage_.clear();
        }
    });

    statusMessage_ = "Pass audio file path as argument, or drag and drop";
}

WaveformDemo::~WaveformDemo() = default;

void WaveformDemo::loadFile(const std::string& path) {
    try {
        auto decoder = std::make_unique<ChocDecoder>(path);

        // Cache file next to source file
        std::string cachePath = path + ".mgfx_wave";

        currentFilePath_ = path;

        char buf[256];
        snprintf(buf, sizeof(buf), "Loading: %s", path.c_str());
        statusMessage_ = buf;

        editor_.load(std::move(decoder), cachePath, [this](float progress) {
            char buf[256];
            snprintf(buf, sizeof(buf), "Building cache: %.0f%%", progress * 100.0f);
            statusMessage_ = buf;
        });

    } catch (const std::exception& e) {
        statusMessage_ = std::string("Error: ") + e.what();
    }
}

void WaveformDemo::render(SkCanvas* canvas) {
#ifdef MGFX_HAS_GRAPHITE
    // Apply HiDPI scale transform for Retina displays
    float displayScale = window_->displayScale();
    canvas->save();
    canvas->scale(displayScale, displayScale);

    float w = static_cast<float>(window_->width());
    float h = static_cast<float>(window_->height());

    // Render waveform (full height)
    editor_.render(canvas, 0, 0, w, h);

    // Draw semi-transparent status overlay at bottom
    float overlayHeight = 24.0f;
    SkPaint overlayBg;
    overlayBg.setColor(SkColorSetARGB(180, 0, 0, 0));
    canvas->drawRect(SkRect::MakeXYWH(0, h - overlayHeight, w, overlayHeight), overlayBg);

    // Status text with proper font (use mgfx::getFontManager for D.R.Y.)
    auto fontMgr = mgfx::getFontManager();
    SkFont font(fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal()), 13);

    SkPaint textPaint;
    textPaint.setColor(SK_ColorWHITE);
    textPaint.setAntiAlias(true);

    float textY = h - 7.0f;

    // Left: file info
    if (editor_.isLoaded()) {
        char buf[256];
        snprintf(buf, sizeof(buf), "%s | %u Hz | %u ch | %.1f sec",
                 currentFilePath_.c_str(),
                 editor_.sampleRate(),
                 editor_.channelCount(),
                 editor_.durationSeconds());
        canvas->drawString(buf, 8, textY, font, textPaint);
    } else if (editor_.isBuilding() || !statusMessage_.empty()) {
        canvas->drawString(statusMessage_.c_str(), 8, textY, font, textPaint);
    }

    // Right: zoom info
    if (editor_.isLoaded()) {
        const auto& view = editor_.view();
        double startSec = view.startSample / editor_.sampleRate();
        double endSec = view.endSample / editor_.sampleRate();

        char buf[128];
        snprintf(buf, sizeof(buf), "%.3f - %.3f sec (%.1fx)",
                 startSec, endSec,
                 editor_.durationSeconds() / (endSec - startSec));

        float textWidth = font.measureText(buf, strlen(buf), SkTextEncoding::kUTF8);
        canvas->drawString(buf, w - textWidth - 8, textY, font, textPaint);
    }

    // Draw help text if no file loaded
    if (!editor_.isLoaded() && !editor_.isBuilding()) {
        SkPaint helpPaint;
        helpPaint.setColor(SkColorSetARGB(128, 255, 255, 255));
        helpPaint.setAntiAlias(true);

        SkFont helpFont;
        helpFont.setSize(16);

        const char* helpText = "Scroll: Zoom | Middle-drag: Pan | Left-drag: Select | F: Fit | S: Zoom to selection";
        float textWidth = helpFont.measureText(helpText, strlen(helpText), SkTextEncoding::kUTF8);
        canvas->drawString(helpText, (w - textWidth) / 2, h / 2 + 40, helpFont, helpPaint);
    }

    // Restore HiDPI scale
    canvas->restore();
#else
    (void)canvas;
#endif
}

void WaveformDemo::handleEvent(const mgfx::Event& event) {
    float w = static_cast<float>(window_->width());
    float h = static_cast<float>(window_->height());

    // Let editor handle first
    // Note: SDL3 reports mouse coordinates in logical coordinates, matching window_->width()/height()
    if (editor_.handleEvent(event, 0, 0, w, h)) {
        return;
    }

    // Handle file drops
    if (event.type == mgfx::Event::Type::DropFile) {
        if (event.drop.data != nullptr) {
            loadFile(event.drop.data);
        }
    }
}
