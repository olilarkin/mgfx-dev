#pragma once

/**
 * @ingroup Core
 * @file mgfx_gamepad.h
 * @brief Game controllers: connected devices, polled state, rumble, LEDs, motion sensors
 *
 * Controllers come through SDL3, on every platform MGFX runs on: XInput,
 * Windows.Gaming.Input and raw input on Windows, the GameController framework
 * and IOKit HID on macOS and iOS, evdev on Linux and the browser's Gamepad API
 * on the web. Controllers SDL recognises (Xbox, PlayStation, Switch, Steam and
 * many more, plus anything with a mapping, see addMappings()) are *gamepads*,
 * with a fixed layout (GamepadButton, GamepadAxis); any other device is a
 * *joystick* with numbered axes, buttons and hats.
 *
 * A Context opens every controller as it is connected, and its windows and its
 * global callback receive the Gamepad* / Joystick* events (mgfx_events.h).
 * Everything here can also be polled, from any thread, e.g. once per frame in
 * a render callback:
 *
 * @code
 * for (auto id : mgfx::gamepads::connected()) {
 *     auto pad = mgfx::gamepads::state(id);
 *     auto move = pad.leftStick(0.15f);  // with a radial dead zone
 *     if (pad.button(mgfx::GamepadButton::South)) jump();
 * }
 * @endcode
 *
 * For "pressed this frame" there is GamepadTracker, which keeps the previous
 * state for you.
 *
 * Notes:
 * - Standalone apps get controller input only while one of their windows has
 *   the keyboard focus, unless ContextOptions::gamepadBackgroundInput is set
 *   (or Context::setGamepadBackgroundInput()). Contexts made for a hidden
 *   window (--headless) get it regardless.
 * - Plugin contexts (ContextOptions::pluginMode) leave controllers alone unless
 *   asked: Context::Create({.pluginMode = true, .enableGamepads = true}), then
 *   createWindow(config with nativeView). They then get input regardless of
 *   focus, which belongs to the host.
 * - Browsers announce a controller only after a button on it is pressed while
 *   the page is open.
 * - Controllers are not available before the first frame of a Context is on
 *   screen (the subsystem is started then, see Context::run()); connected
 *   devices are announced by GamepadAdded events at that point.
 */

#include "mgfx_events.h"
#include "mgfx_types.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mgfx {

/// Number of GamepadButton values (excluding Invalid)
inline constexpr int kGamepadButtonCount = 26;
/// Number of GamepadAxis values (excluding Invalid)
inline constexpr int kGamepadAxisCount = 6;

/// Kind of controller, for choosing button glyphs and labels
enum class GamepadType : uint8_t {
    Unknown = 0,
    Standard,
    Xbox360,
    XboxOne,
    PS3,
    PS4,
    PS5,
    SwitchPro,
    SwitchJoyConLeft,
    SwitchJoyConRight,
    SwitchJoyConPair,
    GameCube,
    Steam,
};

/// What is printed on a face button of a particular controller
enum class GamepadButtonLabel : uint8_t {
    Unknown = 0,
    A, B, X, Y,
    Cross, Circle, Square, Triangle,
};

/// Motion sensors a gamepad can have
enum class GamepadSensor : uint8_t {
    Accelerometer = 1,  ///< m/s², including gravity (x right, y up, z towards the player)
    Gyroscope,          ///< rad/s around x, y, z
    AccelerometerLeft,  ///< left Joy-Con / Wii nunchuk
    GyroscopeLeft,
    AccelerometerRight, ///< right Joy-Con
    GyroscopeRight,
};

/// How the controller is connected
enum class GamepadConnection : uint8_t { Unknown = 0, Wired, Wireless };

/// Battery state of a controller
enum class GamepadPower : int8_t {
    Error = -1,
    Unknown = 0,
    OnBattery,
    NoBattery,  ///< wired, no battery
    Charging,
    Charged,
};

/// Fixed facts about a connected controller
struct GamepadInfo {
    JoystickID id = 0;          ///< SDL instance id; unique for the whole session
    int slot = -1;              ///< Small stable index (0, 1, 2…) while connected, like the browser's Gamepad.index
    bool isGamepad = false;     ///< false: a joystick without a gamepad mapping (only JoystickState applies)
    std::string name;
    std::string path;
    std::string serial;
    std::string guid;           ///< SDL GUID string, for mappings
    GamepadType type = GamepadType::Unknown;
    GamepadType realType = GamepadType::Unknown;  ///< type before any user remapping
    uint16_t vendor = 0;
    uint16_t product = 0;
    uint16_t productVersion = 0;
    int playerIndex = -1;       ///< player LED number on controllers that have one, -1 if none
    GamepadConnection connection = GamepadConnection::Unknown;

    // Capabilities
    bool hasRumble = false;
    bool hasTriggerRumble = false;
    bool hasRGBLED = false;
    bool hasPlayerLED = false;
    bool hasAccelerometer = false;
    bool hasGyroscope = false;
    int touchpadCount = 0;
    int joystickAxes = 0;       ///< raw joystick counts
    int joystickButtons = 0;
    int joystickHats = 0;
    int joystickBalls = 0;
};

