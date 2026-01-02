#include "mgfx.h"

#define SDL_MAIN_HANDLED
#include "sdl3webgpu.h"
#include <SDL3/SDL.h>

#include <thread>
#include <mutex>
#include <queue>
#include <atomic>
#include <cstring>

namespace mgfx {

// Helper to convert const char* to WGPUStringView
static WGPUStringView toStringView(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

// Async request state
static WGPUAdapter g_requestedAdapter = nullptr;
static WGPUDevice g_requestedDevice = nullptr;

static void onAdapterRequestEnded(WGPURequestAdapterStatus status, WGPUAdapter adapter,
                                   WGPUStringView message, void*, void*) {
    if (status == WGPURequestAdapterStatus_Success) {
        g_requestedAdapter = adapter;
    } else {
        fprintf(stderr, "MGFX: Could not get WebGPU adapter: %.*s\n",
                (int)message.length, message.data);
    }
}

static void onDeviceRequestEnded(WGPURequestDeviceStatus status, WGPUDevice device,
                                  WGPUStringView message, void*, void*) {
    if (status == WGPURequestDeviceStatus_Success) {
        g_requestedDevice = device;
    } else {
        fprintf(stderr, "MGFX: Could not get WebGPU device: %.*s\n",
                (int)message.length, message.data);
    }
}

static void onDeviceError(WGPUDevice const*, WGPUErrorType type,
                          WGPUStringView message, void*, void*) {
    fprintf(stderr, "MGFX: WebGPU device error (%d): %.*s\n",
            type, (int)message.length, message.data);
}

struct Context::Impl {
    Config config;

    // SDL
    SDL_Window* window = nullptr;

    // WebGPU
    WGPUInstance instance = nullptr;
    WGPUSurface surface = nullptr;
    WGPUAdapter adapter = nullptr;
    WGPUDevice device = nullptr;
    WGPUQueue queue = nullptr;
    WGPUTextureFormat surfaceFormat = WGPUTextureFormat_Undefined;
    WGPUSurfaceConfiguration surfaceConfig = {};

    // Dimensions (atomic for thread safety)
    std::atomic<int> width_{0};
    std::atomic<int> height_{0};
    int windowWidth_ = 0;
    int windowHeight_ = 0;

    // Callbacks
    Context::RenderCallback renderCallback;
    Context::EventCallback eventCallback;

    // Thread state
    std::thread renderThread;
    std::atomic<bool> running{false};
    std::atomic<bool> shouldStop{false};

    // Update queue
    std::mutex updateMutex;
    std::queue<std::function<void()>> updateQueue;

    Impl(const Config& cfg) : config(cfg) {
        initSDL();
        initWebGPU();
    }

    ~Impl() {
        cleanup();
    }

    void initSDL() {
        SDL_Init(SDL_INIT_VIDEO);

        if (config.nativeView) {
            // Attach to existing native view
            SDL_PropertiesID props = SDL_CreateProperties();

#ifdef __APPLE__
            SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_COCOA_VIEW_POINTER, config.nativeView);
            if (config.nativeWindow) {
                SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_COCOA_WINDOW_POINTER, config.nativeWindow);
            }
#elif defined(_WIN32)
            SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_WIN32_HWND_POINTER, config.nativeView);
#endif
            SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, config.width);
            SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, config.height);
            SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true);

            window = SDL_CreateWindowWithProperties(props);
            SDL_DestroyProperties(props);
        } else {
            // Create standalone window
            window = SDL_CreateWindow(
                config.title,
                config.width,
                config.height,
                SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_RESIZABLE
            );
        }

        if (!window) {
            fprintf(stderr, "MGFX: Failed to create window: %s\n", SDL_GetError());
        }
    }

    void initWebGPU() {
        // Create instance
        instance = wgpuCreateInstance(nullptr);
        if (!instance) {
            fprintf(stderr, "MGFX: Could not create WebGPU instance\n");
            return;
        }

        // Get surface from SDL window
        surface = SDL_GetWGPUSurface(instance, window);

        // Request adapter
        WGPURequestAdapterOptions adapterOpts = {};
        adapterOpts.compatibleSurface = surface;

        g_requestedAdapter = nullptr;
        WGPURequestAdapterCallbackInfo adapterCbInfo = {};
        adapterCbInfo.callback = onAdapterRequestEnded;
        wgpuInstanceRequestAdapter(instance, &adapterOpts, adapterCbInfo);
        while (!g_requestedAdapter) {
            wgpuInstanceProcessEvents(instance);
        }
        adapter = g_requestedAdapter;

        // Request device
        WGPUDeviceDescriptor deviceDesc = {};
        deviceDesc.label = toStringView("MGFX Device");
        deviceDesc.defaultQueue.label = toStringView("MGFX Queue");

        WGPUUncapturedErrorCallbackInfo errorCbInfo = {};
        errorCbInfo.callback = onDeviceError;
        deviceDesc.uncapturedErrorCallbackInfo = errorCbInfo;

        g_requestedDevice = nullptr;
        WGPURequestDeviceCallbackInfo deviceCbInfo = {};
        deviceCbInfo.callback = onDeviceRequestEnded;
        wgpuAdapterRequestDevice(adapter, &deviceDesc, deviceCbInfo);
        while (!g_requestedDevice) {
            wgpuInstanceProcessEvents(instance);
        }
        device = g_requestedDevice;

        queue = wgpuDeviceGetQueue(device);

        // Configure surface
        WGPUSurfaceCapabilities caps = {};
        wgpuSurfaceGetCapabilities(surface, adapter, &caps);
        surfaceFormat = caps.formats[0];

        int w, h;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        width_ = w;
        height_ = h;

        SDL_GetWindowSize(window, &windowWidth_, &windowHeight_);

        surfaceConfig = {};
        surfaceConfig.device = device;
        surfaceConfig.format = surfaceFormat;
        surfaceConfig.usage = WGPUTextureUsage_RenderAttachment;
        surfaceConfig.width = w;
        surfaceConfig.height = h;
        surfaceConfig.presentMode = WGPUPresentMode_Fifo;  // Vsync
        surfaceConfig.alphaMode = WGPUCompositeAlphaMode_Auto;
        wgpuSurfaceConfigure(surface, &surfaceConfig);
    }

    void cleanup() {
        if (device) wgpuDeviceRelease(device);
        if (adapter) wgpuAdapterRelease(adapter);
        if (surface) wgpuSurfaceRelease(surface);
        if (instance) wgpuInstanceRelease(instance);
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
    }

    void processUpdates() {
        std::queue<std::function<void()>> pending;
        {
            std::lock_guard<std::mutex> lock(updateMutex);
            std::swap(pending, updateQueue);
        }
        while (!pending.empty()) {
            pending.front()();
            pending.pop();
        }
    }

    void processEvents() {
        SDL_Event sdlEvent;
        while (SDL_PollEvent(&sdlEvent)) {
            Event event;
            bool shouldDispatch = true;

            switch (sdlEvent.type) {
                case SDL_EVENT_QUIT:
                    event.type = Event::Type::Close;
                    shouldStop = true;
                    break;

                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    event.type = Event::Type::MouseDown;
                    event.x = sdlEvent.button.x;
                    event.y = sdlEvent.button.y;
                    event.button = sdlEvent.button.button;
                    break;

                case SDL_EVENT_MOUSE_BUTTON_UP:
                    event.type = Event::Type::MouseUp;
                    event.x = sdlEvent.button.x;
                    event.y = sdlEvent.button.y;
                    event.button = sdlEvent.button.button;
                    break;

                case SDL_EVENT_MOUSE_MOTION:
                    event.type = Event::Type::MouseMove;
                    event.x = sdlEvent.motion.x;
                    event.y = sdlEvent.motion.y;
                    event.deltaX = sdlEvent.motion.xrel;
                    event.deltaY = sdlEvent.motion.yrel;
                    break;

                case SDL_EVENT_MOUSE_WHEEL:
                    event.type = Event::Type::Scroll;
                    event.deltaX = sdlEvent.wheel.x;
                    event.deltaY = sdlEvent.wheel.y;
                    break;

                case SDL_EVENT_WINDOW_RESIZED:
                    event.type = Event::Type::Resize;
                    {
                        int w, h;
                        SDL_GetWindowSizeInPixels(window, &w, &h);
                        width_ = w;
                        height_ = h;
                        SDL_GetWindowSize(window, &windowWidth_, &windowHeight_);

                        surfaceConfig.width = w;
                        surfaceConfig.height = h;
                        wgpuSurfaceConfigure(surface, &surfaceConfig);

                        event.width = w;
                        event.height = h;
                    }
                    break;

                default:
                    shouldDispatch = false;
                    break;
            }

            if (shouldDispatch && eventCallback) {
                eventCallback(event);
            }
        }
    }

    void renderFrame() {
        // Get current texture
        WGPUSurfaceTexture surfaceTexture;
        wgpuSurfaceGetCurrentTexture(surface, &surfaceTexture);
        if (surfaceTexture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
            surfaceTexture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
            return;
        }

        // Create texture view
        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = surfaceFormat;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        WGPUTextureView targetView = wgpuTextureCreateView(surfaceTexture.texture, &viewDesc);

        // Create command encoder
        WGPUCommandEncoderDescriptor encoderDesc = {};
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, &encoderDesc);

        // Begin render pass
        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = targetView;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {0.05, 0.05, 0.05, 1.0};

        WGPURenderPassDescriptor renderPassDesc = {};
        renderPassDesc.colorAttachmentCount = 1;
        renderPassDesc.colorAttachments = &colorAttachment;

        WGPURenderPassEncoder renderPass = wgpuCommandEncoderBeginRenderPass(encoder, &renderPassDesc);

        // Call user's render callback
        if (renderCallback) {
            renderCallback(renderPass);
        }

        wgpuRenderPassEncoderEnd(renderPass);
        wgpuRenderPassEncoderRelease(renderPass);

        // Submit
        WGPUCommandBufferDescriptor cmdBufferDesc = {};
        WGPUCommandBuffer cmdBuffer = wgpuCommandEncoderFinish(encoder, &cmdBufferDesc);
        wgpuQueueSubmit(queue, 1, &cmdBuffer);

        // Present (vsync happens here with Fifo mode)
        wgpuSurfacePresent(surface);

        // Cleanup frame resources
        wgpuCommandBufferRelease(cmdBuffer);
        wgpuCommandEncoderRelease(encoder);
        wgpuTextureViewRelease(targetView);
        wgpuTextureRelease(surfaceTexture.texture);
    }

    void threadMain() {
        running = true;
        while (!shouldStop) {
            processUpdates();
            processEvents();
            renderFrame();
        }
        running = false;
    }
};

