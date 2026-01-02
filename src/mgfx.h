#pragma once

#include <functional>
#include <memory>
#include <cstdint>
#include <webgpu/webgpu.h>

// Disable warning for anonymous structs in anonymous union (common pattern for event unions)
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnested-anon-types"
#pragma clang diagnostic ignored "-Wgnu-anonymous-struct"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#elif defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4201) // nonstandard extension: nameless struct/union
#endif

namespace mgfx {

// Forward declarations for opaque IDs
using WindowID = uint32_t;
using DisplayID = uint32_t;
using MouseID = uint32_t;
using KeyboardID = uint32_t;
using TouchID = uint64_t;
using FingerID = uint64_t;
using PenID = uint32_t;
using JoystickID = uint32_t;
using AudioDeviceID = uint32_t;

// Key modifiers (bitmask)
enum class KeyMod : uint16_t {
    None     = 0x0000,
    LShift   = 0x0001,
    RShift   = 0x0002,
    LCtrl    = 0x0040,
    RCtrl    = 0x0080,
    LAlt     = 0x0100,
    RAlt     = 0x0200,
    LGui     = 0x0400,  // Windows/Command key
    RGui     = 0x0800,
    Num      = 0x1000,
    Caps     = 0x2000,
    Mode     = 0x4000,
    Scroll   = 0x8000,

    Ctrl     = LCtrl | RCtrl,
    Shift    = LShift | RShift,
    Alt      = LAlt | RAlt,
    Gui      = LGui | RGui,
};

inline KeyMod operator|(KeyMod a, KeyMod b) { return static_cast<KeyMod>(static_cast<uint16_t>(a) | static_cast<uint16_t>(b)); }
inline KeyMod operator&(KeyMod a, KeyMod b) { return static_cast<KeyMod>(static_cast<uint16_t>(a) & static_cast<uint16_t>(b)); }
inline bool operator!(KeyMod m) { return static_cast<uint16_t>(m) == 0; }

// Mouse button flags (bitmask)
enum class MouseButton : uint32_t {
    None   = 0,
    Left   = 1 << 0,
    Middle = 1 << 1,
    Right  = 1 << 2,
    X1     = 1 << 3,
    X2     = 1 << 4,
};

inline MouseButton operator|(MouseButton a, MouseButton b) { return static_cast<MouseButton>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b)); }
inline MouseButton operator&(MouseButton a, MouseButton b) { return static_cast<MouseButton>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b)); }

// Gamepad axes
enum class GamepadAxis : uint8_t {
    Invalid = 0xFF,
    LeftX = 0,
    LeftY,
    RightX,
    RightY,
    LeftTrigger,
    RightTrigger,
};

// Gamepad buttons
enum class GamepadButton : uint8_t {
    Invalid = 0xFF,
    South = 0,      // A on Xbox, Cross on PlayStation
    East,           // B on Xbox, Circle on PlayStation
    West,           // X on Xbox, Square on PlayStation
    North,          // Y on Xbox, Triangle on PlayStation
    Back,
    Guide,
    Start,
    LeftStick,
    RightStick,
    LeftShoulder,
    RightShoulder,
    DPadUp,
    DPadDown,
    DPadLeft,
    DPadRight,
    Misc1,
    RightPaddle1,
    LeftPaddle1,
    RightPaddle2,
    LeftPaddle2,
    Touchpad,
    Misc2,
    Misc3,
    Misc4,
    Misc5,
    Misc6,
};

// Joystick hat positions
enum class HatPosition : uint8_t {
    Centered  = 0x00,
    Up        = 0x01,
    Right     = 0x02,
    Down      = 0x04,
    Left      = 0x08,
    RightUp   = Right | Up,
    RightDown = Right | Down,
    LeftUp    = Left | Up,
    LeftDown  = Left | Down,
};

// Pen axis types
enum class PenAxis : uint8_t {
    Pressure = 0,   // 0.0 to 1.0
    XTilt,          // -90.0 to 90.0 degrees
    YTilt,          // -90.0 to 90.0 degrees
    Distance,       // 0.0 to 1.0
    Rotation,       // -180.0 to 179.9 degrees
    Slider,         // 0.0 to 1.0
    TangentialPressure, // -1.0 to 1.0
};

// Pen input flags (bitmask)
enum class PenInput : uint32_t {
    None       = 0,
    Down       = 1 << 0,  // Pen is touching surface
    Button1    = 1 << 1,
    Button2    = 1 << 2,
    Button3    = 1 << 3,
    Button4    = 1 << 4,
    Button5    = 1 << 5,
    Eraser     = 1 << 30, // Eraser tip is being used
};

