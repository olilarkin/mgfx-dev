#pragma once

#include "mgfx.h"
#include <webgpu/webgpu.h>
#include <string>
#include <vector>
#include <functional>
#include <chrono>
#include <variant>

// Forward declaration for Skia canvas (must be in global namespace)
class SkCanvas;

namespace mgfx {

// ScreenshotRegion is defined in mgfx_types.h

// Visual feedback settings for screenshot capture
struct ScreenshotFeedback {
    bool enabled = true;           // Enable visual feedback
    int crosshairDurationMs = 500; // Duration to show crosshairs (ms)
    int flashDurationMs = 150;     // Duration of flash effect (ms)
    uint32_t crosshairColor = 0xFFFF0000;  // Red (ARGB)
    uint32_t flashColor = 0xCCFFFFFF;      // Semi-transparent white (ARGB)
    float crosshairThickness = 2.0f;       // Line thickness in pixels
};

// Extensible command-line argument parser
// Provides standard MGFX arguments and allows examples to add custom options.
//
// Standard arguments (always available):
//   -h, --help              Show help message
//   -s, --screenshot PATH   Output file (.jpg or .png)
//   -q, --quality N         JPEG quality 1-100 (default: 70)
//   -w, --width N           Window width
//       --height N          Window height (no short flag to avoid -h conflict)
//   -f, --frames N          Exit after N frames
//       --screenshot-frame  Frame to capture (default: 1)
//       --region x,y,w,h    Screenshot rectangular region
//
// Usage:
//   mgfx::ArgParser args("my_demo", "Description");
//   args.addString("custom", 'c', "Custom option", &customVar);
//   if (!args.parse(argc, argv)) return args.help() ? 0 : 1;
//   args.applyToConfig(config);
//   ctx.run(args.toRunOptions());
//
class ArgParser {
public:
    // Value target for argument storage
    using ValueTarget = std::variant<bool*, int*, float*, std::string*, ScreenshotRegion*>;

    // Argument definition
    struct ArgDef {
        std::string longName;      // e.g., "widget-name"
        char shortName = '\0';     // e.g., 'w' or '\0' for none
        std::string description;   // For help text
        ValueTarget target;        // Pointer to value storage
        bool isFlag = false;       // True for boolean flags (no value needed)
    };

    explicit ArgParser(const char* appName, const char* description = "");

    // ----- Standard args (always available after parse) -----
    int width() const { return width_; }
    int height() const { return height_; }
    int frames() const { return frames_; }
    int quality() const { return quality_; }
    int screenshotFrame() const { return screenshotFrame_; }
    const std::string& screenshot() const { return screenshot_; }
    const ScreenshotRegion& region() const { return region_; }
    const std::string& trace() const { return trace_; }
    const std::string& theme() const { return theme_; }
    bool help() const { return help_; }
    bool headless() const { return headless_; }
    const std::vector<std::string>& positionalArgs() const { return positionalArgs_; }

    // Video recording args
    const std::string& video() const { return video_; }
    int videoFPS() const { return videoFPS_; }
    const std::string& videoCodec() const { return videoCodec_; }
    int videoBitrate() const { return videoBitrate_; }
    const std::string& videoPixelFormat() const { return videoPixelFormat_; }

    // ----- Add custom arguments - returns *this for chaining -----
    ArgParser& addFlag(const char* longName, char shortName, const char* description, bool* target);
    ArgParser& addInt(const char* longName, char shortName, const char* description, int* target);
    ArgParser& addFloat(const char* longName, char shortName, const char* description, float* target);
    ArgParser& addString(const char* longName, char shortName, const char* description, std::string* target);

    // Add widget screenshot args (--widget-tag, --widget-name, --region, --list-widgets)
    // Only call this if your example needs widget screenshot functionality
    void addWidgetArgs(int* widgetTag, std::string* widgetName,
                       ScreenshotRegion* region, bool* listWidgets);

    // ----- Parse and helpers -----

    // Parse command-line arguments
    // Returns true if program should continue, false if it should exit (--help or error)
    bool parse(int argc, char* argv[]);

    // Print formatted help message
    void printHelp(FILE* out = stderr) const;

    // Apply width/height to config (if non-zero)
    void applyToConfig(Config& config) const;

    // Apply theme setting (if non-empty)
    // Call after parse(), before creating windows
    void applyTheme() const;

    // Convert to RunOptions for Context::run()
    RunOptions toRunOptions() const;

    // Start Perfetto tracing if --trace was specified
    // Call this before ctx.run()
    void startTracing();

    // Stop Perfetto tracing if active
    // Call this after ctx.run()
    void stopTracing();

    // Check if a specific argument was provided on command line
    bool wasProvided(const std::string& longName) const;

private:
    std::string appName_;
    std::string description_;
    std::vector<ArgDef> args_;
    std::vector<std::string> positionalArgs_;
    std::vector<std::string> providedArgs_;

    // Standard argument storage
    int width_ = 0;
    int height_ = 0;
    int frames_ = 0;
    bool headless_ = false;
    int quality_ = 70;
    int screenshotFrame_ = 1;
    std::string screenshot_;
    std::string trace_;
    std::string theme_;
    ScreenshotRegion region_;
    bool help_ = false;

    // Video recording argument storage
    std::string video_;
    int videoFPS_ = 60;
    std::string videoCodec_;
    int videoBitrate_ = 0;
    std::string videoPixelFormat_;
    int videoScale_ = 1;

    // Find argument by long or short name
    ArgDef* findArg(const std::string& name);
    ArgDef* findArgByShort(char shortName);

