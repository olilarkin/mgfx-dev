#include "mgfx_camera.h"
#include <SDL3/SDL_log.h>
#include <cstring>

namespace mgfx {

std::vector<Camera::Info> Camera::enumerate() {
    std::vector<Info> result;

    int count = 0;
    SDL_CameraID* ids = SDL_GetCameras(&count);
    if (!ids || count == 0) {
        SDL_free(ids);
        return result;
    }

    result.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        Info info;
        info.id = ids[i];
        const char* name = SDL_GetCameraName(ids[i]);
        info.name = name ? name : "Unknown Camera";
        info.position = SDL_GetCameraPosition(ids[i]);
        result.push_back(std::move(info));
    }

    SDL_free(ids);
    return result;
}

Camera::Camera() = default;

Camera::~Camera() {
    close();
}

bool Camera::open(SDL_CameraID id) {
    close();

    // If id is 0, use first available camera
    if (id == 0) {
        int count = 0;
        SDL_CameraID* ids = SDL_GetCameras(&count);
        if (!ids || count == 0) {
            SDL_free(ids);
            return false;
        }
        id = ids[0];
        SDL_free(ids);
    }

    // Request BGRA format for direct WebGPU upload
    // SDL will convert if the camera doesn't support it natively
    SDL_CameraSpec spec = {};
    spec.format = SDL_PIXELFORMAT_BGRA32;
    spec.width = 1280;   // Preferred resolution
    spec.height = 720;
    spec.framerate_numerator = 30;
    spec.framerate_denominator = 1;

    camera_ = SDL_OpenCamera(id, &spec);
    if (!camera_) {
        return false;
    }

    return true;
}

void Camera::close() {
    releaseTexture();

    if (camera_) {
        SDL_CloseCamera(camera_);
        camera_ = nullptr;
    }

    width_ = 0;
    height_ = 0;
    format_ = SDL_PIXELFORMAT_UNKNOWN;
    bgraBuffer_.clear();
}

Camera::PermissionState Camera::permissionState() const {
    if (!camera_) {
        return PermissionState::Denied;
    }

    switch (SDL_GetCameraPermissionState(camera_)) {
        case SDL_CAMERA_PERMISSION_STATE_PENDING:
            return PermissionState::Pending;
        case SDL_CAMERA_PERMISSION_STATE_APPROVED:
            return PermissionState::Approved;
        case SDL_CAMERA_PERMISSION_STATE_DENIED:
        default:
            return PermissionState::Denied;
    }
}

std::string Camera::name() const {
    if (!camera_) return "";
    SDL_CameraID id = SDL_GetCameraID(camera_);
    const char* name = SDL_GetCameraName(id);
    return name ? name : "Unknown";
}

void Camera::releaseTexture() {
    if (textureView_) {
        wgpuTextureViewRelease(textureView_);
        textureView_ = nullptr;
    }
    if (texture_) {
        wgpuTextureRelease(texture_);
        texture_ = nullptr;
    }
}

void Camera::createTexture(WGPUDevice device, int w, int h) {
    releaseTexture();

    WGPUTextureDescriptor desc = {};
    desc.size = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
    desc.mipLevelCount = 1;
    desc.sampleCount = 1;
    desc.dimension = WGPUTextureDimension_2D;
    desc.format = WGPUTextureFormat_BGRA8Unorm;
    desc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    texture_ = wgpuDeviceCreateTexture(device, &desc);

    WGPUTextureViewDescriptor viewDesc = {};
    viewDesc.format = WGPUTextureFormat_BGRA8Unorm;
    viewDesc.dimension = WGPUTextureViewDimension_2D;
    viewDesc.mipLevelCount = 1;
    viewDesc.arrayLayerCount = 1;
    textureView_ = wgpuTextureCreateView(texture_, &viewDesc);
}

