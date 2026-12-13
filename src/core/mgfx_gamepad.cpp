#include "mgfx_gamepad.h"
#include "mgfx_log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>

namespace mgfx {

static_assert(kGamepadButtonCount == SDL_GAMEPAD_BUTTON_COUNT, "GamepadButton out of step with SDL");
static_assert(kGamepadAxisCount == SDL_GAMEPAD_AXIS_COUNT, "GamepadAxis out of step with SDL");
static_assert(static_cast<int>(GamepadType::Steam) == SDL_GAMEPAD_TYPE_STEAM, "GamepadType out of step with SDL");
static_assert(static_cast<int>(GamepadSensor::Accelerometer) == SDL_SENSOR_ACCEL, "GamepadSensor out of step with SDL");
static_assert(static_cast<int>(GamepadSensor::GyroscopeRight) == SDL_SENSOR_GYRO_R, "GamepadSensor out of step with SDL");

namespace {

// Every controller is opened once for the process, whichever Context saw it
// arrive: SDL's devices are global, and in plugin mode only one of several
// contexts gets each device event. The mutex also keeps a device from being
// closed (main thread) while a render thread reads it.
struct Device {
    JoystickID id = 0;
    int slot = -1;
    SDL_Gamepad* pad = nullptr;      // set if it has a gamepad mapping
    SDL_Joystick* ownJoy = nullptr;  // opened as a plain joystick (no mapping)

    SDL_Joystick* joystick() const {
        return pad ? SDL_GetGamepadJoystick(pad) : ownJoy;
    }
};

struct Registry {
    std::mutex mutex;
    std::vector<Device> devices;  // in slot order
    int refs = 0;
    std::string pendingMappings;  // added before controller support started
    // Virtual gamepads we attached, with what they've been asked to do. The
    // SDL callbacks write these while SDL holds its joystick lock, so they
    // have a mutex of their own.
    struct Virtual {
        JoystickID id = 0;
        std::mutex mutex;
        gamepads::VirtualGamepadOutput out;
    };
    std::vector<std::unique_ptr<Virtual>> virtuals;
};

Registry& registry() {
    static Registry* r = new Registry();  // never destroyed: used during static teardown
    return *r;
}

bool subsystemUp() {
    return (SDL_WasInit(SDL_INIT_GAMEPAD) & SDL_INIT_GAMEPAD) != 0;
}

Device* findLocked(Registry& r, JoystickID id) {
    for (auto& d : r.devices) {
        if (d.id == id) return &d;
    }
    return nullptr;
}

int freeSlotLocked(const Registry& r) {
    for (int slot = 0;; ++slot) {
        bool used = std::any_of(r.devices.begin(), r.devices.end(),
                                [slot](const Device& d) { return d.slot == slot; });
        if (!used) return slot;
    }
}

void closeLocked(Device& d) {
    if (d.pad) SDL_CloseGamepad(d.pad);
    if (d.ownJoy) SDL_CloseJoystick(d.ownJoy);
    d.pad = nullptr;
    d.ownJoy = nullptr;
}

void syncLocked(Registry& r) {
    if (r.refs == 0 || !subsystemUp()) return;

    int count = 0;
    SDL_JoystickID* ids = SDL_GetJoysticks(&count);
    std::vector<JoystickID> present(ids, ids + (ids ? count : 0));
    SDL_free(ids);

    // Gone
    for (auto& d : r.devices) {
        if (std::find(present.begin(), present.end(), d.id) == present.end()) {
            closeLocked(d);
        }
    }
    std::erase_if(r.devices, [](const Device& d) { return !d.pad && !d.ownJoy; });

    // New, or a joystick that has been given a gamepad mapping since
    for (JoystickID id : present) {
        Device* d = findLocked(r, id);
        if (d && d->pad) continue;
        if (d && !SDL_IsGamepad(id)) continue;

        if (SDL_IsGamepad(id)) {
            SDL_Gamepad* pad = SDL_OpenGamepad(id);
            if (!pad) {
                log::warn("MGFX: could not open gamepad {}: {}", id, SDL_GetError());
                continue;
            }
            if (d) {
                if (d->ownJoy) SDL_CloseJoystick(d->ownJoy);
                d->ownJoy = nullptr;
                d->pad = pad;
            } else {
                r.devices.push_back({id, freeSlotLocked(r), pad, nullptr});
            }
        } else {
            SDL_Joystick* joy = SDL_OpenJoystick(id);
            if (!joy) {
                log::warn("MGFX: could not open joystick {}: {}", id, SDL_GetError());
                continue;
            }
            r.devices.push_back({id, freeSlotLocked(r), nullptr, joy});
        }
    }

    std::sort(r.devices.begin(), r.devices.end(),
              [](const Device& a, const Device& b) { return a.slot < b.slot; });
}

float axisToFloat(Sint16 v) {
    return v < 0 ? static_cast<float>(v) / 32768.0f : static_cast<float>(v) / 32767.0f;
}

Uint16 toMotor(float v) {
    return static_cast<Uint16>(std::clamp(v, 0.0f, 1.0f) * 65535.0f + 0.5f);
}

SDL_Gamepad* padLocked(Registry& r, JoystickID id) {
    Device* d = findLocked(r, id);
    return d ? d->pad : nullptr;
}

} // namespace

// ============================================================================
// GamepadState helpers
// ============================================================================

GamepadState::Stick GamepadState::leftStick(float deadZone) const {
    return gamepads::applyRadialDeadZone(axis(GamepadAxis::LeftX), axis(GamepadAxis::LeftY), deadZone);
}

GamepadState::Stick GamepadState::rightStick(float deadZone) const {
    return gamepads::applyRadialDeadZone(axis(GamepadAxis::RightX), axis(GamepadAxis::RightY), deadZone);
}

float GamepadState::leftTrigger(float deadZone) const {
    return gamepads::applyDeadZone(axis(GamepadAxis::LeftTrigger), deadZone);
}

float GamepadState::rightTrigger(float deadZone) const {
    return gamepads::applyDeadZone(axis(GamepadAxis::RightTrigger), deadZone);
}

bool GamepadState::anyButton() const {
    return std::any_of(buttons.begin(), buttons.end(), [](bool b) { return b; });
}

namespace gamepads {

bool available() {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    return r.refs > 0 && subsystemUp();
}

std::vector<JoystickID> connected() {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    std::vector<JoystickID> out;
    for (const auto& d : r.devices) {
        if (d.pad) out.push_back(d.id);
    }
    return out;
}

std::vector<JoystickID> connectedJoysticks() {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    std::vector<JoystickID> out;
    for (const auto& d : r.devices) out.push_back(d.id);
    return out;
}

JoystickID fromSlot(int slot) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    for (const auto& d : r.devices) {
        if (d.slot == slot && d.pad) return d.id;
    }
    return 0;
}

JoystickID fromPlayerIndex(int playerIndex) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    for (const auto& d : r.devices) {
        if (d.pad && SDL_GetGamepadPlayerIndex(d.pad) == playerIndex) return d.id;
    }
    return 0;
}

