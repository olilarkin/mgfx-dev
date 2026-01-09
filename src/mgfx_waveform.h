#pragma once

#include "mgfx_types.h"
#include "mgfx_waveform_data.h"
#include <memory>
#include <functional>
#include <string>

namespace mgfx {

class Context;
struct Event;

// User-provided audio decoder interface
// Implement this to provide audio samples to the waveform editor
class WaveformDecoder {
public:
    virtual ~WaveformDecoder() = default;

    // Basic info
    virtual uint32_t sampleRate() const = 0;
    virtual uint64_t totalSamples() const = 0;
    virtual uint32_t channelCount() const = 0;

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
    float selectionHandleWidth = 6.0f;        // Width of selection drag handles
    bool showGrid = true;
    bool showTimeRuler = true;
    bool showChannelLabels = true;
    bool showRMS = false;                     // Show RMS overlay (disabled for classic look)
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

    // Load audio from a decoder
    // cachePath: where to store/load the LOD cache (.mgfx_wave file)
    // If cache exists and is valid (matches source), loads instantly
    // Otherwise, builds cache in background
    // onProgress: called with progress 0.0-1.0 during cache building
    void load(std::unique_ptr<WaveformDecoder> decoder,
              const std::string& cachePath,
              std::function<void(float)> onProgress = nullptr);

    // Clear loaded data
    void unload();

    // Check loading state
    bool isLoaded() const;
    bool isBuilding() const;     // True while cache is being built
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

    // --- Channel Visibility ---

    void setChannelVisible(uint32_t channel, bool visible);
    bool isChannelVisible(uint32_t channel) const;

    // --- Callbacks ---

    // Called when selection changes
    using SelectionCallback = std::function<void(std::optional<std::pair<uint64_t, uint64_t>>)>;
    void setSelectionCallback(SelectionCallback callback);

    // Called when user clicks (not on selection handles)
    using ClickCallback = std::function<void(uint64_t sample)>;
    void setClickCallback(ClickCallback callback);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
