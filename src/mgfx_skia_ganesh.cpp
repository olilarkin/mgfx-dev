// Skia Ganesh (OpenGL/WebGL) Backend Implementation
//
// This provides Skia GPU rendering via OpenGL/WebGL for platforms
// where Graphite/Dawn isn't available (notably WebAssembly).

#include "mgfx_skia_ganesh.h"

#ifdef SK_GANESH

#include "mgfx.h"
#include <SDL3/SDL.h>
#include <include/core/SkColorSpace.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <GLES3/gl3.h>
#define GL_RGBA8_OES 0x8058
#else
#ifdef __APPLE__
#include <OpenGL/gl3.h>
#elif defined(_WIN32)
#include <GL/gl.h>
#include <GL/glext.h>
#else
#include <GL/gl.h>
#include <GL/glext.h>
#endif
#endif

namespace mgfx {

GaneshBackend::GaneshBackend(Context& context, Window* window)
    : context_(context)
    , window_(window) {
}

GaneshBackend::~GaneshBackend() {
    // Release Skia resources before GL context
    surface_.reset();
    grContext_.reset();

    // Destroy GL context
    if (glContext_) {
        SDL_GL_DestroyContext(glContext_);
        glContext_ = nullptr;
    }
}

std::unique_ptr<GaneshBackend> GaneshBackend::Create(Context& context, Window* window) {
    auto backend = std::unique_ptr<GaneshBackend>(new GaneshBackend(context, window));
    if (!backend->initialize()) {
        return nullptr;
    }
    return backend;
}

bool GaneshBackend::initialize() {
    SDL_Window* sdlWindow = window_->sdlWindow();
    if (!sdlWindow) {
        fprintf(stderr, "MGFX Ganesh: No SDL window available\n");
        return false;
    }

    // Set GL attributes before context creation
#ifdef __EMSCRIPTEN__
    // WebGL2 (OpenGL ES 3.0)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
#else
    // Desktop OpenGL 3.2+ Core Profile
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#endif

    // Request stencil buffer (required for Skia path rendering)
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    // Double buffering
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    // Create GL context
    glContext_ = SDL_GL_CreateContext(sdlWindow);
    if (!glContext_) {
        fprintf(stderr, "MGFX Ganesh: Failed to create GL context: %s\n", SDL_GetError());
        return false;
    }

    // Make context current
    // Note: In Emscripten, the context may already be current after creation
    if (SDL_GL_MakeCurrent(sdlWindow, glContext_) != 0) {
#ifdef __EMSCRIPTEN__
        // In Emscripten, MakeCurrent can fail but the context may still work
        // Clear the error and continue
        fprintf(stderr, "MGFX Ganesh: SDL_GL_MakeCurrent returned error (may be harmless in WebGL): %s\n", SDL_GetError());
#else
        fprintf(stderr, "MGFX Ganesh: Failed to make GL context current: %s\n", SDL_GetError());
        return false;
#endif
    }

    // Enable vsync
    SDL_GL_SetSwapInterval(1);

    // Create Skia GL interface
    sk_sp<const GrGLInterface> glInterface = GrGLMakeNativeInterface();
    if (!glInterface) {
        fprintf(stderr, "MGFX Ganesh: Failed to create GL interface\n");
        return false;
    }

    // Validate the interface
    if (!glInterface->validate()) {
        fprintf(stderr, "MGFX Ganesh: GL interface validation failed\n");
        return false;
    }

    // Create Skia Ganesh context
    grContext_ = GrDirectContexts::MakeGL(glInterface);
    if (!grContext_) {
        fprintf(stderr, "MGFX Ganesh: Failed to create Skia Ganesh context\n");
        return false;
    }

    // Get initial dimensions
    SDL_GetWindowSizeInPixels(sdlWindow, &surfaceWidth_, &surfaceHeight_);
    surfaceDirty_ = true;

    fprintf(stderr, "MGFX Ganesh: Initialized with %dx%d surface\n", surfaceWidth_, surfaceHeight_);
    return true;
}

sk_sp<SkSurface> GaneshBackend::createSurface() {
    if (!grContext_ || surfaceWidth_ <= 0 || surfaceHeight_ <= 0) {
        return nullptr;
    }

    // Get the current framebuffer (usually 0 for default framebuffer)
    GLint currentFBO;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &currentFBO);