bool isConnected(JoystickID id) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    Device* d = findLocked(r, id);
    if (!d) return false;
    if (d->pad) return SDL_GamepadConnected(d->pad);
    return d->ownJoy && SDL_JoystickConnected(d->ownJoy);
}

int slot(JoystickID id) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    Device* d = findLocked(r, id);
    return d ? d->slot : -1;
}

std::optional<GamepadInfo> info(JoystickID id) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    Device* d = findLocked(r, id);
    if (!d) return std::nullopt;

    GamepadInfo info;
    info.id = id;
    info.slot = d->slot;
    info.isGamepad = d->pad != nullptr;

    SDL_Joystick* joy = d->joystick();
    auto str = [](const char* s) { return s ? std::string(s) : std::string(); };

    if (d->pad) {
        SDL_Gamepad* pad = d->pad;
        info.name = str(SDL_GetGamepadName(pad));
        info.path = str(SDL_GetGamepadPath(pad));
        info.serial = str(SDL_GetGamepadSerial(pad));
        info.type = static_cast<GamepadType>(SDL_GetGamepadType(pad));
        info.realType = static_cast<GamepadType>(SDL_GetRealGamepadType(pad));
        info.vendor = SDL_GetGamepadVendor(pad);
        info.product = SDL_GetGamepadProduct(pad);
        info.productVersion = SDL_GetGamepadProductVersion(pad);
        info.playerIndex = SDL_GetGamepadPlayerIndex(pad);
        info.touchpadCount = SDL_GetNumGamepadTouchpads(pad);
        info.hasAccelerometer = SDL_GamepadHasSensor(pad, SDL_SENSOR_ACCEL);
        info.hasGyroscope = SDL_GamepadHasSensor(pad, SDL_SENSOR_GYRO);
        SDL_PropertiesID props = SDL_GetGamepadProperties(pad);
        info.hasRumble = SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false);
        info.hasTriggerRumble = SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_TRIGGER_RUMBLE_BOOLEAN, false);
        info.hasRGBLED = SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN, false);
        info.hasPlayerLED = SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_PLAYER_LED_BOOLEAN, false);
        switch (SDL_GetGamepadConnectionState(pad)) {
            case SDL_JOYSTICK_CONNECTION_WIRED: info.connection = GamepadConnection::Wired; break;
            case SDL_JOYSTICK_CONNECTION_WIRELESS: info.connection = GamepadConnection::Wireless; break;
            default: break;
        }
    } else if (joy) {
        info.name = str(SDL_GetJoystickName(joy));
        info.path = str(SDL_GetJoystickPath(joy));
        info.serial = str(SDL_GetJoystickSerial(joy));
        info.vendor = SDL_GetJoystickVendor(joy);
        info.product = SDL_GetJoystickProduct(joy);
        info.productVersion = SDL_GetJoystickProductVersion(joy);
        info.playerIndex = SDL_GetJoystickPlayerIndex(joy);
        SDL_PropertiesID props = SDL_GetJoystickProperties(joy);
        info.hasRumble = SDL_GetBooleanProperty(props, SDL_PROP_JOYSTICK_CAP_RUMBLE_BOOLEAN, false);
        info.hasTriggerRumble = SDL_GetBooleanProperty(props, SDL_PROP_JOYSTICK_CAP_TRIGGER_RUMBLE_BOOLEAN, false);
        info.hasRGBLED = SDL_GetBooleanProperty(props, SDL_PROP_JOYSTICK_CAP_RGB_LED_BOOLEAN, false);
        info.hasPlayerLED = SDL_GetBooleanProperty(props, SDL_PROP_JOYSTICK_CAP_PLAYER_LED_BOOLEAN, false);
        switch (SDL_GetJoystickConnectionState(joy)) {
            case SDL_JOYSTICK_CONNECTION_WIRED: info.connection = GamepadConnection::Wired; break;
            case SDL_JOYSTICK_CONNECTION_WIRELESS: info.connection = GamepadConnection::Wireless; break;
            default: break;
        }
    }

    if (joy) {
        char guid[64] = {};
        SDL_GUIDToString(SDL_GetJoystickGUID(joy), guid, sizeof(guid));
        info.guid = guid;
        info.joystickAxes = std::max(0, SDL_GetNumJoystickAxes(joy));
        info.joystickButtons = std::max(0, SDL_GetNumJoystickButtons(joy));
        info.joystickHats = std::max(0, SDL_GetNumJoystickHats(joy));
        info.joystickBalls = std::max(0, SDL_GetNumJoystickBalls(joy));
    }
    return info;
}

