#include "mgfx.h"

#define SDL_MAIN_HANDLED
#include "sdl3webgpu.h"
#include <SDL3/SDL.h>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_wgpu.h>
#endif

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

#ifdef MGFX_HAS_IMGUI
    // ImGui state
    bool imguiEnabled = false;
    ImGuiContext* imguiContext = nullptr;
    Context::ImGuiCallback imguiCallback;
#endif

    Impl(const Config& cfg) : config(cfg) {
        initSDL();
        initWebGPU();
#ifdef MGFX_HAS_IMGUI
        if (config.enableImGui) {
            initImGui();
        }
#endif
    }

    ~Impl() {
#ifdef MGFX_HAS_IMGUI
        shutdownImGui();
#endif
        cleanup();
    }

    void initSDL() {
        SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD);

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
        // Use linear format - Skia outputs sRGB-encoded values that should pass through unchanged
        surfaceFormat = WGPUTextureFormat_Undefined;
        for (size_t i = 0; i < caps.formatCount; i++) {
            // Prefer linear formats to avoid double gamma
            if (caps.formats[i] == WGPUTextureFormat_BGRA8Unorm ||
                caps.formats[i] == WGPUTextureFormat_RGBA8Unorm) {
                surfaceFormat = caps.formats[i];
                break;
            }
        }
        // Fall back to first format if no linear found
        if (surfaceFormat == WGPUTextureFormat_Undefined) {
            surfaceFormat = caps.formats[0];
        }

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

#ifdef MGFX_HAS_IMGUI
    void initImGui() {
        imguiContext = ImGui::CreateContext();
        ImGui::StyleColorsDark();

        // Platform backend
        ImGui_ImplSDL3_InitForOther(window);

        // Renderer backend
        ImGui_ImplWGPU_InitInfo init_info{};
        init_info.Device = device;
        init_info.NumFramesInFlight = 3;
        init_info.RenderTargetFormat = static_cast<WGPUTextureFormat>(surfaceFormat);
        ImGui_ImplWGPU_Init(&init_info);

        imguiEnabled = true;
    }

    void shutdownImGui() {
        if (!imguiEnabled) return;
        ImGui_ImplWGPU_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext(imguiContext);
        imguiContext = nullptr;
        imguiEnabled = false;
    }

    bool isMouseEvent(Event::Type type) const {
        return type == Event::Type::MouseMotion ||
               type == Event::Type::MouseButtonDown ||
               type == Event::Type::MouseButtonUp ||
               type == Event::Type::MouseWheel;
    }

    bool isKeyboardEvent(Event::Type type) const {
        return type == Event::Type::KeyDown ||
               type == Event::Type::KeyUp ||
               type == Event::Type::TextInput ||
               type == Event::Type::TextEditing;
    }
#endif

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
#ifdef MGFX_HAS_IMGUI
            // ImGui gets raw SDL event first
            if (imguiEnabled) {
                ImGui_ImplSDL3_ProcessEvent(&sdlEvent);
            }
