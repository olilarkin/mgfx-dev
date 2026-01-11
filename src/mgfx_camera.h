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
#include <webgpu/webgpu.h>
#include <memory>
#include <string>
#include <vector>

namespace mgfx {

/// Opaque camera device ID (platform-specific)
using CameraID = uint32_t;

/// Opaque pixel format ID (platform-specific)
using PixelFormat = uint32_t;

/// Camera position (front/back facing)
enum class CameraPosition {
    Unknown = 0,
    FrontFacing = 1,
    BackFacing = 2
};

class MGFX_API Camera {
public:
    /// Camera device information
    struct Info {
        CameraID id;
        std::string name;
        CameraPosition position;
    };

    /// Permission state for camera access
    enum class PermissionState {
        Pending,   ///< Waiting for user approval
        Approved,  ///< User approved, camera ready
        Denied     ///< User denied access
    };

    /// Enumerate available camera devices
    static std::vector<Info> enumerate();

    Camera();
    ~Camera();

    // Non-copyable, movable
    Camera(const Camera&) = delete;
    Camera& operator=(const Camera&) = delete;
    Camera(Camera&&) noexcept;
    Camera& operator=(Camera&&) noexcept;

    /// Open camera device (0 = first available)
    /// @return false if camera cannot be opened
    bool open(CameraID id = 0);

    /// Close camera and release resources
    void close();

    /// Check if camera is open
    bool isOpen() const;

    /// Get current permission state
    PermissionState permissionState() const;

    /// Check if camera is approved and ready for frame capture
    bool isApproved() const { return permissionState() == PermissionState::Approved; }

    /// Get frame dimensions (valid after approval and first frame)
    int width() const;
    int height() const;

    /// Get camera pixel format (platform-specific value)
    PixelFormat pixelFormat() const;

    /// Acquire frame from camera, convert to BGRA8, upload to WebGPU texture
    /// @return true if a new frame was uploaded
    /// Creates texture on first successful frame acquisition
    bool updateTexture(WGPUDevice device, WGPUQueue queue);

    /// Get WebGPU texture (nullptr until first frame)
    WGPUTexture texture() const;
    WGPUTextureView textureView() const;

    /// Get camera name
    std::string name() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
