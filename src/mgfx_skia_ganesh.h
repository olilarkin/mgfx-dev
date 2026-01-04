#pragma once

// Skia Ganesh (OpenGL/WebGL) Backend
//
// This module provides the Ganesh implementation of SkiaBackend for OpenGL-based
// rendering. It works on:
// - macOS with OpenGL 3.x (Core Profile)
// - Windows with OpenGL 3.x
// - Linux with OpenGL 3.x
// - Web browsers with WebGL2 (via Emscripten)

#include "mgfx_skia.h"

#ifdef SK_GANESH

#include <SDL3/SDL.h>

#include <include/gpu/ganesh/GrDirectContext.h>
#include <include/gpu/ganesh/GrBackendSurface.h>
#include <include/gpu/ganesh/SkSurfaceGanesh.h>
#include <include/gpu/ganesh/gl/GrGLInterface.h>
#include <include/gpu/ganesh/gl/GrGLDirectContext.h>
#include <include/gpu/ganesh/gl/GrGLBackendSurface.h>

namespace mgfx {

class Window;
class Context;

// Ganesh (OpenGL/WebGL) implementation of SkiaBackend
class MGFX_API GaneshBackend : public SkiaBackend {
public:
    // Create a Ganesh backend for the given window
    // Creates an OpenGL context and Skia GrDirectContext
    static std::unique_ptr<GaneshBackend> Create(Context& context, Window* window);

    ~GaneshBackend() override;

    // SkiaBackend interface
    void renderFrame(const SkiaRenderCallback& callback) override;
    void handleResize(int width, int height) override;
    const char* backendName() const override { return "Ganesh/GL"; }
    bool isGraphite() const override { return false; }
    bool isGanesh() const override { return true; }
    int surfaceWidth() const override { return surfaceWidth_; }
    int surfaceHeight() const override { return surfaceHeight_; }

    // Access to underlying Skia context (for advanced usage)
    GrDirectContext* grContext() const { return grContext_.get(); }

private:
    explicit GaneshBackend(Context& context, Window* window);
    bool initialize();
    sk_sp<SkSurface> createSurface();
    void present();

    Context& context_;
    Window* window_;
    SDL_GLContext glContext_ = nullptr;
    sk_sp<GrDirectContext> grContext_;
    sk_sp<SkSurface> surface_;
    int surfaceWidth_ = 0;
    int surfaceHeight_ = 0;
    bool surfaceDirty_ = true;
};

} // namespace mgfx

#endif // SK_GANESH