GamepadState state(JoystickID id) {
    GamepadState s;
    s.id = id;
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    SDL_Gamepad* pad = padLocked(r, id);
    if (!pad || !SDL_GamepadConnected(pad)) return s;

    s.connected = true;
    for (int i = 0; i < kGamepadButtonCount; ++i) {
        s.buttons[i] = SDL_GetGamepadButton(pad, static_cast<SDL_GamepadButton>(i));
    }
    for (int i = 0; i < kGamepadAxisCount; ++i) {
        float v = axisToFloat(SDL_GetGamepadAxis(pad, static_cast<SDL_GamepadAxis>(i)));
        // Triggers are 0..32767
        if (i == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || i == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
            v = std::max(0.0f, v);
        }
        s.axes[i] = v;
    }
    if (SDL_GetNumGamepadTouchpads(pad) > 0) {
        bool down = false;
        float x = 0, y = 0, p = 0;
        if (SDL_GetGamepadTouchpadFinger(pad, 0, 0, &down, &x, &y, &p)) {
            s.touch = {down, x, y, p};
        }
    }
    int percent = -1;
    s.power = static_cast<GamepadPower>(SDL_GetGamepadPowerInfo(pad, &percent));
    s.batteryPercent = percent;
    return s;
}

JoystickState joystickState(JoystickID id) {
    JoystickState s;
    s.id = id;
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    Device* d = findLocked(r, id);
    SDL_Joystick* joy = d ? d->joystick() : nullptr;
    if (!joy || !SDL_JoystickConnected(joy)) return s;

    s.connected = true;
    const int axes = std::max(0, SDL_GetNumJoystickAxes(joy));
    const int buttons = std::max(0, SDL_GetNumJoystickButtons(joy));
    const int hats = std::max(0, SDL_GetNumJoystickHats(joy));
    s.axes.resize(axes);
    s.buttons.resize(buttons);
    s.hats.resize(hats);
    for (int i = 0; i < axes; ++i) s.axes[i] = axisToFloat(SDL_GetJoystickAxis(joy, i));
    for (int i = 0; i < buttons; ++i) s.buttons[i] = SDL_GetJoystickButton(joy, i);
    for (int i = 0; i < hats; ++i) s.hats[i] = static_cast<HatPosition>(SDL_GetJoystickHat(joy, i));
    return s;
}

