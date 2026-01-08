#pragma once

#include "mgfx.h"
#include <webgpu/webgpu.h>
#include <string>
#include <vector>
#include <functional>
#include <chrono>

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

// Command-line argument configuration for examples
struct ExampleArgs {
    std::string screenshot;  // Output path for screenshot (empty = disabled)
    int screenshotFrame = 1; // Frame number to capture (1-indexed, 0 = disabled)
    int width = 0;           // Window width override (0 = use default)
    int height = 0;          // Window height override (0 = use default)
    int frames = 0;          // Exit after N frames (0 = run indefinitely)
    int quality = 70;        // JPEG quality 1-100 (default 70 for smaller files)
    bool help = false;       // Show help and exit
    bool listWidgets = false; // List all widgets and exit
    int widgetTag = -1;      // Widget tag to screenshot (-1 = disabled)
    std::string widgetName;  // Widget name to screenshot (empty = disabled)
    ScreenshotRegion region; // Screenshot region (x,y,w,h)
    std::vector<std::string> positionalArgs;  // Non-flag arguments
};

// Parse command-line arguments for examples
// Returns true if the program should continue, false if it should exit (e.g., --help)
bool parseArgs(int argc, char* argv[], ExampleArgs& args, const char* appName = nullptr);

// Print usage information
void printUsage(const char* appName);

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

// Helper to apply ExampleArgs to a Config
void applyArgsToConfig(const ExampleArgs& args, Config& config);

// Forward declaration
class WidgetContext;

// Print widget list for --list-widgets functionality
// Outputs machine-parseable format: WIDGET:<tag>|<name>|<x>,<y>,<w>,<h>
void listWidgets(WidgetContext* ctx);

// Get screenshot region from widget tag or name
// Returns a valid ScreenshotRegion if widget found, invalid otherwise
ScreenshotRegion getWidgetRegion(WidgetContext* ctx, int tag, const std::string& name);

// Convert ExampleArgs to RunOptions for Context::run()
inline RunOptions toRunOptions(const ExampleArgs& args) {
    RunOptions opts;
    opts.maxFrames = args.frames;
    opts.screenshotPath = args.screenshot;
    // When --frames is specified with --screenshot, capture the last frame
    if (!args.screenshot.empty() && args.frames > 1 && args.screenshotFrame == 1) {
        opts.screenshotFrame = args.frames - 1;
    } else {
        opts.screenshotFrame = args.screenshotFrame;
    }
    opts.jpegQuality = args.quality;
    opts.screenshotRegion = args.region;
    return opts;
}

// Convenience base class that integrates CLI parsing and screenshot support
class ExampleApp {
public:
    ExampleApp(int argc, char* argv[], const char* title, int defaultWidth = 640, int defaultHeight = 480);
    virtual ~ExampleApp();

    // Run the application - returns exit code
    int run();

    // Access the context and primary window
    Context& context() { return ctx_; }
    Window* window() { return window_; }

    // Check if we should exit (--help was passed)
    bool shouldExit() const { return args_.help; }

protected:
    // Override these in your demo
    virtual void onRender(WGPURenderPassEncoder encoder) { (void)encoder; }
    virtual void onEvent(const mgfx::Event& event) { (void)event; }
    virtual void onImGui() {}
    virtual void onSkiaRender(class SkCanvas* canvas) { (void)canvas; }

    // Access parsed arguments
    const ExampleArgs& args() const { return args_; }

    ExampleArgs args_;
    Config config_;
    Context ctx_;
    Window* window_ = nullptr;
};

} // namespace mgfx