inline PenInput operator|(PenInput a, PenInput b) { return static_cast<PenInput>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b)); }
inline PenInput operator&(PenInput a, PenInput b) { return static_cast<PenInput>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b)); }

// Display orientation
enum class DisplayOrientation : int32_t {
    Unknown,
    Landscape,
    LandscapeFlipped,
    Portrait,
    PortraitFlipped,
};

// Event types
struct Event {
    enum class Type {
        None = 0,

        // Application events
        Quit,
        Terminating,
        LowMemory,
        WillEnterBackground,
        DidEnterBackground,
        WillEnterForeground,
        DidEnterForeground,
        LocaleChanged,
        SystemThemeChanged,

        // Display events
        DisplayAdded,
        DisplayRemoved,
        DisplayMoved,
        DisplayOrientation,
        DisplayContentScaleChanged,

        // Window events
        WindowShown,
        WindowHidden,
        WindowExposed,
        WindowMoved,
        WindowResized,
        WindowPixelSizeChanged,
        WindowMinimized,
        WindowMaximized,
        WindowRestored,
        WindowMouseEnter,
        WindowMouseLeave,
        WindowFocusGained,
        WindowFocusLost,
        WindowCloseRequested,
        WindowDisplayChanged,
        WindowDisplayScaleChanged,
        WindowOccluded,
        WindowEnterFullscreen,
        WindowLeaveFullscreen,
        WindowDestroyed,

        // Keyboard events
        KeyDown,
        KeyUp,
        TextEditing,
        TextInput,
        KeymapChanged,
        KeyboardAdded,
        KeyboardRemoved,

        // Mouse events
        MouseMotion,
        MouseButtonDown,
        MouseButtonUp,
        MouseWheel,
        MouseAdded,
        MouseRemoved,

        // Touch events
        FingerDown,
        FingerUp,
        FingerMotion,
        FingerCanceled,

        // Pinch/gesture events
        PinchBegin,
        PinchUpdate,
        PinchEnd,

        // Pen/tablet events
        PenProximityIn,
        PenProximityOut,
        PenDown,
        PenUp,
        PenMotion,
        PenButtonDown,
        PenButtonUp,
        PenAxis,

        // Joystick events
        JoystickAxisMotion,
        JoystickBallMotion,
        JoystickHatMotion,
        JoystickButtonDown,
        JoystickButtonUp,
        JoystickAdded,
        JoystickRemoved,
        JoystickBatteryUpdated,

        // Gamepad events
        GamepadAxisMotion,
        GamepadButtonDown,
        GamepadButtonUp,
        GamepadAdded,
        GamepadRemoved,
        GamepadRemapped,
        GamepadTouchpadDown,
        GamepadTouchpadMotion,
        GamepadTouchpadUp,
        GamepadSensorUpdate,

        // Audio device events
        AudioDeviceAdded,
        AudioDeviceRemoved,
        AudioDeviceFormatChanged,

        // Drag and drop events
        DropFile,
        DropText,
        DropBegin,
        DropComplete,
        DropPosition,

        // Clipboard events
        ClipboardUpdate,

        // Render events
        RenderTargetsReset,
        RenderDeviceReset,
        RenderDeviceLost,
    };

    Type type = Type::None;
    uint64_t timestamp = 0;  // Nanoseconds
    WindowID windowID = 0;

    // Common fields used by multiple event types
    union {
        // Window events
        struct {
            int32_t data1;
            int32_t data2;
        } window;

        // Display events
        struct {
            DisplayID displayID;
            DisplayOrientation orientation;
        } display;

        // Key events
        struct {
            KeyboardID keyboardID;
            uint32_t scancode;
            int32_t keycode;     // SDL_Keycode
            KeyMod mod;
            uint16_t raw;
            bool down;
            bool repeat;
        } key;

        // Text input event
        struct {
            const char* text;
        } text;

        // Text editing event
        struct {
            const char* text;
            int32_t start;
            int32_t length;
        } edit;

        // Mouse motion event
        struct {
            MouseID mouseID;
            MouseButton state;
            float x;
            float y;
            float xrel;
            float yrel;
        } motion;

        // Mouse button event
        struct {
            MouseID mouseID;
            uint8_t button;
            bool down;
            uint8_t clicks;
            float x;
            float y;
        } button;

        // Mouse wheel event
        struct {
            MouseID mouseID;
            float x;
            float y;
            float mouseX;
            float mouseY;
            int32_t integerX;
            int32_t integerY;
            bool flipped;
        } wheel;

