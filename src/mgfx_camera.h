#pragma once

/**
 * @ingroup Optional
 * @file mgfx_camera.h
 * @brief Camera capture via SDL3 with WebGPU texture output
 *
 * Camera capture wrapper using SDL3's camera API.
 * Provides WebGPU texture output for easy rendering.
 *
 * Enable with CMake option: `-DMGFX_ENABLE_CAMERA=ON`
 */

#include "mgfx_types.h"
#include <SDL3/SDL_camera.h>
#include <webgpu/webgpu.h>
#include <string>
#include <vector>

namespace mgfx {
class MGFX_API Camera {
public:
    // Camera device information
    struct Info {
        SDL_CameraID id;
        std::string name;
        SDL_CameraPosition position;  // Front/back facing
    };

    // Permission state for camera access
    enum class PermissionState {
        Pending,   // Waiting for user approval
        Approved,  // User approved, camera ready
        Denied     // User denied access
    };

    // Enumerate available camera devices
    static std::vector<Info> enumerate();

    Camera();
    ~Camera();

    // Non-copyable
    Camera(const Camera&) = delete;
    Camera& operator=(const Camera&) = delete;

    // Open camera device (0 = first available)
    // Returns false if camera cannot be opened
    bool open(SDL_CameraID id = 0);

    // Close camera and release resources
    void close();

    // Check if camera is open
    bool isOpen() const { return camera_ != nullptr; }

    // Get current permission state
    PermissionState permissionState() const;

    // Check if camera is approved and ready for frame capture
    bool isApproved() const { return permissionState() == PermissionState::Approved; }

    // Get frame dimensions (valid after approval and first frame)
    int width() const { return width_; }
    int height() const { return height_; }

    // Get camera format info
    SDL_PixelFormat pixelFormat() const { return format_; }

    // Acquire frame from camera, convert to BGRA8, upload to WebGPU texture
    // Returns true if a new frame was uploaded
    // Creates texture on first successful frame acquisition
    bool updateTexture(WGPUDevice device, WGPUQueue queue);

    // Get WebGPU texture (nullptr until first frame)
    WGPUTexture texture() const { return texture_; }
    WGPUTextureView textureView() const { return textureView_; }

    // Get camera name
    std::string name() const;

private:
    void releaseTexture();
    void createTexture(WGPUDevice device, int w, int h);
    void convertToBGRA(const SDL_Surface* frame);

    SDL_Camera* camera_ = nullptr;
    WGPUTexture texture_ = nullptr;
    WGPUTextureView textureView_ = nullptr;

    int width_ = 0;
    int height_ = 0;
    SDL_PixelFormat format_ = SDL_PIXELFORMAT_UNKNOWN;

    // Buffer for pixel format conversion
    std::vector<uint8_t> bgraBuffer_;
};

} // namespace mgfx