// Convert various pixel formats to BGRA
void Camera::convertToBGRA(const SDL_Surface* frame) {
    const int w = frame->w;
    const int h = frame->h;
    const size_t size = static_cast<size_t>(w * h * 4);

    if (bgraBuffer_.size() != size) {
        bgraBuffer_.resize(size);
    }

    const uint8_t* src = static_cast<const uint8_t*>(frame->pixels);
    uint8_t* dst = bgraBuffer_.data();
    const int pitch = frame->pitch;

    switch (frame->format) {
        case SDL_PIXELFORMAT_BGRA32:
        case SDL_PIXELFORMAT_BGRX32:
            // Already BGRA, just copy
            for (int y = 0; y < h; ++y) {
                std::memcpy(dst + y * w * 4, src + y * pitch, static_cast<size_t>(w * 4));
            }
            break;

        case SDL_PIXELFORMAT_RGBA32:
        case SDL_PIXELFORMAT_RGBX32:
            // RGBA -> BGRA (swap R and B)
            for (int y = 0; y < h; ++y) {
                const uint8_t* row = src + y * pitch;
                uint8_t* dstRow = dst + y * w * 4;
                for (int x = 0; x < w; ++x) {
                    dstRow[x * 4 + 0] = row[x * 4 + 2]; // B <- R
                    dstRow[x * 4 + 1] = row[x * 4 + 1]; // G
                    dstRow[x * 4 + 2] = row[x * 4 + 0]; // R <- B
                    dstRow[x * 4 + 3] = row[x * 4 + 3]; // A
                }
            }
            break;

        case SDL_PIXELFORMAT_RGB24:
            // RGB24 -> BGRA
            for (int y = 0; y < h; ++y) {
                const uint8_t* row = src + y * pitch;
                uint8_t* dstRow = dst + y * w * 4;
                for (int x = 0; x < w; ++x) {
                    dstRow[x * 4 + 0] = row[x * 3 + 2]; // B <- R
                    dstRow[x * 4 + 1] = row[x * 3 + 1]; // G
                    dstRow[x * 4 + 2] = row[x * 3 + 0]; // R <- B
                    dstRow[x * 4 + 3] = 255;           // A
                }
            }
            break;

        case SDL_PIXELFORMAT_BGR24:
            // BGR24 -> BGRA
            for (int y = 0; y < h; ++y) {
                const uint8_t* row = src + y * pitch;
                uint8_t* dstRow = dst + y * w * 4;
                for (int x = 0; x < w; ++x) {
                    dstRow[x * 4 + 0] = row[x * 3 + 0]; // B
                    dstRow[x * 4 + 1] = row[x * 3 + 1]; // G
                    dstRow[x * 4 + 2] = row[x * 3 + 2]; // R
                    dstRow[x * 4 + 3] = 255;           // A
                }
            }
            break;

        case SDL_PIXELFORMAT_YUY2:
            // YUYV packed format: Y0 U Y1 V (2 pixels per 4 bytes)
            for (int y = 0; y < h; ++y) {
                const uint8_t* row = src + y * pitch;
                uint8_t* dstRow = dst + y * w * 4;
                for (int x = 0; x < w; x += 2) {
                    int y0 = row[x * 2 + 0];
                    int u  = row[x * 2 + 1];
                    int y1 = row[x * 2 + 2];
                    int v  = row[x * 2 + 3];

                    // YUV to RGB conversion
                    int c0 = y0 - 16;
                    int c1 = y1 - 16;
                    int d = u - 128;
                    int e = v - 128;

                    auto clamp = [](int val) -> uint8_t {
                        return static_cast<uint8_t>(val < 0 ? 0 : (val > 255 ? 255 : val));
                    };

                    // First pixel (BGRA)
                    dstRow[x * 4 + 0] = clamp((298 * c0 + 516 * d + 128) >> 8);           // B
                    dstRow[x * 4 + 1] = clamp((298 * c0 - 100 * d - 208 * e + 128) >> 8); // G
                    dstRow[x * 4 + 2] = clamp((298 * c0 + 409 * e + 128) >> 8);           // R
                    dstRow[x * 4 + 3] = 255;                                              // A

                    // Second pixel (BGRA)
                    if (x + 1 < w) {
                        dstRow[(x + 1) * 4 + 0] = clamp((298 * c1 + 516 * d + 128) >> 8);
                        dstRow[(x + 1) * 4 + 1] = clamp((298 * c1 - 100 * d - 208 * e + 128) >> 8);
                        dstRow[(x + 1) * 4 + 2] = clamp((298 * c1 + 409 * e + 128) >> 8);
                        dstRow[(x + 1) * 4 + 3] = 255;
                    }
                }
            }
            break;

        case SDL_PIXELFORMAT_UYVY:
            // UYVY packed format: U Y0 V Y1 (2 pixels per 4 bytes)
            for (int y = 0; y < h; ++y) {
                const uint8_t* row = src + y * pitch;
                uint8_t* dstRow = dst + y * w * 4;
                for (int x = 0; x < w; x += 2) {
                    int u  = row[x * 2 + 0];
                    int y0 = row[x * 2 + 1];
                    int v  = row[x * 2 + 2];
                    int y1 = row[x * 2 + 3];

                    int c0 = y0 - 16;
                    int c1 = y1 - 16;
                    int d = u - 128;
                    int e = v - 128;

                    auto clamp = [](int val) -> uint8_t {
                        return static_cast<uint8_t>(val < 0 ? 0 : (val > 255 ? 255 : val));
                    };

                    dstRow[x * 4 + 0] = clamp((298 * c0 + 516 * d + 128) >> 8);
                    dstRow[x * 4 + 1] = clamp((298 * c0 - 100 * d - 208 * e + 128) >> 8);
                    dstRow[x * 4 + 2] = clamp((298 * c0 + 409 * e + 128) >> 8);
                    dstRow[x * 4 + 3] = 255;

                    if (x + 1 < w) {
                        dstRow[(x + 1) * 4 + 0] = clamp((298 * c1 + 516 * d + 128) >> 8);
                        dstRow[(x + 1) * 4 + 1] = clamp((298 * c1 - 100 * d - 208 * e + 128) >> 8);
                        dstRow[(x + 1) * 4 + 2] = clamp((298 * c1 + 409 * e + 128) >> 8);
                        dstRow[(x + 1) * 4 + 3] = 255;
                    }
                }
            }
            break;

        case SDL_PIXELFORMAT_NV12:
            // NV12: Y plane followed by interleaved UV plane
            {
                const uint8_t* yPlane = src;
                const uint8_t* uvPlane = src + pitch * h;

                for (int y = 0; y < h; ++y) {
                    const uint8_t* yRow = yPlane + y * pitch;
                    const uint8_t* uvRow = uvPlane + (y / 2) * pitch;
                    uint8_t* dstRow = dst + y * w * 4;

                    for (int x = 0; x < w; ++x) {
                        int yVal = yRow[x];
                        int u = uvRow[(x / 2) * 2 + 0];
                        int v = uvRow[(x / 2) * 2 + 1];

                        int c = yVal - 16;
                        int d = u - 128;
                        int e = v - 128;

                        auto clamp = [](int val) -> uint8_t {
                            return static_cast<uint8_t>(val < 0 ? 0 : (val > 255 ? 255 : val));
                        };

                        dstRow[x * 4 + 0] = clamp((298 * c + 516 * d + 128) >> 8);
                        dstRow[x * 4 + 1] = clamp((298 * c - 100 * d - 208 * e + 128) >> 8);
                        dstRow[x * 4 + 2] = clamp((298 * c + 409 * e + 128) >> 8);
                        dstRow[x * 4 + 3] = 255;
                    }
                }
            }
            break;

        default:
            // Unknown format - fill with magenta for debugging
            for (size_t i = 0; i < size; i += 4) {
                dst[i + 0] = 255; // B
                dst[i + 1] = 0;   // G
                dst[i + 2] = 255; // R
                dst[i + 3] = 255; // A
            }
            break;
    }
}