        // Touch finger event
        struct {
            TouchID touchID;
            FingerID fingerID;
            float x;        // Normalized 0..1
            float y;        // Normalized 0..1
            float dx;       // Normalized -1..1
            float dy;       // Normalized -1..1
            float pressure; // Normalized 0..1
        } finger;

        // Pinch event
        struct {
            float scale;
        } pinch;

        // Pen proximity event
        struct {
            PenID penID;
        } penProximity;

        // Pen motion event
        struct {
            PenID penID;
            PenInput state;
            float x;
            float y;
        } penMotion;

        // Pen touch event (down/up)
        struct {
            PenID penID;
            PenInput state;
            float x;
            float y;
            bool eraser;
            bool down;
        } penTouch;

        // Pen button event
        struct {
            PenID penID;
            PenInput state;
            float x;
            float y;
            uint8_t button;
            bool down;
        } penButton;

        // Pen axis event
        struct {
            PenID penID;
            PenInput state;
            float x;
            float y;
            PenAxis axis;
            float value;
        } penAxis;

        // Joystick axis event
        struct {
            JoystickID joystickID;
            uint8_t axis;
            int16_t value;
        } jaxis;

        // Joystick ball event
        struct {
            JoystickID joystickID;
            uint8_t ball;
            int16_t xrel;
            int16_t yrel;
        } jball;

        // Joystick hat event
        struct {
            JoystickID joystickID;
            uint8_t hat;
            HatPosition value;
        } jhat;

        // Joystick button event
        struct {
            JoystickID joystickID;
            uint8_t button;
            bool down;
        } jbutton;

        // Joystick device event
        struct {
            JoystickID joystickID;
        } jdevice;

        // Joystick battery event
        struct {
            JoystickID joystickID;
            int32_t state;   // SDL_PowerState
            int percent;
        } jbattery;

        // Gamepad axis event
        struct {
            JoystickID gamepadID;
            GamepadAxis axis;
            int16_t value;
        } gaxis;

        // Gamepad button event
        struct {
            JoystickID gamepadID;
            GamepadButton button;
            bool down;
        } gbutton;

        // Gamepad device event
        struct {
            JoystickID gamepadID;
        } gdevice;

        // Gamepad touchpad event
        struct {
            JoystickID gamepadID;
            int32_t touchpad;
            int32_t finger;
            float x;
            float y;
            float pressure;
        } gtouchpad;

        // Gamepad sensor event
        struct {
            JoystickID gamepadID;
            int32_t sensor;
            float data[3];
            uint64_t sensorTimestamp;
        } gsensor;

        // Audio device event
        struct {
            AudioDeviceID audioDeviceID;
            bool recording;
        } adevice;

        // Drop event
        struct {
            float x;
            float y;
            const char* source;
            const char* data;
        } drop;

        // Clipboard event
        struct {
            bool owner;
            int32_t numMimeTypes;
            const char** mimeTypes;
        } clipboard;

        // Keyboard device event
        struct {
            KeyboardID keyboardID;
        } kdevice;

        // Mouse device event
        struct {
            MouseID mouseID;
        } mdevice;
    };
};

// Configuration for creating a context
struct Config {
    const char* title = "MGFX Window";
    int width = 640;
    int height = 480;

    // Native view attachment (optional - nullptr creates standalone window)
    void* nativeView = nullptr;     // NSView* on macOS, HWND on Windows
    void* nativeWindow = nullptr;   // NSWindow* on macOS (optional)
};

class Context {
public:
    using RenderCallback = std::function<void(WGPURenderPassEncoder encoder)>;
    using EventCallback = std::function<void(const Event& event)>;

    explicit Context(const Config& config);
    ~Context();

    // Non-copyable
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    // Movable
    Context(Context&&) noexcept;
    Context& operator=(Context&&) noexcept;

    // Set callbacks (call before start())
    void setRenderCallback(RenderCallback callback);
    void setEventCallback(EventCallback callback);

    // Standalone mode: blocking run on main thread (required for macOS)
    void run();             // Blocks until window closed

    // Plugin mode: vsync-driven render thread
    void start();           // Spawns render thread, returns immediately
    void stop();            // Stops render thread, blocks until finished
    bool isRunning() const;

    // Thread-safe update queue (call from any thread, executed on render thread)
    void postUpdate(std::function<void()> fn);

    // Accessors for advanced usage (safe to call from any thread)
    WGPUDevice device() const;
    WGPUQueue queue() const;
    WGPUTextureFormat surfaceFormat() const;
    int width() const;
    int height() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx

// Restore warning state
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif
