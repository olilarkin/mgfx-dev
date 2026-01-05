#include "mgfx_waveform_render.h"
#include "mgfx_context.h"

namespace mgfx {

WaveformRenderer::WaveformRenderer(Context& ctx)
    : ctx_(ctx) {
    (void)ctx_; // Suppress unused warning
}

WaveformRenderer::~WaveformRenderer() = default;

bool WaveformRenderer::initialize() {
    // Stub - always return false to use Skia fallback rendering
    return false;
}

void WaveformRenderer::render(const WaveformData& /*data*/,
                               const WaveformView& /*view*/,
                               const WaveformStyle& /*style*/,
                               float /*width*/, float /*height*/) {
    // Stub - Skia fallback handles actual rendering in WaveformEditor
}

void WaveformRenderer::resize(uint32_t /*width*/, uint32_t /*height*/) {
    // Stub
}

} // namespace mgfx
