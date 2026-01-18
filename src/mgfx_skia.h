#pragma once

// Unified Skia Backend Abstraction
//
// This module provides a common interface for Skia GPU rendering using
// the Graphite (WebGPU/Dawn) backend.
//
// Use SkiaBackend::Create() to get the backend for the current build.

#include "mgfx_types.h"
#include <include/core/SkCanvas.h>
#include <include/core/SkSurface.h>
#include <memory>
#include <functional>

// Forward declarations
struct SDL_Window;

namespace mgfx {

class Window;
class Context;

// Abstract interface for Skia GPU backends
class MGFX_API SkiaBackend {
public:
    virtual ~SkiaBackend() = default;

    // Create the Graphite backend
    static std::unique_ptr<SkiaBackend> Create(Context& context, Window* window);

    // Render a frame using the Skia canvas
    // The callback receives an SkCanvas for 2D drawing
    // After the callback returns, the frame is presented to the display
    virtual void renderFrame(const SkiaRenderCallback& callback) = 0;

    // Handle window resize events
    // Called when the window size changes
    virtual void handleResize(int width, int height) = 0;

    // Get backend identification
    virtual const char* backendName() const = 0;
    virtual bool isGraphite() const = 0;

    // Get the current surface dimensions
    virtual int surfaceWidth() const = 0;
    virtual int surfaceHeight() const = 0;

protected:
    SkiaBackend() = default;

    // Non-copyable
    SkiaBackend(const SkiaBackend&) = delete;
    SkiaBackend& operator=(const SkiaBackend&) = delete;
};

} // namespace mgfx