GamepadTouch touchpadFinger(JoystickID id, int touchpad, int finger) {
    GamepadTouch t;
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    if (SDL_Gamepad* pad = padLocked(r, id)) {
        SDL_GetGamepadTouchpadFinger(pad, touchpad, finger, &t.down, &t.x, &t.y, &t.pressure);
    }
    return t;
}

int touchpadFingerCount(JoystickID id, int touchpad) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    SDL_Gamepad* pad = padLocked(r, id);
    return pad ? std::max(0, SDL_GetNumGamepadTouchpadFingers(pad, touchpad)) : 0;
}

bool rumble(JoystickID id, float lowFrequency, float highFrequency, uint32_t durationMs) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    Device* d = findLocked(r, id);
    if (!d) return false;
    if (d->pad) return SDL_RumbleGamepad(d->pad, toMotor(lowFrequency), toMotor(highFrequency), durationMs);
    return SDL_RumbleJoystick(d->ownJoy, toMotor(lowFrequency), toMotor(highFrequency), durationMs);
}

bool rumbleTriggers(JoystickID id, float left, float right, uint32_t durationMs) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    Device* d = findLocked(r, id);
    if (!d) return false;
    if (d->pad) return SDL_RumbleGamepadTriggers(d->pad, toMotor(left), toMotor(right), durationMs);
    return SDL_RumbleJoystickTriggers(d->ownJoy, toMotor(left), toMotor(right), durationMs);
}

bool setLED(JoystickID id, uint8_t red, uint8_t green, uint8_t blue) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    Device* d = findLocked(r, id);
    if (!d) return false;
    if (d->pad) return SDL_SetGamepadLED(d->pad, red, green, blue);
    return SDL_SetJoystickLED(d->ownJoy, red, green, blue);
}

bool setPlayerIndex(JoystickID id, int playerIndex) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    Device* d = findLocked(r, id);
    if (!d) return false;
    if (d->pad) return SDL_SetGamepadPlayerIndex(d->pad, playerIndex);
    return SDL_SetJoystickPlayerIndex(d->ownJoy, playerIndex);
}

bool hasSensor(JoystickID id, GamepadSensor sensor) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    SDL_Gamepad* pad = padLocked(r, id);
    return pad && SDL_GamepadHasSensor(pad, static_cast<SDL_SensorType>(sensor));
}

bool setSensorEnabled(JoystickID id, GamepadSensor sensor, bool enabled) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    SDL_Gamepad* pad = padLocked(r, id);
    return pad && SDL_SetGamepadSensorEnabled(pad, static_cast<SDL_SensorType>(sensor), enabled);
}

bool sensorEnabled(JoystickID id, GamepadSensor sensor) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    SDL_Gamepad* pad = padLocked(r, id);
    return pad && SDL_GamepadSensorEnabled(pad, static_cast<SDL_SensorType>(sensor));
}

std::optional<std::array<float, 3>> sensorData(JoystickID id, GamepadSensor sensor) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    SDL_Gamepad* pad = padLocked(r, id);
    std::array<float, 3> data{};
    if (!pad || !SDL_GamepadSensorEnabled(pad, static_cast<SDL_SensorType>(sensor)) ||
        !SDL_GetGamepadSensorData(pad, static_cast<SDL_SensorType>(sensor), data.data(), 3)) {
        return std::nullopt;
    }
    return data;
}

float sensorRate(JoystickID id, GamepadSensor sensor) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    SDL_Gamepad* pad = padLocked(r, id);
    return pad ? SDL_GetGamepadSensorDataRate(pad, static_cast<SDL_SensorType>(sensor)) : 0.0f;
}

