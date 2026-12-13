#pragma once

#include "mgfx_types.h"
#include <functional>
#include <memory>
#include <webgpu/webgpu.h>

#ifdef MGFX_HAS_GRAPHITE
class SkImage;
template <typename T> class sk_sp;

namespace skgpu::graphite {
class Recorder;
}
#endif

namespace mgfx {

class GraphiteRecorder;

// Callback for WebGPU 3D rendering to the offscreen texture
using Offscreen3DRenderCallback = std::function<void(WGPURenderPassEncoder encoder,
                                                       int width, int height)>;

// Manages an offscreen WebGPU texture for 3D rendering that can be
// composited into Skia as an image.
//
// Usage:
//   1. Create with desired dimensions
//   2. Call render() with a callback that does WebGPU rendering
//   3. Call makeImage() to get an SkImage for drawing with Skia
//
// The texture is created with both RenderAttachment and TextureBinding usage,
// allowing it to be both a render target and a texture source for Skia.
class MGFX_API Offscreen3DTexture {
public:
    // Create an offscreen texture with the specified dimensions
    // Returns nullptr on failure
    // sampleCount: 1 for no MSAA, 4 for 4x MSAA (typical)
    static std::unique_ptr<Offscreen3DTexture> Create(
        WGPUDevice device,
        WGPUQueue queue,
        int width,
        int height,
        WGPUTextureFormat format = WGPUTextureFormat_BGRA8Unorm,
        bool withDepth = true,
        int sampleCount = 1
    );

    ~Offscreen3DTexture();

    // Non-copyable
    Offscreen3DTexture(const Offscreen3DTexture&) = delete;
    Offscreen3DTexture& operator=(const Offscreen3DTexture&) = delete;

    // Movable
    Offscreen3DTexture(Offscreen3DTexture&&) noexcept;
    Offscreen3DTexture& operator=(Offscreen3DTexture&&) noexcept;

    // Dimensions and format
    int width() const { return width_; }
    int height() const { return height_; }
    WGPUTextureFormat format() const { return format_; }
    int sampleCount() const { return sampleCount_; }

    // Get the underlying WebGPU texture (for advanced use)
    WGPUTexture texture() const { return colorTexture_; }
    WGPUTextureView textureView() const { return colorTextureView_; }

    // Render 3D content to this texture
    // The callback receives a render pass encoder targeting this texture
    // Clear color is applied before the callback is invoked
    void render(const Offscreen3DRenderCallback& callback,
                float clearR = 0.0f, float clearG = 0.0f,
                float clearB = 0.0f, float clearA = 1.0f);

    // Resize the texture (recreates GPU resources)
    bool resize(int newWidth, int newHeight);

#ifdef MGFX_HAS_GRAPHITE
    // Create a Skia image from the current texture contents
    // The image can be drawn with SkCanvas::drawImage()
    // Note: The recorder must be from the same Graphite context that shares
    // the WebGPU device used to create this texture
    sk_sp<SkImage> makeImage(skgpu::graphite::Recorder* recorder);

    // Convenience overload using GraphiteRecorder
    sk_sp<SkImage> makeImage(GraphiteRecorder* recorder);
#endif

private:
    Offscreen3DTexture(WGPUDevice device, WGPUQueue queue,
                       int width, int height,
                       WGPUTextureFormat format, bool withDepth, int sampleCount);

    bool createTextures();
    void releaseTextures();

    WGPUDevice device_ = nullptr;
    WGPUQueue queue_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    WGPUTextureFormat format_ = WGPUTextureFormat_BGRA8Unorm;
    bool withDepth_ = true;
    int sampleCount_ = 1;

    // Resolve target (always 1 sample) - this is what Skia uses
    WGPUTexture colorTexture_ = nullptr;
    WGPUTextureView colorTextureView_ = nullptr;

    // MSAA render target (sampleCount_ samples) - only if sampleCount_ > 1
    WGPUTexture msaaColorTexture_ = nullptr;
    WGPUTextureView msaaColorTextureView_ = nullptr;

    WGPUTexture depthTexture_ = nullptr;
    WGPUTextureView depthTextureView_ = nullptr;
};

} // namespace mgfx