bool Camera::updateTexture(WGPUDevice device, WGPUQueue queue) {
    if (!camera_) return false;

    // Check permission
    if (permissionState() != PermissionState::Approved) {
        return false;
    }

    // Try to acquire a frame (non-blocking)
    Uint64 timestamp = 0;
    SDL_Surface* frame = SDL_AcquireCameraFrame(camera_, &timestamp);
    if (!frame) {
        return false;  // No frame available yet
    }

    // Get actual format from camera if not set
    if (format_ == SDL_PIXELFORMAT_UNKNOWN) {
        SDL_CameraSpec spec;
        if (SDL_GetCameraFormat(camera_, &spec)) {
            format_ = spec.format;
        }
    }

    // Check if dimensions changed (or first frame)
    if (frame->w != width_ || frame->h != height_) {
        width_ = frame->w;
        height_ = frame->h;
        createTexture(device, width_, height_);
    }

    // Convert to BGRA
    convertToBGRA(frame);

    // Upload to texture
    WGPUExtent3D size = {
        static_cast<uint32_t>(width_),
        static_cast<uint32_t>(height_),
        1
    };

    WGPUTexelCopyBufferLayout layout = {};
    layout.bytesPerRow = static_cast<uint32_t>(width_ * 4);
    layout.rowsPerImage = static_cast<uint32_t>(height_);

    WGPUTexelCopyTextureInfo destInfo = {};
    destInfo.texture = texture_;

    wgpuQueueWriteTexture(queue, &destInfo, bgraBuffer_.data(),
                          bgraBuffer_.size(), &layout, &size);

    // Release the frame back to SDL
    SDL_ReleaseCameraFrame(camera_, frame);

    return true;
}

} // namespace mgfx
