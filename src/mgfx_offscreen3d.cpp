#include "mgfx_offscreen3d.h"
#include "mgfx_graphite.h"
#include <cstdio>

#ifdef MGFX_HAS_GRAPHITE
#include "include/core/SkImage.h"
#include "include/core/SkColorSpace.h"
#include "include/gpu/graphite/BackendTexture.h"
#include "include/gpu/graphite/Image.h"
#include "include/gpu/graphite/Recorder.h"
#include "include/gpu/graphite/dawn/DawnGraphiteTypes.h"
#endif

namespace mgfx {

std::unique_ptr<Offscreen3DTexture> Offscreen3DTexture::Create(
    WGPUDevice device,
    WGPUQueue queue,
    int width,
    int height,
    WGPUTextureFormat format,
    bool withDepth) {

    if (!device || !queue || width <= 0 || height <= 0) {
        return nullptr;
    }

    auto texture = std::unique_ptr<Offscreen3DTexture>(
        new Offscreen3DTexture(device, queue, width, height, format, withDepth)
    );

    if (!texture->createTextures()) {
        return nullptr;
    }

    return texture;
}

Offscreen3DTexture::Offscreen3DTexture(
    WGPUDevice device,
    WGPUQueue queue,
    int width,
    int height,
    WGPUTextureFormat format,
    bool withDepth)
    : device_(device)
    , queue_(queue)
    , width_(width)
    , height_(height)
    , format_(format)
    , withDepth_(withDepth) {
}

Offscreen3DTexture::~Offscreen3DTexture() {
    releaseTextures();
}

Offscreen3DTexture::Offscreen3DTexture(Offscreen3DTexture&& other) noexcept
    : device_(other.device_)
    , queue_(other.queue_)
    , width_(other.width_)
    , height_(other.height_)
    , format_(other.format_)
    , withDepth_(other.withDepth_)
    , colorTexture_(other.colorTexture_)
    , colorTextureView_(other.colorTextureView_)
    , depthTexture_(other.depthTexture_)
    , depthTextureView_(other.depthTextureView_) {
    other.colorTexture_ = nullptr;
    other.colorTextureView_ = nullptr;
    other.depthTexture_ = nullptr;
    other.depthTextureView_ = nullptr;
}

Offscreen3DTexture& Offscreen3DTexture::operator=(Offscreen3DTexture&& other) noexcept {
    if (this != &other) {
        releaseTextures();
        device_ = other.device_;
        queue_ = other.queue_;
        width_ = other.width_;
        height_ = other.height_;
        format_ = other.format_;
        withDepth_ = other.withDepth_;
        colorTexture_ = other.colorTexture_;
        colorTextureView_ = other.colorTextureView_;
        depthTexture_ = other.depthTexture_;
        depthTextureView_ = other.depthTextureView_;
        other.colorTexture_ = nullptr;
        other.colorTextureView_ = nullptr;
        other.depthTexture_ = nullptr;
        other.depthTextureView_ = nullptr;
    }
    return *this;
}

bool Offscreen3DTexture::createTextures() {
    // Color texture - usable as both render target and texture binding for Skia
    WGPUTextureDescriptor colorTexDesc = {};
    colorTexDesc.size = {static_cast<uint32_t>(width_),
                         static_cast<uint32_t>(height_), 1};
    colorTexDesc.format = format_;
    colorTexDesc.usage = WGPUTextureUsage_RenderAttachment |
                         WGPUTextureUsage_TextureBinding |
                         WGPUTextureUsage_CopySrc;  // For potential readback
    colorTexDesc.dimension = WGPUTextureDimension_2D;
    colorTexDesc.mipLevelCount = 1;
    colorTexDesc.sampleCount = 1;

    colorTexture_ = wgpuDeviceCreateTexture(device_, &colorTexDesc);
    if (!colorTexture_) {
        fprintf(stderr, "Offscreen3DTexture: Failed to create color texture\n");
        return false;
    }

    WGPUTextureViewDescriptor colorViewDesc = {};
    colorViewDesc.format = format_;
    colorViewDesc.dimension = WGPUTextureViewDimension_2D;
    colorViewDesc.mipLevelCount = 1;
    colorViewDesc.arrayLayerCount = 1;
    colorTextureView_ = wgpuTextureCreateView(colorTexture_, &colorViewDesc);

    if (!colorTextureView_) {
        fprintf(stderr, "Offscreen3DTexture: Failed to create color texture view\n");
        releaseTextures();
        return false;
    }

    // Depth texture (optional)
    if (withDepth_) {
        WGPUTextureDescriptor depthTexDesc = {};
        depthTexDesc.size = {static_cast<uint32_t>(width_),
                             static_cast<uint32_t>(height_), 1};
        depthTexDesc.format = WGPUTextureFormat_Depth24Plus;
        depthTexDesc.usage = WGPUTextureUsage_RenderAttachment;
        depthTexDesc.dimension = WGPUTextureDimension_2D;
        depthTexDesc.mipLevelCount = 1;
        depthTexDesc.sampleCount = 1;

        depthTexture_ = wgpuDeviceCreateTexture(device_, &depthTexDesc);
        if (!depthTexture_) {
            fprintf(stderr, "Offscreen3DTexture: Failed to create depth texture\n");
            releaseTextures();
            return false;
        }

        WGPUTextureViewDescriptor depthViewDesc = {};
        depthViewDesc.format = WGPUTextureFormat_Depth24Plus;
        depthViewDesc.dimension = WGPUTextureViewDimension_2D;
        depthViewDesc.mipLevelCount = 1;
        depthViewDesc.arrayLayerCount = 1;
        depthTextureView_ = wgpuTextureCreateView(depthTexture_, &depthViewDesc);

        if (!depthTextureView_) {
            fprintf(stderr, "Offscreen3DTexture: Failed to create depth texture view\n");
            releaseTextures();
            return false;
        }
    }

    return true;
}

void Offscreen3DTexture::releaseTextures() {
    if (depthTextureView_) {
        wgpuTextureViewRelease(depthTextureView_);
        depthTextureView_ = nullptr;
    }
    if (depthTexture_) {
        wgpuTextureRelease(depthTexture_);
        depthTexture_ = nullptr;
    }
    if (colorTextureView_) {
        wgpuTextureViewRelease(colorTextureView_);
        colorTextureView_ = nullptr;
    }
    if (colorTexture_) {
        wgpuTextureRelease(colorTexture_);
        colorTexture_ = nullptr;
    }
}

bool Offscreen3DTexture::resize(int newWidth, int newHeight) {
    if (newWidth <= 0 || newHeight <= 0) {
        return false;
    }
    if (newWidth == width_ && newHeight == height_) {
        return true;  // No change needed
    }

    releaseTextures();
    width_ = newWidth;
    height_ = newHeight;
    return createTextures();
}

void Offscreen3DTexture::render(
    const Offscreen3DRenderCallback& callback,
    float clearR, float clearG, float clearB, float clearA) {

    if (!colorTextureView_ || !callback) {
        return;
    }

    // Create command encoder
    WGPUCommandEncoderDescriptor encoderDesc = {};
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device_, &encoderDesc);