    // Set argument value from string
    bool setValue(ArgDef& arg, const char* value);
};

// Screenshot callback - called with pixel data (RGBA, 4 bytes per pixel)
using ScreenshotCallback = std::function<void(const uint8_t* data, int width, int height, bool success)>;

// Screenshot capture utility
// Captures the window content after rendering and saves to file
// Supports visual feedback (crosshairs + flash) before capture
class Screenshot {
public:
    // Overlay animation states
    enum class OverlayState {
        Idle,        // No animation active
        Crosshairs,  // Showing red crosshairs at region bounds
        Flash,       // Showing flash effect over region
        Capture      // Ready to capture (no overlay drawn)
    };

    Screenshot(Context& ctx, Window* window = nullptr);
    ~Screenshot();

    // Non-copyable
    Screenshot(const Screenshot&) = delete;
    Screenshot& operator=(const Screenshot&) = delete;

    // Request a screenshot to be captured on the next frame
    // The callback will be called with the pixel data after capture
    void capture(ScreenshotCallback callback);

    // Request a screenshot and save to file
    // Supports: .jpg, .jpeg, .png
    // Quality is 0-100 for JPEG (default 90)
    // Region specifies a sub-region to capture (optional)
    void captureToFile(const std::string& path, int quality = 90,
                       const ScreenshotRegion& region = ScreenshotRegion{});

    // Call this after rendering but before present
    // Returns true if a screenshot was captured
    bool processFrame();

    // Check if a capture is pending
    bool isPending() const { return pending_; }

    // ----- Visual Feedback API -----

    // Set visual feedback settings (call before captureToFile)
    void setFeedback(const ScreenshotFeedback& feedback) { feedback_ = feedback; }
    const ScreenshotFeedback& feedback() const { return feedback_; }

    // Get current overlay state for rendering
    OverlayState overlayState() const { return overlayState_; }

    // Get the region being captured (for overlay rendering)
    const ScreenshotRegion& overlayRegion() const { return pendingRegion_; }

    // Get animation progress (0.0 to 1.0) for current phase
    float overlayProgress() const;

    // Check if overlay should be drawn this frame
    bool hasOverlay() const {
        return overlayState_ == OverlayState::Crosshairs ||
               overlayState_ == OverlayState::Flash;
    }

    // Draw the overlay (crosshairs/flash) - call from Skia render callback
    // Returns true if something was drawn
    bool drawOverlay(SkCanvas* canvas);

    // Update overlay animation state - call each frame
    // Returns true if state changed
    bool updateOverlay();

    // Check if capture completed (file saved or callback invoked)
    bool isComplete() const { return captureComplete_; }

    // Set a callback to be invoked when capture completes
    using CompletionCallback = std::function<void()>;
    void setCompletionCallback(CompletionCallback cb) { completionCallback_ = std::move(cb); }

private:
    Context& ctx_;
    Window* window_;
    bool pending_ = false;
    bool captureComplete_ = false;
    ScreenshotCallback callback_;
    CompletionCallback completionCallback_;
    std::string pendingPath_;
    int pendingQuality_ = 90;
    ScreenshotRegion pendingRegion_;
    ScreenshotFeedback feedback_;

    // Overlay animation state
    OverlayState overlayState_ = OverlayState::Idle;
    std::chrono::steady_clock::time_point overlayStartTime_;

    WGPUBuffer stagingBuffer_ = nullptr;
    size_t stagingBufferSize_ = 0;

    void ensureStagingBuffer(int width, int height);
    void captureTexture(WGPUTexture texture, int width, int height);
    void startOverlayAnimation();
    void advanceOverlayState();
};

// Video recorder utility
// Records frames to video using ffmpeg (must be in PATH)
// Captures framebuffer data and pipes to ffmpeg for encoding
class VideoRecorder {
public:
    // Settings for video recording
    struct Settings {
        std::string outputPath;           // Output video file path
        int width = 0;                    // Video width (set from first frame)
        int height = 0;                   // Video height (set from first frame)
        int fps = 60;                     // Frame rate
        std::string codec;                // Video codec (empty = auto-detect from extension)
        int bitrate = 0;                  // Bitrate in kbps (0 = let ffmpeg decide)
        std::string pixelFormat;          // Output pixel format (empty = yuv420p)
        WGPUTextureFormat inputFormat = WGPUTextureFormat_BGRA8Unorm;  // Input texture format
    };

    VideoRecorder();
    ~VideoRecorder();

    // Non-copyable
    VideoRecorder(const VideoRecorder&) = delete;
    VideoRecorder& operator=(const VideoRecorder&) = delete;

    // Start recording with the given settings
    // Width/height will be set from first frame if 0
    bool start(const Settings& settings);

    // Write a frame to the video
    // pixels: raw pixel data (RGBA or BGRA depending on inputFormat)
    // width, height: frame dimensions
    // rowBytes: bytes per row (may include padding for alignment)
    bool writeFrame(const uint8_t* pixels, int width, int height, size_t rowBytes);

    // Stop recording and finalize the video
    void stop();

    // Check if recording is active
    bool isRecording() const { return recording_; }

    // Get number of frames written
    int frameCount() const { return frameCount_; }

    // Get the output path
    const std::string& outputPath() const { return settings_.outputPath; }

private:
    Settings settings_;
    FILE* ffmpegPipe_ = nullptr;
    bool recording_ = false;
    int frameCount_ = 0;

    std::string buildFFmpegCommand() const;
    std::string detectCodecFromExtension() const;
};

// Forward declaration
class WidgetContext;

// Print widget list for --list-widgets functionality
// Outputs machine-parseable format: WIDGET:<tag>|<name>|<x>,<y>,<w>,<h>
void listWidgets(WidgetContext* ctx);

// Get screenshot region from widget tag or name
// Returns a valid ScreenshotRegion if widget found, invalid otherwise
ScreenshotRegion getWidgetRegion(WidgetContext* ctx, int tag, const std::string& name);

} // namespace mgfx
