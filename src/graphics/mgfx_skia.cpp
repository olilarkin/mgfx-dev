// Skia Backend Factory Implementation
//
// Creates the Graphite (WebGPU/Dawn) backend for Skia rendering.

#include "mgfx_skia.h"
#include "mgfx_log.h"

#include "mgfx_skia_graphite.h"

namespace mgfx {

std::unique_ptr<SkiaBackend> SkiaBackend::Create(Context& context, Window* window) {
    auto backend = GraphiteBackend::Create(context, window);
    if (backend) {
        return backend;
    }
    log::error("MGFX: Graphite backend creation failed");

    log::error("MGFX: No Skia backend available");
    return nullptr;
}

} // namespace mgfx
