#include "mgfx_camera.h"
#include <SDL3/SDL_camera.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_log.h>
#include <cstring>

namespace mgfx {

namespace {

// Convert SDL position to MGFX position
CameraPosition toMGFXPosition(SDL_CameraPosition pos) {
    switch (pos) {
        case SDL_CAMERA_POSITION_FRONT_FACING:
            return CameraPosition::FrontFacing;
        case SDL_CAMERA_POSITION_BACK_FACING:
            return CameraPosition::BackFacing;
        default:
            return CameraPosition::Unknown;
    }
}

// Lazy-initialize SDL camera subsystem (avoids AVCaptureDeviceTypeExternal warning
// when camera isn't used)
void ensureCameraSubsystemInit() {
    static bool initialized = false;
    if (!initialized) {
        SDL_InitSubSystem(SDL_INIT_CAMERA);
        initialized = true;
    }
}

} // namespace

// Implementation struct containing SDL types
struct Camera::Impl {
    SDL_Camera* camera = nullptr;
    WGPUTexture texture = nullptr;
    WGPUTextureView textureView = nullptr;

    int width = 0;
    int height = 0;
    SDL_PixelFormat format = SDL_PIXELFORMAT_UNKNOWN;

    std::vector<uint8_t> bgraBuffer;

    ~Impl() {
        releaseTexture();
        if (camera) {
            SDL_CloseCamera(camera);
        }
    }

    void releaseTexture() {
        if (textureView) {
            wgpuTextureViewRelease(textureView);
            textureView = nullptr;
        }
        if (texture) {
            wgpuTextureRelease(texture);
            texture = nullptr;
        }
    }