// Context implementation

Context::Context(const Config& config)
    : impl_(std::make_unique<Impl>(config)) {}

Context::~Context() {
    stop();
}

Context::Context(Context&&) noexcept = default;
Context& Context::operator=(Context&&) noexcept = default;

void Context::setRenderCallback(RenderCallback callback) {
    impl_->renderCallback = std::move(callback);
}

void Context::setEventCallback(EventCallback callback) {
    impl_->eventCallback = std::move(callback);
}

void Context::run() {
    impl_->running = true;
    impl_->shouldStop = false;
    while (!impl_->shouldStop) {
        impl_->processUpdates();
        impl_->processEvents();
        impl_->renderFrame();
    }
    impl_->running = false;
}

void Context::start() {
    if (impl_->running) return;
    impl_->shouldStop = false;
    impl_->renderThread = std::thread(&Impl::threadMain, impl_.get());
}

void Context::stop() {
    if (!impl_->running && !impl_->renderThread.joinable()) return;
    impl_->shouldStop = true;
    if (impl_->renderThread.joinable()) {
        impl_->renderThread.join();
    }
}

bool Context::isRunning() const {
    return impl_->running;
}

void Context::postUpdate(std::function<void()> fn) {
    std::lock_guard<std::mutex> lock(impl_->updateMutex);
    impl_->updateQueue.push(std::move(fn));
}

WGPUDevice Context::device() const {
    return impl_->device;
}

WGPUQueue Context::queue() const {
    return impl_->queue;
}

WGPUTextureFormat Context::surfaceFormat() const {
    return impl_->surfaceFormat;
}

int Context::width() const {
    return impl_->width_;
}

int Context::height() const {
    return impl_->height_;
}

} // namespace mgfx