int addMappings(const std::string& mappings) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    if (!subsystemUp()) {
        // SDL_AddGamepadMapping needs the subsystem; keep them for acquire
        r.pendingMappings += mappings;
        r.pendingMappings += '\n';
        int lines = 0;
        for (char c : mappings) lines += (c == '\n');
        return lines + (mappings.empty() || mappings.back() == '\n' ? 0 : 1);
    }
    SDL_IOStream* io = SDL_IOFromConstMem(mappings.data(), mappings.size());
    int n = io ? SDL_AddGamepadMappingsFromIO(io, true) : -1;
    if (n < 0) log::warn("MGFX: gamepad mappings rejected: {}", SDL_GetError());
    syncLocked(r);  // a joystick may have become a gamepad
    return n;
}

int addMappingsFromFile(const std::string& path) {
    size_t size = 0;
    void* data = SDL_LoadFile(path.c_str(), &size);
    if (!data) {
        log::warn("MGFX: could not read gamepad mappings {}: {}", path, SDL_GetError());
        return -1;
    }
    std::string text(static_cast<const char*>(data), size);
    SDL_free(data);
    return addMappings(text);
}

std::string mapping(JoystickID id) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    SDL_Gamepad* pad = padLocked(r, id);
    if (!pad) return {};
    char* m = SDL_GetGamepadMapping(pad);
    std::string out = m ? m : "";
    SDL_free(m);
    return out;
}

const char* buttonName(GamepadButton button) {
    const char* s = SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(button));
    return s ? s : "";
}

const char* axisName(GamepadAxis axis) {
    const char* s = SDL_GetGamepadStringForAxis(static_cast<SDL_GamepadAxis>(axis));
    return s ? s : "";
}

GamepadButton buttonFromName(const std::string& name) {
    auto b = SDL_GetGamepadButtonFromString(name.c_str());
    return b == SDL_GAMEPAD_BUTTON_INVALID ? GamepadButton::Invalid : static_cast<GamepadButton>(b);
}

GamepadAxis axisFromName(const std::string& name) {
    auto a = SDL_GetGamepadAxisFromString(name.c_str());
    return a == SDL_GAMEPAD_AXIS_INVALID ? GamepadAxis::Invalid : static_cast<GamepadAxis>(a);
}

const char* typeName(GamepadType type) {
    if (type == GamepadType::Unknown) return "unknown";
    const char* s = SDL_GetGamepadStringForType(static_cast<SDL_GamepadType>(type));
    return s ? s : "unknown";
}

GamepadType typeFromName(const std::string& name) {
    return static_cast<GamepadType>(SDL_GetGamepadTypeFromString(name.c_str()));
}

GamepadButtonLabel buttonLabel(GamepadType type, GamepadButton button) {
    return static_cast<GamepadButtonLabel>(SDL_GetGamepadButtonLabelForType(
        static_cast<SDL_GamepadType>(type), static_cast<SDL_GamepadButton>(button)));
}

std::string buttonDisplayName(GamepadType type, GamepadButton button) {
    switch (buttonLabel(type, button)) {
        case GamepadButtonLabel::A: return "A";
        case GamepadButtonLabel::B: return "B";
        case GamepadButtonLabel::X: return "X";
        case GamepadButtonLabel::Y: return "Y";
        case GamepadButtonLabel::Cross: return "Cross";
        case GamepadButtonLabel::Circle: return "Circle";
        case GamepadButtonLabel::Square: return "Square";
        case GamepadButtonLabel::Triangle: return "Triangle";
        default: break;
    }

    const bool ps = type == GamepadType::PS3 || type == GamepadType::PS4 || type == GamepadType::PS5;
    const bool nintendo = type == GamepadType::SwitchPro || type == GamepadType::SwitchJoyConLeft ||
                          type == GamepadType::SwitchJoyConRight || type == GamepadType::SwitchJoyConPair;
    const bool xbox = type == GamepadType::Xbox360 || type == GamepadType::XboxOne;

    switch (button) {
        case GamepadButton::LeftShoulder: return ps ? "L1" : nintendo ? "L" : "LB";
        case GamepadButton::RightShoulder: return ps ? "R1" : nintendo ? "R" : "RB";
        case GamepadButton::LeftStick: return ps ? "L3" : "LS";
        case GamepadButton::RightStick: return ps ? "R3" : "RS";
        case GamepadButton::Back:
            if (type == GamepadType::PS5) return "Create";
            if (type == GamepadType::PS4) return "Share";
            if (type == GamepadType::PS3) return "Select";
            if (nintendo) return "-";
            if (type == GamepadType::XboxOne) return "View";
            return "Back";
        case GamepadButton::Start:
            if (type == GamepadType::PS4 || type == GamepadType::PS5) return "Options";
            if (nintendo) return "+";
            if (type == GamepadType::XboxOne) return "Menu";
            return "Start";
        case GamepadButton::Guide: return ps ? "PS" : nintendo ? "Home" : xbox ? "Xbox" : "Guide";
        case GamepadButton::DPadUp: return "Up";
        case GamepadButton::DPadDown: return "Down";
        case GamepadButton::DPadLeft: return "Left";
        case GamepadButton::DPadRight: return "Right";
        case GamepadButton::Touchpad: return "Touchpad";
        case GamepadButton::Misc1:
            if (type == GamepadType::PS5) return "Mic";
            if (nintendo) return "Capture";
            if (type == GamepadType::XboxOne) return "Share";
            return "Misc";
        case GamepadButton::RightPaddle1: return "P1";
        case GamepadButton::LeftPaddle1: return "P3";
        case GamepadButton::RightPaddle2: return "P2";
        case GamepadButton::LeftPaddle2: return "P4";
        default: break;
    }
    return buttonName(button);
}

