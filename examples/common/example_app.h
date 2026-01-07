#pragma once

#include "mgfx.h"
#include <webgpu/webgpu.h>
#include <string>
#include <vector>
#include <functional>

namespace mgfx {

// Command-line argument configuration for examples
struct ExampleArgs {
    std::string screenshot;  // Output path for screenshot (empty = disabled)
    int screenshotFrame = 1; // Frame number to capture (1-indexed, 0 = disabled)
    int width = 0;           // Window width override (0 = use default)
    int height = 0;          // Window height override (0 = use default)
    int frames = 0;          // Exit after N frames (0 = run indefinitely)
    int quality = 70;        // JPEG quality 1-100 (default 70 for smaller files)
    bool help = false;       // Show help and exit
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
class Screenshot {
public:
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
    void captureToFile(const std::string& path, int quality = 90);

    // Call this after rendering but before present
    // Returns true if a screenshot was captured
    bool processFrame();

    // Check if a capture is pending
    bool isPending() const { return pending_; }

private:
    Context& ctx_;
    Window* window_;
    bool pending_ = false;
    ScreenshotCallback callback_;
    std::string pendingPath_;
    int pendingQuality_ = 90;

    WGPUBuffer stagingBuffer_ = nullptr;
    size_t stagingBufferSize_ = 0;

    void ensureStagingBuffer(int width, int height);
    void captureTexture(WGPUTexture texture, int width, int height);
};

// Helper to apply ExampleArgs to a Config
void applyArgsToConfig(const ExampleArgs& args, Config& config);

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
