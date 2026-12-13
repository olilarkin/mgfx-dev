#pragma once

#include "mgfx_types.h"
#include <functional>
#include <memory>
#include <string>

/**
 * @ingroup Core
 * @file mgfx_framecapture.h
 * @brief Frame capture API for screenshots and framebuffer access
 *
 * FrameCapture provides GPU-accelerated frame capture using a staging buffer
 * approach. It captures the framebuffer after rendering but before present,
 * making it work with both raw WebGPU and Skia/Graphite rendering.
 *
 * Basic usage:
 * @code
 * mgfx::FrameCapture capture(window);
 *
 * // Callback-based capture
 * capture.capture([](const mgfx::FrameData& frame, bool success) {
 *     if (success) {
 *         // Access frame.pixels, frame.width, frame.height, etc.
 *     }
 * });
 *
 * // Or save directly to file
 * capture.captureToFile("/tmp/screenshot.png");
 *
 * // Accessor-based capture (mystralnative style)
 * capture.requestCapture();
 * // ... later, in render loop or after a frame ...
 * if (capture.isReady()) {
 *     const void* data = capture.getBufferData();
 *     int w = capture.getWidth();
 *     int h = capture.getHeight();
 *     // Use the data...
 *     capture.clearReady();  // Release the buffer mapping
 * }
 * @endcode
 */

namespace mgfx {

class Window;
class Context;

/**
 * @brief Captured frame data
 *
 * Contains pixel data and metadata for a captured frame.
 * The pixel format matches the window's surface format (typically BGRA or RGBA).
 */
struct FrameData {
    const uint8_t* pixels;     ///< Pointer to mapped buffer (BGRA/RGBA)
    int width;                 ///< Frame width in pixels
    int height;                ///< Frame height in pixels
    uint32_t bytesPerRow;      ///< Bytes per row (includes 256-byte alignment padding)
    WGPUTextureFormat format;  ///< Pixel format (BGRA8Unorm, RGBA8Unorm, etc.)
};

/**
 * @brief Callback type for capture completion
 *
 * @param frame The captured frame data (only valid if success is true)
 * @param success True if capture succeeded, false on error
 */
using FrameCallback = std::function<void(const FrameData& frame, bool success)>;

/**
 * @brief GPU frame capture utility
 *
 * Captures window framebuffer content using WebGPU staging buffers.
 * Supports both callback-based and accessor-based capture styles.
 */
class MGFX_API FrameCapture {
public:
    /**
     * @brief Create a FrameCapture for a window
     * @param window The window to capture from
     */
    explicit FrameCapture(Window* window);

    /**
     * @brief Create a FrameCapture from context and window
     * @param ctx The MGFX context (for WebGPU device/queue access)
     * @param window The window to capture from
     */
    FrameCapture(Context& ctx, Window* window);

    ~FrameCapture();

    // Non-copyable
    FrameCapture(const FrameCapture&) = delete;
    FrameCapture& operator=(const FrameCapture&) = delete;

    // -------------------------------------------------------------------------
    // Callback-based API
    // -------------------------------------------------------------------------

    /**
     * @brief Request a one-shot frame capture with callback
     *
     * The callback will be invoked after the next frame is rendered.
     *
     * @param callback Function to call with captured frame data
     * @param region Optional region to capture (empty = full frame)
     */
    void capture(FrameCallback callback, const ScreenshotRegion& region = {});

    /**
     * @brief Capture and save directly to a file
     *
     * Supports PNG (.png) and JPEG (.jpg, .jpeg) formats.
     *
     * @param path Output file path
     * @param quality JPEG quality (1-100, ignored for PNG)
     * @param region Optional region to capture (empty = full frame)
     */
    void captureToFile(const std::string& path, int quality = 90,
                       const ScreenshotRegion& region = {});

    // -------------------------------------------------------------------------
    // Accessor-based API (mystralnative style)
    // -------------------------------------------------------------------------

    /**
     * @brief Request a frame capture (accessor style)
     *
     * After calling this, poll isReady() each frame. When ready,
     * use getBufferData() etc. to access the captured data.
     *
     * @param region Optional region to capture (empty = full frame)
     */
    void requestCapture(const ScreenshotRegion& region = {});

    /**
     * @brief Check if a capture is pending (waiting for frame)
     */
    bool isPending() const;

    /**
     * @brief Check if captured data is ready to read
     */
    bool isReady() const;

    /**
     * @brief Clear ready state and unmap buffer
     *
     * Call this after you're done reading the captured data.
     */
    void clearReady();

    /**
     * @brief Get pointer to captured pixel data
     *
     * Only valid when isReady() returns true.
     * Data is in the window's surface format (typically BGRA8).
     */
    const void* getBufferData() const;

    /**
     * @brief Get size of captured buffer in bytes
     */
    size_t getBufferSize() const;

    /**
     * @brief Get bytes per row (includes alignment padding)
     */
    uint32_t getBytesPerRow() const;

    /**
     * @brief Get captured frame width in pixels
     */
    int getWidth() const;

    /**
     * @brief Get captured frame height in pixels
     */
    int getHeight() const;

    /**
     * @brief Get pixel format of captured data
     */
    WGPUTextureFormat getFormat() const;

    // -------------------------------------------------------------------------
    // Skip ImGui for capture (internal)
    // -------------------------------------------------------------------------

    /**
     * @brief Check if ImGui should be skipped for this capture
     *
     * Used internally to capture clean frames without UI overlay.
     */
    bool shouldSkipImGui() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