int standardButtonIndex(GamepadButton button) {
    switch (button) {
        case GamepadButton::South: return 0;
        case GamepadButton::East: return 1;
        case GamepadButton::West: return 2;
        case GamepadButton::North: return 3;
        case GamepadButton::LeftShoulder: return 4;
        case GamepadButton::RightShoulder: return 5;
        case GamepadButton::Back: return 8;
        case GamepadButton::Start: return 9;
        case GamepadButton::LeftStick: return 10;
        case GamepadButton::RightStick: return 11;
        case GamepadButton::DPadUp: return 12;
        case GamepadButton::DPadDown: return 13;
        case GamepadButton::DPadLeft: return 14;
        case GamepadButton::DPadRight: return 15;
        case GamepadButton::Guide: return 16;
        case GamepadButton::Touchpad: return 17;
        default: return -1;
    }
}

float applyDeadZone(float value, float deadZone) {
    deadZone = std::clamp(deadZone, 0.0f, 0.99f);
    const float mag = std::fabs(value);
    if (mag <= deadZone) return 0.0f;
    const float scaled = std::min(1.0f, (mag - deadZone) / (1.0f - deadZone));
    return value < 0 ? -scaled : scaled;
}

GamepadState::Stick applyRadialDeadZone(float x, float y, float deadZone) {
    deadZone = std::clamp(deadZone, 0.0f, 0.99f);
    const float mag = std::sqrt(x * x + y * y);
    if (mag <= deadZone || mag <= 0.0f) return {};
    const float scaled = std::min(1.0f, (mag - deadZone) / (1.0f - deadZone));
    return {x / mag * scaled, y / mag * scaled};
}

// ---- Virtual gamepads ----

namespace {

using Virtual = Registry::Virtual;

Virtual* findVirtualLocked(Registry& r, JoystickID id) {
    for (auto& v : r.virtuals) {
        if (v->id == id) return v.get();
    }
    return nullptr;
}

SDL_Joystick* virtualJoystickLocked(Registry& r, JoystickID id) {
    if (!findVirtualLocked(r, id)) return nullptr;
    Device* d = findLocked(r, id);
    return d ? d->joystick() : nullptr;
}

float fromMotor(Uint16 v) { return static_cast<float>(v) / 65535.0f; }

bool SDLCALL virtualRumble(void* userdata, Uint16 low, Uint16 high) {
    auto* v = static_cast<Virtual*>(userdata);
    std::lock_guard lock(v->mutex);
    v->out.lowFrequencyRumble = fromMotor(low);
    v->out.highFrequencyRumble = fromMotor(high);
    return true;
}

bool SDLCALL virtualRumbleTriggers(void* userdata, Uint16 left, Uint16 right) {
    auto* v = static_cast<Virtual*>(userdata);
    std::lock_guard lock(v->mutex);
    v->out.leftTriggerRumble = fromMotor(left);
    v->out.rightTriggerRumble = fromMotor(right);
    return true;
}

bool SDLCALL virtualSetLED(void* userdata, Uint8 red, Uint8 green, Uint8 blue) {
    auto* v = static_cast<Virtual*>(userdata);
    std::lock_guard lock(v->mutex);
    v->out.led[0] = red;
    v->out.led[1] = green;
    v->out.led[2] = blue;
    return true;
}

void SDLCALL virtualSetPlayerIndex(void* userdata, int playerIndex) {
    auto* v = static_cast<Virtual*>(userdata);
    std::lock_guard lock(v->mutex);
    v->out.playerIndex = playerIndex;
}

bool SDLCALL virtualSetSensorsEnabled(void* userdata, bool enabled) {
    auto* v = static_cast<Virtual*>(userdata);
    std::lock_guard lock(v->mutex);
    v->out.sensorsEnabled = enabled;
    return true;
}

void virtualIds(GamepadType type, Uint16& vendor, Uint16& product) {
    switch (type) {
        case GamepadType::Xbox360: vendor = 0x045e; product = 0x028e; break;
        case GamepadType::XboxOne: vendor = 0x045e; product = 0x0b12; break;
        case GamepadType::PS3: vendor = 0x054c; product = 0x0268; break;
        case GamepadType::PS4: vendor = 0x054c; product = 0x09cc; break;
        case GamepadType::PS5: vendor = 0x054c; product = 0x0ce6; break;
        case GamepadType::SwitchPro: vendor = 0x057e; product = 0x2009; break;
        case GamepadType::SwitchJoyConLeft: vendor = 0x057e; product = 0x2006; break;
        case GamepadType::SwitchJoyConRight: vendor = 0x057e; product = 0x2007; break;
        case GamepadType::SwitchJoyConPair: vendor = 0x057e; product = 0x2008; break;
        case GamepadType::GameCube: vendor = 0x057e; product = 0x0337; break;
        case GamepadType::Steam: vendor = 0x28de; product = 0x1102; break;
        default: vendor = 0; product = 0; break;
    }
}

} // namespace

JoystickID attachVirtualGamepad(const std::string& name, GamepadType type) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    if (r.refs == 0 || !subsystemUp()) {
        static bool warned = false;
        if (!warned) {
            warned = true;
            log::warn("MGFX: attachVirtualGamepad() before controller support started "
                      "(it starts once the first frame is on screen)");
        }
        return 0;
    }

    auto v = std::make_unique<Virtual>();

    static const SDL_VirtualJoystickTouchpadDesc touchpad = {2, {0, 0, 0}};
    static const SDL_VirtualJoystickSensorDesc sensors[] = {
        {SDL_SENSOR_ACCEL, 250.0f},
        {SDL_SENSOR_GYRO, 250.0f},
    };

    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    virtualIds(type, desc.vendor_id, desc.product_id);
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.ntouchpads = 1;
    desc.touchpads = &touchpad;
    desc.nsensors = 2;
    desc.sensors = sensors;
    desc.button_mask = 0xFFFFFFFFu >> (32 - SDL_GAMEPAD_BUTTON_COUNT);
    desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
    desc.name = name.c_str();
    desc.userdata = v.get();
    desc.Rumble = virtualRumble;
    desc.RumbleTriggers = virtualRumbleTriggers;
    desc.SetLED = virtualSetLED;
    desc.SetPlayerIndex = virtualSetPlayerIndex;
    desc.SetSensorsEnabled = virtualSetSensorsEnabled;

    JoystickID id = SDL_AttachVirtualJoystick(&desc);
    if (!id) {
        log::warn("MGFX: could not attach a virtual gamepad: {}", SDL_GetError());
        return 0;
    }
    v->id = id;
    r.virtuals.push_back(std::move(v));
    syncLocked(r);

    // Triggers rest at 0 (SDL starts every axis at 0, the middle of -32768..32767,
    // which a gamepad mapping reads as a half-pressed trigger)
    if (SDL_Joystick* joy = virtualJoystickLocked(r, id)) {
        SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
        SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
    }
    return id;
}

bool detachVirtualGamepad(JoystickID id) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    auto it = std::find_if(r.virtuals.begin(), r.virtuals.end(),
                           [id](const auto& v) { return v->id == id; });
    if (it == r.virtuals.end()) return false;
    // Our handle stays open until the removal event has been dispatched (like
    // an unplugged controller), so callbacks can still look the device up
    bool ok = SDL_DetachVirtualJoystick(id);
    r.virtuals.erase(it);
    return ok;
}

bool isVirtual(JoystickID id) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    return findVirtualLocked(r, id) != nullptr;
}

bool setVirtualButton(JoystickID id, GamepadButton button, bool down) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    SDL_Joystick* joy = virtualJoystickLocked(r, id);
    return joy && SDL_SetJoystickVirtualButton(joy, static_cast<int>(button), down);
}