    // Set up GL framebuffer info
    GrGLFramebufferInfo fbInfo;
    fbInfo.fFBOID = static_cast<GrGLuint>(currentFBO);
#ifdef __EMSCRIPTEN__
    // WebGL uses GL_RGBA8 (or GL_RGBA8_OES on some implementations)
    fbInfo.fFormat = GL_RGBA8;
#else
    fbInfo.fFormat = GL_RGBA8;
#endif
    fbInfo.fProtected = skgpu::Protected::kNo;

    // Create backend render target wrapping the framebuffer
    GrBackendRenderTarget backendRT = GrBackendRenderTargets::MakeGL(
        surfaceWidth_,
        surfaceHeight_,
        0,  // sample count (0 = no MSAA)
        8,  // stencil bits
        fbInfo
    );

    // Wrap the render target as an SkSurface
    // Note: GL uses bottom-left origin, so we use kBottomLeft_GrSurfaceOrigin
    sk_sp<SkSurface> surface = SkSurfaces::WrapBackendRenderTarget(
        grContext_.get(),
        backendRT,
        kBottomLeft_GrSurfaceOrigin,
        kRGBA_8888_SkColorType,
        nullptr,  // colorSpace (nullptr = sRGB)
        nullptr   // surfaceProps
    );

    if (!surface) {
        fprintf(stderr, "MGFX Ganesh: Failed to create SkSurface wrapping GL framebuffer\n");
    }

    return surface;
}

void GaneshBackend::handleResize(int width, int height) {
    if (width != surfaceWidth_ || height != surfaceHeight_) {
        surfaceWidth_ = width;
        surfaceHeight_ = height;
        surfaceDirty_ = true;
        surface_.reset();
    }
}

void GaneshBackend::renderFrame(const SkiaRenderCallback& callback) {
    if (!grContext_ || !callback) return;

    SDL_Window* sdlWindow = window_->sdlWindow();
    if (!sdlWindow) return;

    // Ensure GL context is current
    SDL_GL_MakeCurrent(sdlWindow, glContext_);

    // Check if we need to update dimensions
    int newWidth, newHeight;
    SDL_GetWindowSizeInPixels(sdlWindow, &newWidth, &newHeight);
    if (newWidth != surfaceWidth_ || newHeight != surfaceHeight_) {
        handleResize(newWidth, newHeight);
    }

    // Skip if minimized (zero size)
    if (surfaceWidth_ <= 0 || surfaceHeight_ <= 0) return;

    // Recreate surface if needed
    if (surfaceDirty_ || !surface_) {
        // Update GL viewport to match new dimensions
        glViewport(0, 0, surfaceWidth_, surfaceHeight_);
        surface_ = createSurface();
        surfaceDirty_ = false;
        if (!surface_) return;
    }

    // Get canvas
    SkCanvas* canvas = surface_->getCanvas();

    // Clear the canvas
    canvas->clear(SK_ColorBLACK);

    // Call user's render callback
    // Note: kBottomLeft_GrSurfaceOrigin tells Skia the GL framebuffer origin,
    // and Skia handles the coordinate transformation internally
    callback(canvas);

    // Present
    present();
}

void GaneshBackend::present() {
    if (!grContext_) return;

    // Flush Skia's drawing commands to GL
    grContext_->flush();
    grContext_->submit(GrSyncCpu::kYes);

    // Swap buffers
    SDL_Window* sdlWindow = window_->sdlWindow();
    if (sdlWindow) {
        SDL_GL_SwapWindow(sdlWindow);
    }
}

} // namespace mgfx

#endif // SK_GANESH