    void createTexture(WGPUDevice device, int w, int h) {
        releaseTexture();

        WGPUTextureDescriptor desc = {};
        desc.size = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
        desc.mipLevelCount = 1;
        desc.sampleCount = 1;
        desc.dimension = WGPUTextureDimension_2D;
        desc.format = WGPUTextureFormat_BGRA8Unorm;
        desc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        texture = wgpuDeviceCreateTexture(device, &desc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_BGRA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        textureView = wgpuTextureCreateView(texture, &viewDesc);
    }

    void convertToBGRA(const SDL_Surface* frame) {
        const int w = frame->w;
        const int h = frame->h;
        const size_t size = static_cast<size_t>(w * h * 4);

        if (bgraBuffer.size() != size) {
            bgraBuffer.resize(size);
        }

        const uint8_t* src = static_cast<const uint8_t*>(frame->pixels);
        uint8_t* dst = bgraBuffer.data();
        const int pitch = frame->pitch;

        switch (frame->format) {
            case SDL_PIXELFORMAT_BGRA32:
            case SDL_PIXELFORMAT_BGRX32:
                for (int y = 0; y < h; ++y) {
                    std::memcpy(dst + y * w * 4, src + y * pitch, static_cast<size_t>(w * 4));
                }
                break;

            case SDL_PIXELFORMAT_RGBA32:
            case SDL_PIXELFORMAT_RGBX32:
                for (int y = 0; y < h; ++y) {
                    const uint8_t* row = src + y * pitch;
                    uint8_t* dstRow = dst + y * w * 4;
                    for (int x = 0; x < w; ++x) {
                        dstRow[x * 4 + 0] = row[x * 4 + 2];
                        dstRow[x * 4 + 1] = row[x * 4 + 1];
                        dstRow[x * 4 + 2] = row[x * 4 + 0];
                        dstRow[x * 4 + 3] = row[x * 4 + 3];
                    }
                }
                break;

            case SDL_PIXELFORMAT_RGB24:
                for (int y = 0; y < h; ++y) {
                    const uint8_t* row = src + y * pitch;
                    uint8_t* dstRow = dst + y * w * 4;
                    for (int x = 0; x < w; ++x) {
                        dstRow[x * 4 + 0] = row[x * 3 + 2];
                        dstRow[x * 4 + 1] = row[x * 3 + 1];
                        dstRow[x * 4 + 2] = row[x * 3 + 0];
                        dstRow[x * 4 + 3] = 255;
                    }
                }
                break;

            case SDL_PIXELFORMAT_BGR24:
                for (int y = 0; y < h; ++y) {
                    const uint8_t* row = src + y * pitch;
                    uint8_t* dstRow = dst + y * w * 4;
                    for (int x = 0; x < w; ++x) {
                        dstRow[x * 4 + 0] = row[x * 3 + 0];
                        dstRow[x * 4 + 1] = row[x * 3 + 1];
                        dstRow[x * 4 + 2] = row[x * 3 + 2];
                        dstRow[x * 4 + 3] = 255;
                    }
                }
                break;

            case SDL_PIXELFORMAT_YUY2:
                for (int y = 0; y < h; ++y) {
                    const uint8_t* row = src + y * pitch;
                    uint8_t* dstRow = dst + y * w * 4;
                    for (int x = 0; x < w; x += 2) {
                        int y0 = row[x * 2 + 0];
                        int u  = row[x * 2 + 1];
                        int y1 = row[x * 2 + 2];
                        int v  = row[x * 2 + 3];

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

            case SDL_PIXELFORMAT_UYVY:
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
                for (size_t i = 0; i < size; i += 4) {
                    dst[i + 0] = 255;
                    dst[i + 1] = 0;
                    dst[i + 2] = 255;
                    dst[i + 3] = 255;
                }
                break;
        }
    }
};

std::vector<Camera::Info> Camera::enumerate() {
    ensureCameraSubsystemInit();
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
        info.id = static_cast<CameraID>(ids[i]);
        const char* name = SDL_GetCameraName(ids[i]);
        info.name = name ? name : "Unknown Camera";
        info.position = toMGFXPosition(SDL_GetCameraPosition(ids[i]));
        result.push_back(std::move(info));
    }

    SDL_free(ids);
    return result;
}

Camera::Camera() : impl_(std::make_unique<Impl>()) {}

Camera::~Camera() = default;

Camera::Camera(Camera&&) noexcept = default;
Camera& Camera::operator=(Camera&&) noexcept = default;

bool Camera::open(CameraID id) {
    ensureCameraSubsystemInit();
    close();

    SDL_CameraID sdlId = static_cast<SDL_CameraID>(id);

    // If id is 0, use first available camera
    if (sdlId == 0) {
        int count = 0;
        SDL_CameraID* ids = SDL_GetCameras(&count);
        if (!ids || count == 0) {
            SDL_free(ids);
            return false;
        }
        sdlId = ids[0];
        SDL_free(ids);
    }

    // Request BGRA format for direct WebGPU upload
    SDL_CameraSpec spec = {};
    spec.format = SDL_PIXELFORMAT_BGRA32;
    spec.width = 1280;
    spec.height = 720;
    spec.framerate_numerator = 30;
    spec.framerate_denominator = 1;

    impl_->camera = SDL_OpenCamera(sdlId, &spec);
    if (!impl_->camera) {
        return false;
    }

    return true;
}

void Camera::close() {
    impl_->releaseTexture();

    if (impl_->camera) {
        SDL_CloseCamera(impl_->camera);
        impl_->camera = nullptr;
    }

    impl_->width = 0;
    impl_->height = 0;
    impl_->format = SDL_PIXELFORMAT_UNKNOWN;
    impl_->bgraBuffer.clear();
}

bool Camera::isOpen() const {
    return impl_->camera != nullptr;
}

Camera::PermissionState Camera::permissionState() const {
    if (!impl_->camera) {
        return PermissionState::Denied;
    }

    switch (SDL_GetCameraPermissionState(impl_->camera)) {
        case SDL_CAMERA_PERMISSION_STATE_PENDING:
            return PermissionState::Pending;
        case SDL_CAMERA_PERMISSION_STATE_APPROVED:
            return PermissionState::Approved;
        case SDL_CAMERA_PERMISSION_STATE_DENIED:
        default:
            return PermissionState::Denied;
    }
}

int Camera::width() const {
    return impl_->width;
}

int Camera::height() const {
    return impl_->height;
}

PixelFormat Camera::pixelFormat() const {
    return static_cast<PixelFormat>(impl_->format);
}

WGPUTexture Camera::texture() const {
    return impl_->texture;
}

WGPUTextureView Camera::textureView() const {
    return impl_->textureView;
}

std::string Camera::name() const {
    if (!impl_->camera) return "";
    SDL_CameraID id = SDL_GetCameraID(impl_->camera);
    const char* name = SDL_GetCameraName(id);
    return name ? name : "Unknown";
}

bool Camera::updateTexture(WGPUDevice device, WGPUQueue queue) {
    if (!impl_->camera) return false;

    if (permissionState() != PermissionState::Approved) {
        return false;
    }

    Uint64 timestamp = 0;
    SDL_Surface* frame = SDL_AcquireCameraFrame(impl_->camera, &timestamp);
    if (!frame) {
        return false;
    }

    if (impl_->format == SDL_PIXELFORMAT_UNKNOWN) {
        SDL_CameraSpec spec;
        if (SDL_GetCameraFormat(impl_->camera, &spec)) {
            impl_->format = spec.format;
        }
    }

    if (frame->w != impl_->width || frame->h != impl_->height) {
        impl_->width = frame->w;
        impl_->height = frame->h;
        impl_->createTexture(device, impl_->width, impl_->height);
    }

    impl_->convertToBGRA(frame);

    WGPUExtent3D size = {
        static_cast<uint32_t>(impl_->width),
        static_cast<uint32_t>(impl_->height),
        1
    };

    WGPUTexelCopyBufferLayout layout = {};
    layout.bytesPerRow = static_cast<uint32_t>(impl_->width * 4);
    layout.rowsPerImage = static_cast<uint32_t>(impl_->height);

    WGPUTexelCopyTextureInfo destInfo = {};
    destInfo.texture = impl_->texture;

    wgpuQueueWriteTexture(queue, &destInfo, impl_->bgraBuffer.data(),
                          impl_->bgraBuffer.size(), &layout, &size);

    SDL_ReleaseCameraFrame(impl_->camera, frame);

    return true;
}

} // namespace mgfx
