#include "waveform_demo.h"
#include "mgfx_context.h"
#include "mgfx_window.h"
#include "mgfx_events.h"
#include <SDL3/SDL.h>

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
    , editor_(ctx)
    , player_(std::make_unique<mgfx::AudioPlayer>()) {

    // Suppress unused warning
    (void)ctx_;

    // Get native window handle for dialog context
    void* nativeHandle = nullptr;
    SDL_Window* sdlWindow = window->sdlWindow();
    if (sdlWindow) {
#ifdef __APPLE__
        nativeHandle = SDL_GetPointerProperty(
            SDL_GetWindowProperties(sdlWindow),
            SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,
            nullptr
        );
#elif defined(_WIN32)
        nativeHandle = SDL_GetPointerProperty(
            SDL_GetWindowProperties(sdlWindow),
            SDL_PROP_WINDOW_WIN32_HWND_POINTER,
            nullptr
        );
#elif defined(__linux__)
        nativeHandle = sdlWindow;  // dialogs belong to the SDL window on Linux
#endif
    }
    dialogContext_ = std::make_unique<mgfx::dialogs::DialogContext>(nativeHandle);

    // Set dialog context for popup menus (enables right-click menu on rulers)
    editor_.setDialogContext(dialogContext_.get());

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

    // Enable follow mode by default
    editor_.setFollowMode(true);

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

    // Playhead callback - seek audio when user clicks
    editor_.setPlayheadCallback([this](uint64_t sample) {
        if (player_->isLoaded() && editor_.sampleRate() > 0) {
            double seconds = static_cast<double>(sample) / editor_.sampleRate();
            player_->seek(static_cast<float>(seconds));
        }
    });

    // Sample callback - update position from audio thread
    player_->setSampleCallback([this](const float*, size_t, int) {
        if (editor_.sampleRate() > 0) {
            uint64_t sample = static_cast<uint64_t>(
                player_->position() * editor_.sampleRate());
            currentPlayheadSample_.store(sample, std::memory_order_relaxed);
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

        editor_.load(std::move(decoder), cachePath, [this, path](float progress) {
            char buf[256];
            snprintf(buf, sizeof(buf), "Building cache: %.0f%%", progress * 100.0f);
            statusMessage_ = buf;

            // When loading completes, set a sample decoder for sample-level rendering
            if (progress >= 1.0f) {
                try {
                    editor_.setSampleDecoder(std::make_unique<ChocDecoder>(path));
                } catch (...) {
                    // Ignore - sample-level rendering just won't work
                }
            }
        });

        // Also set sample decoder immediately if cache was already valid
        // (in that case, progress callback might not reach 1.0)
        try {
            editor_.setSampleDecoder(std::make_unique<ChocDecoder>(path));
        } catch (...) {
            // Ignore
        }

        // Load audio into player for playback
        if (!player_->loadAudio(path)) {
            // Not a fatal error - just won't have playback
            fprintf(stderr, "Warning: Could not load audio for playback: %s\n", path.c_str());
        }

    } catch (const std::exception& e) {
        statusMessage_ = std::string("Error: ") + e.what();
    }
}

void WaveformDemo::render(SkCanvas* canvas) {
#ifdef MGFX_HAS_GRAPHITE
    // Update playback state from audio thread
    updatePlaybackState();

    // Apply HiDPI scale transform for Retina displays.
    // Use effectiveScale() so Windows DPI virtualization (where the framebuffer
    // is already logical-sized) doesn't double-scale the whole canvas.
    float displayScale = window_->effectiveScale();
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

    // Right: playback state and zoom info
    if (editor_.isLoaded()) {
        const auto& view = editor_.view();
        double startSec = view.startSample / editor_.sampleRate();
        double endSec = view.endSample / editor_.sampleRate();

        // Build right-side status
        char buf[128];
        const char* playState = isPlaying_ ? "PLAY" : "STOP";
        const char* loopState = loopSelection_ ? " [L]" : "";
        snprintf(buf, sizeof(buf), "%s%s | %.3f - %.3f sec (%.1fx)",
                 playState, loopState,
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

        const char* helpText = "Space: Play/Pause | L: Loop | Scroll: Zoom | Drag: Select | Click: Set playhead";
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

    // Handle keyboard events for playback control
    if (event.type == mgfx::Event::Type::KeyDown) {
        switch (event.key.keycode) {
            case 32:  // SDLK_SPACE
                togglePlayback();
                return;
            case 108: // 'l' - toggle loop
                loopSelection_ = !loopSelection_;
                player_->setLooping(loopSelection_);
                return;
            case 102: // 'f' - toggle follow mode
                // Let editor handle 'f' for zoom fit, but could add shift+f for follow
                break;
        }
    }

    // Let editor handle other events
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

void WaveformDemo::togglePlayback() {
    if (!player_->isLoaded()) return;

    if (isPlaying_) {
        player_->stop();
        isPlaying_ = false;
    } else {
        uint64_t startSample = 0;
        if (auto sel = editor_.selection(); sel) {
            float startSec = static_cast<float>(sel->first) / editor_.sampleRate();
            startSample = sel->first;
            player_->seek(startSec);
        } else if (auto ph = editor_.playhead()) {
            float posSec = static_cast<float>(*ph) / editor_.sampleRate();
            startSample = *ph;
            player_->seek(posSec);
        }
        // Reset the playhead sample to avoid immediate stop detection
        currentPlayheadSample_.store(startSample, std::memory_order_relaxed);
        player_->play();
        isPlaying_ = true;
    }
}

void WaveformDemo::updatePlaybackState() {
    if (!player_->isLoaded() || !isPlaying_) return;

    bool wasPlaying = isPlaying_;
    isPlaying_ = player_->isPlaying();

    // Get current playhead position
    uint64_t sample = currentPlayheadSample_.load(std::memory_order_relaxed);

    // Handle selection boundary - only play within selection if one exists
    if (isPlaying_) {
        if (auto sel = editor_.selection(); sel && sample >= sel->second) {
            if (loopSelection_) {
                // Loop back to selection start
                float startSec = static_cast<float>(sel->first) / editor_.sampleRate();
                player_->seek(startSec);
                sample = sel->first;
            } else {
                // Stop at selection end, reset to left locator
                player_->stop();
                isPlaying_ = false;
                sample = sel->first;
            }
        }
    } else if (wasPlaying) {
        // Playback just stopped - reset to left locator if selection exists
        if (auto sel = editor_.selection(); sel) {
            sample = sel->first;
        }
    }

    // Update editor playhead (this may trigger follow mode scrolling)
    editor_.updatePlayhead(sample);
}