bool setVirtualAxis(JoystickID id, GamepadAxis axis, float value) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    SDL_Joystick* joy = virtualJoystickLocked(r, id);
    if (!joy) return false;
    Sint16 raw;
    if (axis == GamepadAxis::LeftTrigger || axis == GamepadAxis::RightTrigger) {
        // The automatic mapping of a virtual gamepad reads triggers over the full range
        raw = static_cast<Sint16>(std::clamp(value, 0.0f, 1.0f) * 65535.0f - 32768.0f);
    } else {
        const float v = std::clamp(value, -1.0f, 1.0f);
        raw = static_cast<Sint16>(v < 0 ? v * 32768.0f : v * 32767.0f);
    }
    return SDL_SetJoystickVirtualAxis(joy, static_cast<int>(axis), raw);
}

bool setVirtualTouch(JoystickID id, bool down, float x, float y, float pressure) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    SDL_Joystick* joy = virtualJoystickLocked(r, id);
    return joy && SDL_SetJoystickVirtualTouchpad(joy, 0, 0, down, x, y, pressure);
}

bool sendVirtualSensor(JoystickID id, GamepadSensor sensor, float x, float y, float z) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    SDL_Joystick* joy = virtualJoystickLocked(r, id);
    const float data[3] = {x, y, z};
    return joy && SDL_SendJoystickVirtualSensorData(joy, static_cast<SDL_SensorType>(sensor),
                                                    SDL_GetTicksNS(), data, 3);
}

VirtualGamepadOutput virtualOutput(JoystickID id) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    Virtual* v = findVirtualLocked(r, id);
    if (!v) return {};
    std::lock_guard vlock(v->mutex);
    return v->out;
}

} // namespace gamepads

// ============================================================================
// GamepadTracker
// ============================================================================

void GamepadTracker::update() {
    auto now = gamepads::connected();
    added_.clear();
    removed_.clear();
    for (auto id : now) {
        if (std::find(ids_.begin(), ids_.end(), id) == ids_.end()) added_.push_back(id);
    }
    for (auto id : ids_) {
        if (std::find(now.begin(), now.end(), id) == now.end()) removed_.push_back(id);
    }

    std::vector<std::pair<JoystickID, Entry>> next;
    next.reserve(now.size());
    for (auto id : now) {
        Entry e;
        if (const Entry* old = find(id)) e.prev = old->cur;
        e.cur = gamepads::state(id);
        next.emplace_back(id, e);
    }
    entries_ = std::move(next);
    ids_ = std::move(now);
}

const GamepadTracker::Entry* GamepadTracker::find(JoystickID id) const {
    for (const auto& [eid, e] : entries_) {
        if (eid == id) return &e;
    }
    return nullptr;
}

const GamepadState& GamepadTracker::state(JoystickID id) const {
    static const GamepadState none;
    const Entry* e = find(id);
    return e ? e->cur : none;
}

bool GamepadTracker::down(JoystickID id, GamepadButton b) const {
    const Entry* e = find(id);
    return e && e->cur.button(b);
}

bool GamepadTracker::pressed(JoystickID id, GamepadButton b) const {
    const Entry* e = find(id);
    return e && e->cur.button(b) && !e->prev.button(b);
}

bool GamepadTracker::released(JoystickID id, GamepadButton b) const {
    const Entry* e = find(id);
    return e && !e->cur.button(b) && e->prev.button(b);
}

bool GamepadTracker::pressedAny(GamepadButton b) const {
    return std::any_of(ids_.begin(), ids_.end(), [&](JoystickID id) { return pressed(id, b); });
}

bool GamepadTracker::downAny(GamepadButton b) const {
    return std::any_of(ids_.begin(), ids_.end(), [&](JoystickID id) { return down(id, b); });
}

// ============================================================================
// Lifecycle (driven by Context)
// ============================================================================

namespace detail {

void gamepadsAcquire() {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    if (r.refs++ == 0 && subsystemUp() && !r.pendingMappings.empty()) {
        SDL_IOStream* io = SDL_IOFromConstMem(r.pendingMappings.data(), r.pendingMappings.size());
        if (!io || SDL_AddGamepadMappingsFromIO(io, true) < 0) {
            log::warn("MGFX: gamepad mappings rejected: {}", SDL_GetError());
        }
        r.pendingMappings.clear();
    }
    syncLocked(r);
}

void gamepadsRelease() {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    if (r.refs == 0) return;
    if (--r.refs == 0) {
        for (auto& d : r.devices) closeLocked(d);
        r.devices.clear();
        for (auto& v : r.virtuals) SDL_DetachVirtualJoystick(v->id);
        r.virtuals.clear();
    }
}

void gamepadsSync() {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    syncLocked(r);
}

} // namespace detail

} // namespace mgfx
