#pragma once

#include "mgfx_types.h"
#include "mgfx_waveform_data.h"
#include <memory>
#include <functional>
#include <string>

namespace mgfx {

class Context;
struct Event;

namespace dialogs { class DialogContext; }

// Time display format for ruler
enum class TimeFormat {
    Seconds,      // 0.500 (default)
    Milliseconds, // 500ms
    Samples,      // 22050
    HMS           // 0:00.50
};

// User-provided audio decoder interface
// Implement this to provide audio samples to the waveform editor
class WaveformDecoder {
public:
    virtual ~WaveformDecoder() = default;

    // Basic info
    virtual uint32_t sampleRate() const = 0;
    virtual uint64_t totalSamples() const = 0;
    virtual uint32_t channelCount() const = 0;

    // Stable revision for this cache path. Change it when samples or colors change.
    // Zero disables reuse when the decoder cannot identify its content cheaply.
    virtual uint64_t cacheRevision() const { return 0; }

    // Opt in to a second decode pass and uncompressed on-disk samples for
    // sample-level display without a second live decoder. Peak-only files
    // remain the default. Keep the cache file available while viewing it.
    virtual bool cacheRawSamples() const { return false; }

    // Decode samples into buffer
    // Returns number of samples actually decoded
    virtual uint64_t decode(uint64_t startSample, uint64_t count,
                            float* buffer, uint32_t channel) = 0;

    // Optional: get per-sample colors (default = no colors)
    // Colors are RGB565 packed values
    virtual bool hasColors() const { return false; }
    virtual void getColors(uint64_t startSample, uint64_t count,
                           SampleColor* buffer, uint32_t channel) {
        (void)startSample; (void)count; (void)buffer; (void)channel;
    }
};

// Waveform editor appearance settings
struct WaveformStyle {
    uint32_t backgroundColor = 0xFF000000;    // Black (Cool Edit style)
    uint32_t waveformColor = 0xFF00FF00;      // Bright green (Cool Edit style)
    uint32_t rmsColor = 0xFF008800;           // Darker green
    uint32_t selectionColor = 0x4000FF00;     // Semi-transparent green
    uint32_t playheadColor = 0xFFFF4444;      // Red
    uint32_t gridColor = 0x30FFFFFF;          // Semi-transparent white
    uint32_t cursorColor = 0xFFFFFFFF;        // White
    uint32_t textColor = 0xFFCCCCCC;          // Light gray

    float channelSpacing = 4.0f;              // Pixels between channels
    float waveformLineWidth = 1.0f;           // Line width at sample level
    float selectionHandleWidth = 2.0f;        // Width of selection drag handles
    bool showGrid = true;
    bool showTimeRuler = true;
    bool showChannelLabels = true;
    bool showRMS = false;                     // Show RMS overlay (disabled for classic look)

    // Ruler settings
    bool showDbScale = true;                  // Show dB scale on right side
    float timeRulerHeight = 20.0f;            // Height of time ruler at top
    float dbScaleWidth = 40.0f;               // Width of dB scale on right
    uint32_t rulerBackgroundColor = 0xFF1A1A1A;  // Dark gray
    uint32_t rulerTextColor = 0xFFAAAAAA;        // Light gray
    uint32_t rulerTickColor = 0xFF666666;        // Medium gray
    float rulerFontSize = 10.0f;

    // Grid and time format settings
    bool showGridLines = true;                // Vertical grid lines at time ticks
    uint32_t gridLineColor = 0x20FFFFFF;      // Very faint white (alpha ~12%)
    TimeFormat timeFormat = TimeFormat::Seconds;
};

// Main waveform editor class
class MGFX_API WaveformEditor {
public:
    // Create editor attached to an MGFX context
    explicit WaveformEditor(Context& ctx);
    ~WaveformEditor();

    // Non-copyable, movable
    WaveformEditor(const WaveformEditor&) = delete;
    WaveformEditor& operator=(const WaveformEditor&) = delete;
    WaveformEditor(WaveformEditor&&) noexcept;
    WaveformEditor& operator=(WaveformEditor&&) noexcept;

    // --- Loading ---