/// One finger on a gamepad's touchpad (normalized 0..1 coordinates, origin top left)
struct GamepadTouch {
    bool down = false;
    float x = 0.0f;
    float y = 0.0f;
    float pressure = 0.0f;
};

/// Snapshot of a gamepad's inputs
struct MGFX_API GamepadState {
    JoystickID id = 0;
    bool connected = false;
    /// Indexed by GamepadButton
    std::array<bool, kGamepadButtonCount> buttons{};
    /// Indexed by GamepadAxis. Sticks -1..1 (y is positive *down*), triggers 0..1. No dead zone applied.
    std::array<float, kGamepadAxisCount> axes{};
    /// First finger of the first touchpad (DualShock 4 / DualSense / Steam), if any
    GamepadTouch touch;
    /// Battery
    GamepadPower power = GamepadPower::Unknown;
    int batteryPercent = -1;    ///< -1 if unknown

    bool button(GamepadButton b) const {
        auto i = static_cast<int>(b);
        return i >= 0 && i < kGamepadButtonCount && buttons[i];
    }
    float axis(GamepadAxis a) const {
        auto i = static_cast<int>(a);
        return (i >= 0 && i < kGamepadAxisCount) ? axes[i] : 0.0f;
    }
    /// Stick with a radial dead zone: 0 inside it, rescaled to 0..1 outside
    struct Stick { float x = 0.0f; float y = 0.0f; };
    Stick leftStick(float deadZone = 0.0f) const;
    Stick rightStick(float deadZone = 0.0f) const;
    /// Trigger with a dead zone, rescaled to 0..1
    float leftTrigger(float deadZone = 0.0f) const;
    float rightTrigger(float deadZone = 0.0f) const;
    /// True if any button is down
    bool anyButton() const;
};

/// Snapshot of a generic joystick (also available for gamepads, in device order)
struct JoystickState {
    JoystickID id = 0;
    bool connected = false;
    std::vector<float> axes;        ///< -1..1
    std::vector<bool> buttons;
    std::vector<HatPosition> hats;
};