#endif

            Event event = {};
            event.timestamp = sdlEvent.common.timestamp;
            bool shouldDispatch = true;

            switch (sdlEvent.type) {
                // ============ Application Events ============
                case SDL_EVENT_QUIT:
                    event.type = Event::Type::Quit;
                    shouldStop = true;
                    break;

                case SDL_EVENT_TERMINATING:
                    event.type = Event::Type::Terminating;
                    break;

                case SDL_EVENT_LOW_MEMORY:
                    event.type = Event::Type::LowMemory;
                    break;

                case SDL_EVENT_WILL_ENTER_BACKGROUND:
                    event.type = Event::Type::WillEnterBackground;
                    break;

                case SDL_EVENT_DID_ENTER_BACKGROUND:
                    event.type = Event::Type::DidEnterBackground;
                    break;

                case SDL_EVENT_WILL_ENTER_FOREGROUND:
                    event.type = Event::Type::WillEnterForeground;
                    break;

                case SDL_EVENT_DID_ENTER_FOREGROUND:
                    event.type = Event::Type::DidEnterForeground;
                    break;

                case SDL_EVENT_LOCALE_CHANGED:
                    event.type = Event::Type::LocaleChanged;
                    break;

                case SDL_EVENT_SYSTEM_THEME_CHANGED:
                    event.type = Event::Type::SystemThemeChanged;
                    break;

                // ============ Display Events ============
                case SDL_EVENT_DISPLAY_ADDED:
                    event.type = Event::Type::DisplayAdded;
                    event.display.displayID = sdlEvent.display.displayID;
                    break;

                case SDL_EVENT_DISPLAY_REMOVED:
                    event.type = Event::Type::DisplayRemoved;
                    event.display.displayID = sdlEvent.display.displayID;
                    break;

                case SDL_EVENT_DISPLAY_MOVED:
                    event.type = Event::Type::DisplayMoved;
                    event.display.displayID = sdlEvent.display.displayID;
                    break;

                case SDL_EVENT_DISPLAY_ORIENTATION:
                    event.type = Event::Type::DisplayOrientation;
                    event.display.displayID = sdlEvent.display.displayID;
                    event.display.orientation = static_cast<DisplayOrientation>(sdlEvent.display.data1);
                    break;

                case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED:
                    event.type = Event::Type::DisplayContentScaleChanged;
                    event.display.displayID = sdlEvent.display.displayID;
                    break;

                // ============ Window Events ============
                case SDL_EVENT_WINDOW_SHOWN:
                    event.type = Event::Type::WindowShown;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_HIDDEN:
                    event.type = Event::Type::WindowHidden;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_EXPOSED:
                    event.type = Event::Type::WindowExposed;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_MOVED:
                    event.type = Event::Type::WindowMoved;
                    event.windowID = sdlEvent.window.windowID;
                    event.window.data1 = sdlEvent.window.data1;
                    event.window.data2 = sdlEvent.window.data2;
                    break;

                case SDL_EVENT_WINDOW_RESIZED:
                    event.type = Event::Type::WindowResized;
                    event.windowID = sdlEvent.window.windowID;
                    event.window.data1 = sdlEvent.window.data1;
                    event.window.data2 = sdlEvent.window.data2;
                    // Reconfigure surface
                    {
                        int w, h;
                        SDL_GetWindowSizeInPixels(window, &w, &h);
                        width_ = w;
                        height_ = h;
                        SDL_GetWindowSize(window, &windowWidth_, &windowHeight_);
                        surfaceConfig.width = w;
                        surfaceConfig.height = h;
                        wgpuSurfaceConfigure(surface, &surfaceConfig);
                    }
                    break;

                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                    event.type = Event::Type::WindowPixelSizeChanged;
                    event.windowID = sdlEvent.window.windowID;
                    event.window.data1 = sdlEvent.window.data1;
                    event.window.data2 = sdlEvent.window.data2;
                    break;

                case SDL_EVENT_WINDOW_MINIMIZED:
                    event.type = Event::Type::WindowMinimized;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_MAXIMIZED:
                    event.type = Event::Type::WindowMaximized;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_RESTORED:
                    event.type = Event::Type::WindowRestored;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_MOUSE_ENTER:
                    event.type = Event::Type::WindowMouseEnter;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_MOUSE_LEAVE:
                    event.type = Event::Type::WindowMouseLeave;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_FOCUS_GAINED:
                    event.type = Event::Type::WindowFocusGained;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_FOCUS_LOST:
                    event.type = Event::Type::WindowFocusLost;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                    event.type = Event::Type::WindowCloseRequested;
                    event.windowID = sdlEvent.window.windowID;
                    shouldStop = true;
                    break;

                case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
                    event.type = Event::Type::WindowDisplayChanged;
                    event.windowID = sdlEvent.window.windowID;
                    event.window.data1 = sdlEvent.window.data1;
                    break;

                case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                    event.type = Event::Type::WindowDisplayScaleChanged;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_OCCLUDED:
                    event.type = Event::Type::WindowOccluded;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
                    event.type = Event::Type::WindowEnterFullscreen;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
                    event.type = Event::Type::WindowLeaveFullscreen;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_DESTROYED:
                    event.type = Event::Type::WindowDestroyed;
                    event.windowID = sdlEvent.window.windowID;
                    break;

                // ============ Keyboard Events ============
                case SDL_EVENT_KEY_DOWN:
                case SDL_EVENT_KEY_UP:
                    event.type = (sdlEvent.type == SDL_EVENT_KEY_DOWN) ? Event::Type::KeyDown : Event::Type::KeyUp;
                    event.windowID = sdlEvent.key.windowID;
                    event.key.keyboardID = sdlEvent.key.which;
                    event.key.scancode = sdlEvent.key.scancode;
                    event.key.keycode = sdlEvent.key.key;
                    event.key.mod = static_cast<KeyMod>(sdlEvent.key.mod);
                    event.key.raw = sdlEvent.key.raw;
                    event.key.down = sdlEvent.key.down;
                    event.key.repeat = sdlEvent.key.repeat;
                    break;

                case SDL_EVENT_TEXT_EDITING:
                    event.type = Event::Type::TextEditing;
                    event.windowID = sdlEvent.edit.windowID;
                    event.edit.text = sdlEvent.edit.text;
                    event.edit.start = sdlEvent.edit.start;
                    event.edit.length = sdlEvent.edit.length;
                    break;

                case SDL_EVENT_TEXT_INPUT:
                    event.type = Event::Type::TextInput;
                    event.windowID = sdlEvent.text.windowID;
                    event.text.text = sdlEvent.text.text;
                    break;

                case SDL_EVENT_KEYMAP_CHANGED:
                    event.type = Event::Type::KeymapChanged;
                    break;

                case SDL_EVENT_KEYBOARD_ADDED:
                    event.type = Event::Type::KeyboardAdded;
                    event.kdevice.keyboardID = sdlEvent.kdevice.which;
                    break;

                case SDL_EVENT_KEYBOARD_REMOVED:
                    event.type = Event::Type::KeyboardRemoved;
                    event.kdevice.keyboardID = sdlEvent.kdevice.which;
                    break;

                // ============ Mouse Events ============
                case SDL_EVENT_MOUSE_MOTION:
                    event.type = Event::Type::MouseMotion;
                    event.windowID = sdlEvent.motion.windowID;
                    event.motion.mouseID = sdlEvent.motion.which;
                    event.motion.state = static_cast<MouseButton>(sdlEvent.motion.state);
                    event.motion.x = sdlEvent.motion.x;
                    event.motion.y = sdlEvent.motion.y;
                    event.motion.xrel = sdlEvent.motion.xrel;
                    event.motion.yrel = sdlEvent.motion.yrel;
                    break;

                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    event.type = (sdlEvent.type == SDL_EVENT_MOUSE_BUTTON_DOWN) ? Event::Type::MouseButtonDown : Event::Type::MouseButtonUp;
                    event.windowID = sdlEvent.button.windowID;
                    event.button.mouseID = sdlEvent.button.which;
                    event.button.button = sdlEvent.button.button;
                    event.button.down = sdlEvent.button.down;
                    event.button.clicks = sdlEvent.button.clicks;
                    event.button.x = sdlEvent.button.x;
                    event.button.y = sdlEvent.button.y;
                    break;

                case SDL_EVENT_MOUSE_WHEEL:
                    event.type = Event::Type::MouseWheel;
                    event.windowID = sdlEvent.wheel.windowID;
                    event.wheel.mouseID = sdlEvent.wheel.which;
                    event.wheel.x = sdlEvent.wheel.x;
                    event.wheel.y = sdlEvent.wheel.y;
                    event.wheel.mouseX = sdlEvent.wheel.mouse_x;
                    event.wheel.mouseY = sdlEvent.wheel.mouse_y;
                    event.wheel.flipped = (sdlEvent.wheel.direction == SDL_MOUSEWHEEL_FLIPPED);
                    break;

                case SDL_EVENT_MOUSE_ADDED:
                    event.type = Event::Type::MouseAdded;
                    event.mdevice.mouseID = sdlEvent.mdevice.which;
                    break;

                case SDL_EVENT_MOUSE_REMOVED:
                    event.type = Event::Type::MouseRemoved;
                    event.mdevice.mouseID = sdlEvent.mdevice.which;
                    break;

                // ============ Touch Events ============
                case SDL_EVENT_FINGER_DOWN:
                    event.type = Event::Type::FingerDown;
                    event.windowID = sdlEvent.tfinger.windowID;
                    event.finger.touchID = sdlEvent.tfinger.touchID;
                    event.finger.fingerID = sdlEvent.tfinger.fingerID;
                    event.finger.x = sdlEvent.tfinger.x;
                    event.finger.y = sdlEvent.tfinger.y;
                    event.finger.dx = sdlEvent.tfinger.dx;
                    event.finger.dy = sdlEvent.tfinger.dy;
                    event.finger.pressure = sdlEvent.tfinger.pressure;
                    break;

                case SDL_EVENT_FINGER_UP:
                    event.type = Event::Type::FingerUp;
                    event.windowID = sdlEvent.tfinger.windowID;
                    event.finger.touchID = sdlEvent.tfinger.touchID;
                    event.finger.fingerID = sdlEvent.tfinger.fingerID;
                    event.finger.x = sdlEvent.tfinger.x;
                    event.finger.y = sdlEvent.tfinger.y;
                    event.finger.dx = sdlEvent.tfinger.dx;
                    event.finger.dy = sdlEvent.tfinger.dy;
                    event.finger.pressure = sdlEvent.tfinger.pressure;
                    break;

                case SDL_EVENT_FINGER_MOTION:
                    event.type = Event::Type::FingerMotion;
                    event.windowID = sdlEvent.tfinger.windowID;
                    event.finger.touchID = sdlEvent.tfinger.touchID;
                    event.finger.fingerID = sdlEvent.tfinger.fingerID;
                    event.finger.x = sdlEvent.tfinger.x;
                    event.finger.y = sdlEvent.tfinger.y;
                    event.finger.dx = sdlEvent.tfinger.dx;
                    event.finger.dy = sdlEvent.tfinger.dy;
                    event.finger.pressure = sdlEvent.tfinger.pressure;
                    break;

                case SDL_EVENT_FINGER_CANCELED:
                    event.type = Event::Type::FingerCanceled;
                    event.windowID = sdlEvent.tfinger.windowID;
                    event.finger.touchID = sdlEvent.tfinger.touchID;
                    event.finger.fingerID = sdlEvent.tfinger.fingerID;
                    break;

                // ============ Pinch Events ============
                case SDL_EVENT_PINCH_BEGIN:
                    event.type = Event::Type::PinchBegin;
                    event.windowID = sdlEvent.pinch.windowID;
                    event.pinch.scale = sdlEvent.pinch.scale;
                    break;

                case SDL_EVENT_PINCH_UPDATE:
                    event.type = Event::Type::PinchUpdate;
                    event.windowID = sdlEvent.pinch.windowID;
                    event.pinch.scale = sdlEvent.pinch.scale;
                    break;

                case SDL_EVENT_PINCH_END:
                    event.type = Event::Type::PinchEnd;
                    event.windowID = sdlEvent.pinch.windowID;
                    event.pinch.scale = sdlEvent.pinch.scale;
                    break;

                // ============ Pen Events ============
                case SDL_EVENT_PEN_PROXIMITY_IN:
                    event.type = Event::Type::PenProximityIn;
                    event.windowID = sdlEvent.pproximity.windowID;
                    event.penProximity.penID = sdlEvent.pproximity.which;
                    break;

                case SDL_EVENT_PEN_PROXIMITY_OUT:
                    event.type = Event::Type::PenProximityOut;
                    event.windowID = sdlEvent.pproximity.windowID;
                    event.penProximity.penID = sdlEvent.pproximity.which;
                    break;

                case SDL_EVENT_PEN_DOWN:
                case SDL_EVENT_PEN_UP:
                    event.type = (sdlEvent.type == SDL_EVENT_PEN_DOWN) ? Event::Type::PenDown : Event::Type::PenUp;
                    event.windowID = sdlEvent.ptouch.windowID;
                    event.penTouch.penID = sdlEvent.ptouch.which;
                    event.penTouch.state = static_cast<PenInput>(sdlEvent.ptouch.pen_state);
                    event.penTouch.x = sdlEvent.ptouch.x;
                    event.penTouch.y = sdlEvent.ptouch.y;
                    event.penTouch.eraser = sdlEvent.ptouch.eraser;
                    event.penTouch.down = sdlEvent.ptouch.down;
                    break;

                case SDL_EVENT_PEN_MOTION:
                    event.type = Event::Type::PenMotion;
                    event.windowID = sdlEvent.pmotion.windowID;
                    event.penMotion.penID = sdlEvent.pmotion.which;
                    event.penMotion.state = static_cast<PenInput>(sdlEvent.pmotion.pen_state);
                    event.penMotion.x = sdlEvent.pmotion.x;
                    event.penMotion.y = sdlEvent.pmotion.y;
                    break;

                case SDL_EVENT_PEN_BUTTON_DOWN:
                case SDL_EVENT_PEN_BUTTON_UP:
                    event.type = (sdlEvent.type == SDL_EVENT_PEN_BUTTON_DOWN) ? Event::Type::PenButtonDown : Event::Type::PenButtonUp;
                    event.windowID = sdlEvent.pbutton.windowID;
                    event.penButton.penID = sdlEvent.pbutton.which;
                    event.penButton.state = static_cast<PenInput>(sdlEvent.pbutton.pen_state);
                    event.penButton.x = sdlEvent.pbutton.x;
                    event.penButton.y = sdlEvent.pbutton.y;
                    event.penButton.button = sdlEvent.pbutton.button;
                    event.penButton.down = sdlEvent.pbutton.down;
                    break;

                case SDL_EVENT_PEN_AXIS:
                    event.type = Event::Type::PenAxis;
                    event.windowID = sdlEvent.paxis.windowID;
                    event.penAxis.penID = sdlEvent.paxis.which;
                    event.penAxis.state = static_cast<PenInput>(sdlEvent.paxis.pen_state);
                    event.penAxis.x = sdlEvent.paxis.x;
                    event.penAxis.y = sdlEvent.paxis.y;
                    event.penAxis.axis = static_cast<PenAxis>(sdlEvent.paxis.axis);
                    event.penAxis.value = sdlEvent.paxis.value;
                    break;

                // ============ Joystick Events ============
                case SDL_EVENT_JOYSTICK_AXIS_MOTION:
                    event.type = Event::Type::JoystickAxisMotion;
                    event.jaxis.joystickID = sdlEvent.jaxis.which;
                    event.jaxis.axis = sdlEvent.jaxis.axis;
                    event.jaxis.value = sdlEvent.jaxis.value;
                    break;

                case SDL_EVENT_JOYSTICK_BALL_MOTION:
                    event.type = Event::Type::JoystickBallMotion;
                    event.jball.joystickID = sdlEvent.jball.which;
                    event.jball.ball = sdlEvent.jball.ball;
                    event.jball.xrel = sdlEvent.jball.xrel;
                    event.jball.yrel = sdlEvent.jball.yrel;
                    break;

                case SDL_EVENT_JOYSTICK_HAT_MOTION:
                    event.type = Event::Type::JoystickHatMotion;
                    event.jhat.joystickID = sdlEvent.jhat.which;
                    event.jhat.hat = sdlEvent.jhat.hat;
                    event.jhat.value = static_cast<HatPosition>(sdlEvent.jhat.value);
                    break;

                case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
                case SDL_EVENT_JOYSTICK_BUTTON_UP:
                    event.type = (sdlEvent.type == SDL_EVENT_JOYSTICK_BUTTON_DOWN) ? Event::Type::JoystickButtonDown : Event::Type::JoystickButtonUp;
                    event.jbutton.joystickID = sdlEvent.jbutton.which;
                    event.jbutton.button = sdlEvent.jbutton.button;
                    event.jbutton.down = sdlEvent.jbutton.down;
                    break;

                case SDL_EVENT_JOYSTICK_ADDED:
                    event.type = Event::Type::JoystickAdded;
                    event.jdevice.joystickID = sdlEvent.jdevice.which;
                    break;

                case SDL_EVENT_JOYSTICK_REMOVED:
                    event.type = Event::Type::JoystickRemoved;
                    event.jdevice.joystickID = sdlEvent.jdevice.which;
                    break;

                case SDL_EVENT_JOYSTICK_BATTERY_UPDATED:
                    event.type = Event::Type::JoystickBatteryUpdated;
                    event.jbattery.joystickID = sdlEvent.jbattery.which;
                    event.jbattery.state = sdlEvent.jbattery.state;
                    event.jbattery.percent = sdlEvent.jbattery.percent;
                    break;

                // ============ Gamepad Events ============
                case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                    event.type = Event::Type::GamepadAxisMotion;
                    event.gaxis.gamepadID = sdlEvent.gaxis.which;
                    event.gaxis.axis = static_cast<GamepadAxis>(sdlEvent.gaxis.axis);
                    event.gaxis.value = sdlEvent.gaxis.value;
                    break;

                case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                case SDL_EVENT_GAMEPAD_BUTTON_UP:
                    event.type = (sdlEvent.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ? Event::Type::GamepadButtonDown : Event::Type::GamepadButtonUp;
                    event.gbutton.gamepadID = sdlEvent.gbutton.which;
                    event.gbutton.button = static_cast<GamepadButton>(sdlEvent.gbutton.button);
                    event.gbutton.down = sdlEvent.gbutton.down;
                    break;

                case SDL_EVENT_GAMEPAD_ADDED:
                    event.type = Event::Type::GamepadAdded;
                    event.gdevice.gamepadID = sdlEvent.gdevice.which;
                    break;

                case SDL_EVENT_GAMEPAD_REMOVED:
                    event.type = Event::Type::GamepadRemoved;
                    event.gdevice.gamepadID = sdlEvent.gdevice.which;
                    break;

                case SDL_EVENT_GAMEPAD_REMAPPED:
                    event.type = Event::Type::GamepadRemapped;
                    event.gdevice.gamepadID = sdlEvent.gdevice.which;
                    break;

                case SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN:
                    event.type = Event::Type::GamepadTouchpadDown;
                    event.gtouchpad.gamepadID = sdlEvent.gtouchpad.which;
                    event.gtouchpad.touchpad = sdlEvent.gtouchpad.touchpad;
                    event.gtouchpad.finger = sdlEvent.gtouchpad.finger;
                    event.gtouchpad.x = sdlEvent.gtouchpad.x;
                    event.gtouchpad.y = sdlEvent.gtouchpad.y;
                    event.gtouchpad.pressure = sdlEvent.gtouchpad.pressure;
                    break;

                case SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION:
                    event.type = Event::Type::GamepadTouchpadMotion;
                    event.gtouchpad.gamepadID = sdlEvent.gtouchpad.which;
                    event.gtouchpad.touchpad = sdlEvent.gtouchpad.touchpad;
                    event.gtouchpad.finger = sdlEvent.gtouchpad.finger;
                    event.gtouchpad.x = sdlEvent.gtouchpad.x;
                    event.gtouchpad.y = sdlEvent.gtouchpad.y;
                    event.gtouchpad.pressure = sdlEvent.gtouchpad.pressure;
                    break;

                case SDL_EVENT_GAMEPAD_TOUCHPAD_UP:
                    event.type = Event::Type::GamepadTouchpadUp;
                    event.gtouchpad.gamepadID = sdlEvent.gtouchpad.which;
                    event.gtouchpad.touchpad = sdlEvent.gtouchpad.touchpad;
                    event.gtouchpad.finger = sdlEvent.gtouchpad.finger;
                    event.gtouchpad.x = sdlEvent.gtouchpad.x;
                    event.gtouchpad.y = sdlEvent.gtouchpad.y;
                    event.gtouchpad.pressure = sdlEvent.gtouchpad.pressure;
                    break;

                case SDL_EVENT_GAMEPAD_SENSOR_UPDATE:
                    event.type = Event::Type::GamepadSensorUpdate;
                    event.gsensor.gamepadID = sdlEvent.gsensor.which;
                    event.gsensor.sensor = sdlEvent.gsensor.sensor;
                    event.gsensor.data[0] = sdlEvent.gsensor.data[0];
                    event.gsensor.data[1] = sdlEvent.gsensor.data[1];
                    event.gsensor.data[2] = sdlEvent.gsensor.data[2];
                    event.gsensor.sensorTimestamp = sdlEvent.gsensor.sensor_timestamp;
                    break;

                // ============ Audio Device Events ============
                case SDL_EVENT_AUDIO_DEVICE_ADDED:
                    event.type = Event::Type::AudioDeviceAdded;
                    event.adevice.audioDeviceID = sdlEvent.adevice.which;
                    event.adevice.recording = sdlEvent.adevice.recording;
                    break;

                case SDL_EVENT_AUDIO_DEVICE_REMOVED:
                    event.type = Event::Type::AudioDeviceRemoved;
                    event.adevice.audioDeviceID = sdlEvent.adevice.which;
                    event.adevice.recording = sdlEvent.adevice.recording;
                    break;

                case SDL_EVENT_AUDIO_DEVICE_FORMAT_CHANGED:
                    event.type = Event::Type::AudioDeviceFormatChanged;
                    event.adevice.audioDeviceID = sdlEvent.adevice.which;
                    event.adevice.recording = sdlEvent.adevice.recording;
                    break;

                // ============ Drop Events ============
                case SDL_EVENT_DROP_FILE:
                    event.type = Event::Type::DropFile;
                    event.windowID = sdlEvent.drop.windowID;
                    event.drop.x = sdlEvent.drop.x;
                    event.drop.y = sdlEvent.drop.y;
                    event.drop.source = sdlEvent.drop.source;
                    event.drop.data = sdlEvent.drop.data;
                    break;

                case SDL_EVENT_DROP_TEXT:
                    event.type = Event::Type::DropText;
                    event.windowID = sdlEvent.drop.windowID;
                    event.drop.x = sdlEvent.drop.x;
                    event.drop.y = sdlEvent.drop.y;
                    event.drop.source = sdlEvent.drop.source;
                    event.drop.data = sdlEvent.drop.data;
                    break;

                case SDL_EVENT_DROP_BEGIN:
                    event.type = Event::Type::DropBegin;
                    event.windowID = sdlEvent.drop.windowID;
                    break;

                case SDL_EVENT_DROP_COMPLETE:
                    event.type = Event::Type::DropComplete;
                    event.windowID = sdlEvent.drop.windowID;
                    break;

                case SDL_EVENT_DROP_POSITION:
                    event.type = Event::Type::DropPosition;
                    event.windowID = sdlEvent.drop.windowID;
                    event.drop.x = sdlEvent.drop.x;
                    event.drop.y = sdlEvent.drop.y;
                    break;

                // ============ Clipboard Events ============
                case SDL_EVENT_CLIPBOARD_UPDATE:
                    event.type = Event::Type::ClipboardUpdate;
                    event.clipboard.owner = sdlEvent.clipboard.owner;
                    event.clipboard.numMimeTypes = sdlEvent.clipboard.num_mime_types;
                    event.clipboard.mimeTypes = sdlEvent.clipboard.mime_types;
                    break;

                // ============ Render Events ============
                case SDL_EVENT_RENDER_TARGETS_RESET:
                    event.type = Event::Type::RenderTargetsReset;
                    event.windowID = sdlEvent.render.windowID;
                    break;

                case SDL_EVENT_RENDER_DEVICE_RESET:
                    event.type = Event::Type::RenderDeviceReset;
                    event.windowID = sdlEvent.render.windowID;
                    break;

                case SDL_EVENT_RENDER_DEVICE_LOST:
                    event.type = Event::Type::RenderDeviceLost;
                    event.windowID = sdlEvent.render.windowID;
                    break;

                default:
                    shouldDispatch = false;
                    break;
            }

#ifdef MGFX_HAS_IMGUI
            // Filter events if ImGui wants capture
            if (shouldDispatch && imguiEnabled) {
                ImGuiIO& io = ImGui::GetIO();
                if (io.WantCaptureMouse && isMouseEvent(event.type)) {
                    shouldDispatch = false;
                }
                if (io.WantCaptureKeyboard && isKeyboardEvent(event.type)) {
                    shouldDispatch = false;
                }
            }
#endif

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

#ifdef MGFX_HAS_IMGUI
        // Start ImGui frame BEFORE render pass
        if (imguiEnabled) {
            ImGui_ImplWGPU_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();
            if (imguiCallback) {
                imguiCallback();
            }
            ImGui::Render();
        }
#endif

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

#ifdef MGFX_HAS_IMGUI
        // ImGui overlay on top
        if (imguiEnabled) {
            ImGui_ImplWGPU_RenderDrawData(ImGui::GetDrawData(), renderPass);
        }
#endif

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

#ifdef MGFX_HAS_IMGUI
void Context::setImGuiCallback(ImGuiCallback callback) {
    impl_->imguiCallback = std::move(callback);
}

bool Context::imguiEnabled() const {
    return impl_->imguiEnabled;
}

ImGuiContext* Context::imguiContext() const {
    return impl_->imguiContext;
}

bool Context::imguiWantCaptureMouse() const {
    if (!impl_->imguiEnabled) return false;
    return ImGui::GetIO().WantCaptureMouse;
}

bool Context::imguiWantCaptureKeyboard() const {
    if (!impl_->imguiEnabled) return false;
    return ImGui::GetIO().WantCaptureKeyboard;
}
#endif

} // namespace mgfx