    // Use the editor on the context render thread (or while stopped).
    // The context must outlive the editor. Threaded hosts can postUpdate()
    // to change the editor while rendering.
    // Load audio from a decoder
    // cachePath: where to store/load the LOD cache (.mgfx_wave file)
    // A matching nonzero cacheRevision() allows synchronous reuse
    // Otherwise, builds cache in background
    // Progress is delivered by context updates, at most once per percentage
    // point. 1.0 means the asynchronous result is ready to use. A cache hit
    // loads synchronously without progress callbacks.
    void load(std::unique_ptr<WaveformDecoder> decoder,
              const std::string& cachePath,
              std::function<void(float)> onProgress = nullptr);

    // Cancel and join the decoder, discard queued callbacks and clear loaded data.
    void unload();

    // Set a decoder for sample-level rendering (optional)
    // This decoder is used when zoomed in enough to see individual samples
    // Must have same sample rate, channel count as the loaded data
    void setSampleDecoder(std::unique_ptr<WaveformDecoder> decoder);

    // Check loading state
    bool isLoaded() const;
    bool isBuilding() const;     // Includes waiting for the context to publish the result
    float buildProgress() const; // 0.0-1.0 during building

    // --- Audio Info ---

    uint32_t sampleRate() const;
    uint64_t totalSamples() const;
    uint32_t channelCount() const;
    double durationSeconds() const;

    // --- View Control ---

    // Access view state for direct manipulation
    WaveformView& view();
    const WaveformView& view() const;

    // Convenience view methods
    void zoomFit();                                      // Show entire waveform
    void zoomToSelection();                              // Zoom to current selection
    void zoomToRange(uint64_t startSample, uint64_t endSample);
    void zoomIn(float factor = 1.5f);                    // Zoom in centered on view
    void zoomOut(float factor = 1.5f);                   // Zoom out centered on view
    void scrollTo(uint64_t sample);                      // Center view on sample
    void scrollBy(double deltaSamples);                  // Pan by sample offset

    // --- Selection ---

    void setSelection(uint64_t startSample, uint64_t endSample);
    void clearSelection();
    std::optional<std::pair<uint64_t, uint64_t>> selection() const;

    // --- Playhead ---

    void setPlayhead(uint64_t sample);
    void clearPlayhead();
    std::optional<uint64_t> playhead() const;

    // Update playhead from external source (e.g., audio player)
    // If follow mode is enabled, auto-scrolls to keep playhead visible
    void updatePlayhead(uint64_t sample);

    // --- Follow Mode ---

    // When enabled, view auto-scrolls during playback to keep playhead visible
    void setFollowMode(bool enabled);
    bool isFollowMode() const;

    // --- Rendering ---

    // Call from Skia render callback
    // bounds: rectangle within the canvas to draw the waveform
    void render(SkCanvas* canvas, float x, float y, float width, float height);

    // Update animation state (call before render)
    // deltaSeconds: time since last frame
    void update(float deltaSeconds);

    // --- Event Handling ---

    // Call from event callback
    // bounds: same as render bounds
    // Returns true if event was consumed
    bool handleEvent(const Event& event, float x, float y, float width, float height);

    // --- Appearance ---

    void setStyle(const WaveformStyle& style);
    const WaveformStyle& style() const;

    // Set dialog context for popup menus (optional, enables right-click menus)
    void setDialogContext(dialogs::DialogContext* ctx);

    // --- Channel Visibility ---

    void setChannelVisible(uint32_t channel, bool visible);
    bool isChannelVisible(uint32_t channel) const;

    // --- Callbacks ---

    // Called when selection changes (drag to select)
    using SelectionCallback = std::function<void(std::optional<std::pair<uint64_t, uint64_t>>)>;
    void setSelectionCallback(SelectionCallback callback);

    // Called when user clicks to set playhead position (single click, not drag)
    using PlayheadCallback = std::function<void(uint64_t sample)>;
    void setPlayheadCallback(PlayheadCallback callback);

    // Legacy alias for PlayheadCallback
    using ClickCallback = PlayheadCallback;
    void setClickCallback(ClickCallback callback);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