namespace gamepads {

/// True once a Context has started controller support (see the notes at the top)
MGFX_API bool available();

/// Connected gamepads (devices with a gamepad layout), in slot order
MGFX_API std::vector<JoystickID> connected();
/// Every connected controller, gamepads included, in slot order
MGFX_API std::vector<JoystickID> connectedJoysticks();
/// The connected gamepad in a slot (GamepadInfo::slot), or 0
MGFX_API JoystickID fromSlot(int slot);
/// The gamepad with this player index, or 0
MGFX_API JoystickID fromPlayerIndex(int playerIndex);
MGFX_API bool isConnected(JoystickID id);
/// GamepadInfo::slot of a connected controller, -1 if unknown
MGFX_API int slot(JoystickID id);

MGFX_API std::optional<GamepadInfo> info(JoystickID id);
/// Inputs of a gamepad; connected is false if it isn't one (any more)
MGFX_API GamepadState state(JoystickID id);
/// Raw inputs of any controller
MGFX_API JoystickState joystickState(JoystickID id);
MGFX_API GamepadTouch touchpadFinger(JoystickID id, int touchpad, int finger);
MGFX_API int touchpadFingerCount(JoystickID id, int touchpad);

// ---- Output ----

/// Rumble the two motors (low frequency/left, high frequency/right), 0..1 each,
/// for durationMs (a later call replaces it; 0, 0 stops). False if not supported.
MGFX_API bool rumble(JoystickID id, float lowFrequency, float highFrequency, uint32_t durationMs);
/// Rumble the trigger motors (Xbox One and later)
MGFX_API bool rumbleTriggers(JoystickID id, float left, float right, uint32_t durationMs);
/// Light bar colour (DualShock 4, DualSense, some others)
MGFX_API bool setLED(JoystickID id, uint8_t r, uint8_t g, uint8_t b);
/// Player number shown on the controller's player LEDs (-1 to clear)
MGFX_API bool setPlayerIndex(JoystickID id, int playerIndex);

// ---- Motion sensors ----

MGFX_API bool hasSensor(JoystickID id, GamepadSensor sensor);
/// Sensors are off until enabled (they cost battery); GamepadSensorUpdate events follow
MGFX_API bool setSensorEnabled(JoystickID id, GamepadSensor sensor, bool enabled);
MGFX_API bool sensorEnabled(JoystickID id, GamepadSensor sensor);
/// Latest reading (see GamepadSensor for units); nullopt if not available or not enabled
MGFX_API std::optional<std::array<float, 3>> sensorData(JoystickID id, GamepadSensor sensor);
/// Updates per second, 0 if unknown
MGFX_API float sensorRate(JoystickID id, GamepadSensor sensor);

// ---- Mappings ----

/// Add mappings in SDL_GameControllerDB format, one per line
/// ("guid,name,a:b0,b:b1,..."). Returns the number added, -1 on error.
/// Can be called before any Context exists; the mappings are applied when
/// controller support starts.
MGFX_API int addMappings(const std::string& mappings);
/// Same, from a file (gamecontrollerdb.txt)
MGFX_API int addMappingsFromFile(const std::string& path);
/// The mapping in use for a gamepad, empty if none
MGFX_API std::string mapping(JoystickID id);

// ---- Names ----

/// "a", "b", "leftshoulder", ... as in mapping strings
MGFX_API const char* buttonName(GamepadButton button);
/// "leftx", "lefttrigger", ...
MGFX_API const char* axisName(GamepadAxis axis);
MGFX_API GamepadButton buttonFromName(const std::string& name);
MGFX_API GamepadAxis axisFromName(const std::string& name);
/// "xbox360", "ps5", ... ("unknown")
MGFX_API const char* typeName(GamepadType type);
MGFX_API GamepadType typeFromName(const std::string& name);
/// What a face button is labelled on this kind of controller
MGFX_API GamepadButtonLabel buttonLabel(GamepadType type, GamepadButton button);
/// Human readable label for a button on this kind of controller ("A", "Cross", "LB", "L1", ...)
MGFX_API std::string buttonDisplayName(GamepadType type, GamepadButton button);

// ---- Browser (W3C "standard" gamepad) layout ----

/// Index of a button in the browser's standard mapping (0 = South ... 16 = Guide,
/// 17 = Touchpad), -1 if it has none there. Triggers are standard buttons 6 and 7.
MGFX_API int standardButtonIndex(GamepadButton button);

// ---- Virtual gamepads (testing without hardware) ----

/// What a virtual gamepad has been asked to do (rumble, lights)
struct VirtualGamepadOutput {
    float lowFrequencyRumble = 0.0f;
    float highFrequencyRumble = 0.0f;
    float leftTriggerRumble = 0.0f;
    float rightTriggerRumble = 0.0f;
    uint8_t led[3] = {0, 0, 0};
    int playerIndex = -1;
    bool sensorsEnabled = false;
};

/// Attach a software gamepad with every button and axis, a touchpad, an
/// accelerometer and a gyroscope; it accepts rumble and LED requests. type
/// picks the vendor/product ids it reports, so names and labels follow it.
/// Needs a Context that has started controller support (available()).
/// Returns its id (GamepadAdded follows on the next event pump), 0 on failure.
MGFX_API JoystickID attachVirtualGamepad(const std::string& name = "MGFX Virtual Gamepad",
                                         GamepadType type = GamepadType::XboxOne);
MGFX_API bool detachVirtualGamepad(JoystickID id);
MGFX_API bool isVirtual(JoystickID id);
MGFX_API bool setVirtualButton(JoystickID id, GamepadButton button, bool down);
/// Sticks -1..1, triggers 0..1
MGFX_API bool setVirtualAxis(JoystickID id, GamepadAxis axis, float value);
MGFX_API bool setVirtualTouch(JoystickID id, bool down, float x, float y, float pressure = 1.0f);
MGFX_API bool sendVirtualSensor(JoystickID id, GamepadSensor sensor, float x, float y, float z);
MGFX_API VirtualGamepadOutput virtualOutput(JoystickID id);

/// Dead zone helpers
MGFX_API float applyDeadZone(float value, float deadZone);
MGFX_API GamepadState::Stick applyRadialDeadZone(float x, float y, float deadZone);

} // namespace gamepads

/**
 * Edge detection on top of gamepads::state(): call update() once per frame,
 * then ask what changed since the previous update().
 */
class MGFX_API GamepadTracker {
public:
    /// Read all connected gamepads
    void update();

    const std::vector<JoystickID>& connected() const { return ids_; }
    /// State as of the last update() (connected = false if unknown)
    const GamepadState& state(JoystickID id) const;

    bool down(JoystickID id, GamepadButton b) const;
    /// Went down since the previous update()
    bool pressed(JoystickID id, GamepadButton b) const;
    /// Went up since the previous update()
    bool released(JoystickID id, GamepadButton b) const;
    /// Any gamepad
    bool pressedAny(GamepadButton b) const;
    bool downAny(GamepadButton b) const;
    /// Gamepads that appeared / disappeared since the previous update()
    const std::vector<JoystickID>& added() const { return added_; }
    const std::vector<JoystickID>& removed() const { return removed_; }

private:
    struct Entry { GamepadState cur; GamepadState prev; };
    const Entry* find(JoystickID id) const;
    std::vector<JoystickID> ids_;
    std::vector<std::pair<JoystickID, Entry>> entries_;
    std::vector<JoystickID> added_;
    std::vector<JoystickID> removed_;
};

namespace detail {
// Used by Context: start/stop using controllers (reference counted across
// contexts), and keep the set of open devices in step with SDL's.
MGFX_API void gamepadsAcquire();
MGFX_API void gamepadsRelease();
MGFX_API void gamepadsSync();
} // namespace detail

} // namespace mgfx
