#pragma once

#include "mgfx_waveform_data.h"
#include <memory>

namespace mgfx {

class Context;
struct WaveformStyle;

// GPU-based waveform renderer - stub implementation
// Actual rendering is done via Skia software fallback in WaveformEditor
class WaveformRenderer {
public:
    explicit WaveformRenderer(Context& ctx);
    ~WaveformRenderer();

    // Non-copyable
    WaveformRenderer(const WaveformRenderer&) = delete;
    WaveformRenderer& operator=(const WaveformRenderer&) = delete;

    // Initialize GPU resources
    bool initialize();

    // Render waveform data (no-op in stub, Skia handles it)
    void render(const WaveformData& data,
                const WaveformView& view,
                const WaveformStyle& style,
                float width, float height);

    // Check if renderer is ready
    bool isReady() const { return false; }

    // Resize offscreen texture
    void resize(uint32_t width, uint32_t height);

private:
    Context& ctx_;
};

} // namespace mgfx
