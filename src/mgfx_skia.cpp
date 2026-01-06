// Skia Backend Factory Implementation
//
// Selects the appropriate Skia backend based on build configuration.

#include "mgfx_skia.h"
#include "mgfx_log.h"

#ifdef MGFX_HAS_GRAPHITE
#include "mgfx_skia_graphite.h"
#endif

#ifdef SK_GANESH
#include "mgfx_skia_ganesh.h"
#endif

namespace mgfx {

std::unique_ptr<SkiaBackend> SkiaBackend::Create(Context& context, Window* window) {
    // Priority order:
    // 1. Graphite (if available and not on Emscripten)
    // 2. Ganesh (fallback, especially for Emscripten/WebGL)

#if defined(MGFX_HAS_GRAPHITE) && !defined(__EMSCRIPTEN__)
    // Use Graphite for native builds with Dawn support
    auto backend = GraphiteBackend::Create(context, window);
    if (backend) {
        return backend;
    }
    log::warn("MGFX: Graphite backend creation failed, trying Ganesh fallback");
#endif

#ifdef SK_GANESH
    // Use Ganesh for WebGL or as fallback
    auto backend = GaneshBackend::Create(context, window);
    if (backend) {
        return backend;
    }
    log::error("MGFX: Ganesh backend creation failed");
#endif

    log::error("MGFX: No Skia backend available");
    return nullptr;
}

} // namespace mgfx