    // Color attachment
    WGPURenderPassColorAttachment colorAttachment = {};
    colorAttachment.view = colorTextureView_;
    colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    colorAttachment.loadOp = WGPULoadOp_Clear;
    colorAttachment.storeOp = WGPUStoreOp_Store;
    colorAttachment.clearValue = {clearR, clearG, clearB, clearA};

    // Depth attachment (optional)
    WGPURenderPassDepthStencilAttachment depthAttachment = {};
    if (withDepth_ && depthTextureView_) {
        depthAttachment.view = depthTextureView_;
        depthAttachment.depthLoadOp = WGPULoadOp_Clear;
        depthAttachment.depthStoreOp = WGPUStoreOp_Store;
        depthAttachment.depthClearValue = 1.0f;
        depthAttachment.stencilLoadOp = WGPULoadOp_Undefined;
        depthAttachment.stencilStoreOp = WGPUStoreOp_Undefined;
    }

    // Render pass descriptor
    WGPURenderPassDescriptor renderPassDesc = {};
    renderPassDesc.colorAttachmentCount = 1;
    renderPassDesc.colorAttachments = &colorAttachment;
    if (withDepth_ && depthTextureView_) {
        renderPassDesc.depthStencilAttachment = &depthAttachment;
    }

    // Begin render pass
    WGPURenderPassEncoder renderPass = wgpuCommandEncoderBeginRenderPass(encoder, &renderPassDesc);

    // Set viewport
    wgpuRenderPassEncoderSetViewport(renderPass, 0, 0,
                                      static_cast<float>(width_),
                                      static_cast<float>(height_),
                                      0.0f, 1.0f);
    wgpuRenderPassEncoderSetScissorRect(renderPass, 0, 0,
                                         static_cast<uint32_t>(width_),
                                         static_cast<uint32_t>(height_));

    // Call user's render callback
    callback(renderPass, width_, height_);

    // End render pass
    wgpuRenderPassEncoderEnd(renderPass);
    wgpuRenderPassEncoderRelease(renderPass);

    // Submit
    WGPUCommandBufferDescriptor cmdDesc = {};
    WGPUCommandBuffer cmdBuffer = wgpuCommandEncoderFinish(encoder, &cmdDesc);
    wgpuQueueSubmit(queue_, 1, &cmdBuffer);

    // Cleanup
    wgpuCommandBufferRelease(cmdBuffer);
    wgpuCommandEncoderRelease(encoder);
}

#ifdef MGFX_HAS_GRAPHITE

sk_sp<SkImage> Offscreen3DTexture::makeImage(skgpu::graphite::Recorder* recorder) {
    if (!colorTexture_ || !recorder) {
        return nullptr;
    }

    // Wrap the WebGPU texture as a Skia BackendTexture
    skgpu::graphite::BackendTexture backendTexture =
        skgpu::graphite::BackendTextures::MakeDawn(colorTexture_);

    if (!backendTexture.isValid()) {
        fprintf(stderr, "Offscreen3DTexture: Failed to create BackendTexture\n");
        return nullptr;
    }

    // Map format to color type
    SkColorType colorType;
    switch (format_) {
        case WGPUTextureFormat_BGRA8Unorm:
            colorType = kBGRA_8888_SkColorType;
            break;
        case WGPUTextureFormat_RGBA8Unorm:
            colorType = kRGBA_8888_SkColorType;
            break;
        default:
            colorType = kBGRA_8888_SkColorType;
            break;
    }

    // Create SkImage from the backend texture
    // Using WrapTexture which creates a non-owning image reference
    sk_sp<SkImage> image = SkImages::WrapTexture(
        recorder,
        backendTexture,
        colorType,
        kPremul_SkAlphaType,
        SkColorSpace::MakeSRGB()
    );

    if (!image) {
        fprintf(stderr, "Offscreen3DTexture: Failed to wrap texture as SkImage\n");
        return nullptr;
    }

    return image;
}

sk_sp<SkImage> Offscreen3DTexture::makeImage(GraphiteRecorder* recorder) {
    if (!recorder) {
        return nullptr;
    }
    return makeImage(recorder->recorder());
}

#endif // MGFX_HAS_GRAPHITE

} // namespace mgfx
