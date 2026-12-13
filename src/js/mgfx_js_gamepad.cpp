#include "mgfx_js_internal.h"

#ifdef MGFX_HAS_JS

#include "mgfx_gamepad.h"

namespace mgfx {
using namespace js_detail;

// ------------------------------------------------------------------
// Game controllers: navigator.getGamepads() and friends (mgfx_gamepad.h)
// ------------------------------------------------------------------
static std::string gamepadJsonString(const std::string& s)
{
    std::string out = "\"";
    for (unsigned char ch : s) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (ch < 0x20) out += std::format("\\u{:04x}", static_cast<int>(ch));
                else out += static_cast<char>(ch);
        }
    }
    return out + "\"";
}

static std::optional<GamepadSensor> gamepadSensorFromName(const std::string& name)
{
    if (name == "accelerometer" || name == "accel") return GamepadSensor::Accelerometer;
    if (name == "gyroscope" || name == "gyro") return GamepadSensor::Gyroscope;
    if (name == "accelerometer-left") return GamepadSensor::AccelerometerLeft;
    if (name == "gyroscope-left") return GamepadSensor::GyroscopeLeft;
    if (name == "accelerometer-right") return GamepadSensor::AccelerometerRight;
    if (name == "gyroscope-right") return GamepadSensor::GyroscopeRight;
    return std::nullopt;
}

static const char* gamepadPowerName(GamepadPower p)
{
    switch (p) {
        case GamepadPower::OnBattery: return "battery";
        case GamepadPower::NoBattery: return "wired";
        case GamepadPower::Charging: return "charging";
        case GamepadPower::Charged: return "charged";
        default: return "unknown";
    }
}

// One gamepad as JSON, in the browser's "standard" layout plus MGFX extras
static std::string gamepadToJson(JoystickID id, double timestamp)
{
    auto info = gamepads::info(id);
    if (!info || !info->isGamepad) return "null";
    const GamepadState s = gamepads::state(id);

    // Standard buttons 0..16 (17 = touchpad click on controllers with one)
    const int count = info->touchpadCount > 0 ? 18 : 17;
    std::string buttons = "[";
    for (int i = 0; i < count; ++i) {
        float value = 0.0f;
        if (i == 6) value = s.axis(GamepadAxis::LeftTrigger);
        else if (i == 7) value = s.axis(GamepadAxis::RightTrigger);
        else {
            for (int b = 0; b < kGamepadButtonCount; ++b) {
                if (gamepads::standardButtonIndex(static_cast<GamepadButton>(b)) == i) {
                    value = s.buttons[b] ? 1.0f : 0.0f;
                    break;
                }
            }
        }
        // Like browsers, a trigger counts as pressed past a small threshold
        const bool pressed = (i == 6 || i == 7) ? value > 0.12f : value > 0.5f;
        if (i) buttons += ',';
        buttons += std::format("[{},{}]", pressed ? 1 : 0, value);
    }
    buttons += "]";

    // Buttons outside the standard layout, by SDL name
    std::string extra = "{";
    bool first = true;
    for (int b = 0; b < kGamepadButtonCount; ++b) {
        auto button = static_cast<GamepadButton>(b);
        if (gamepads::standardButtonIndex(button) >= 0) continue;
        if (!first) extra += ',';
        first = false;
        extra += std::format("\"{}\":{}", gamepads::buttonName(button), s.buttons[b] ? "true" : "false");
    }
    extra += "}";

    // Browsers report a device as "Name (Vendor: xxxx Product: xxxx)"
    const std::string idString = std::format("{} (Vendor: {:04x} Product: {:04x})",
                                             info->name, info->vendor, info->product);
    return std::format(
        "{{\"sdlId\":{},\"index\":{},\"id\":{},\"name\":{},\"type\":\"{}\",\"connected\":{},"
        "\"timestamp\":{},\"buttons\":{},\"axes\":[{},{},{},{}],\"triggers\":[{},{}],"
        "\"extraButtons\":{},\"touch\":{{\"down\":{},\"x\":{},\"y\":{},\"pressure\":{}}},"
        "\"touchpads\":{},\"battery\":{{\"state\":\"{}\",\"level\":{}}},\"playerIndex\":{},"
        "\"wireless\":{},\"hasRumble\":{},\"hasTriggerRumble\":{},\"hasLED\":{},"
        "\"hasAccelerometer\":{},\"hasGyroscope\":{}}}",
        id, info->slot, gamepadJsonString(idString), gamepadJsonString(info->name),
        gamepads::typeName(info->type), s.connected ? "true" : "false", timestamp, buttons,
        s.axis(GamepadAxis::LeftX), s.axis(GamepadAxis::LeftY),
        s.axis(GamepadAxis::RightX), s.axis(GamepadAxis::RightY),
        s.axis(GamepadAxis::LeftTrigger), s.axis(GamepadAxis::RightTrigger),
        extra, s.touch.down ? "true" : "false", s.touch.x, s.touch.y, s.touch.pressure,
        info->touchpadCount, gamepadPowerName(s.power),
        s.batteryPercent >= 0 ? std::format("{}", s.batteryPercent / 100.0) : std::string("null"),
        info->playerIndex,
        info->connection == GamepadConnection::Wireless ? "true" : "false",
        info->hasRumble ? "true" : "false", info->hasTriggerRumble ? "true" : "false",
        info->hasRGBLED ? "true" : "false",
        info->hasAccelerometer ? "true" : "false", info->hasGyroscope ? "true" : "false");
}

void JsContext::Impl::registerGamepadBindings()
{
    auto& ctx = *jsContext;

    // All connected gamepads as a JSON array, in slot order
    registerFunc(ctx, "_gamepad_list", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        const double now = getCurrentTimeMs();
        std::string json = "[";
        bool first = true;
        for (auto id : gamepads::connected()) {
            auto pad = gamepadToJson(id, now);
            if (pad == "null") continue;
            if (!first) json += ',';
            first = false;
            json += pad;
        }
        json += "]";
        return c.string(json);
    });

    registerFunc(ctx, "_gamepad_get", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
        return c.string(gamepadToJson(id, getCurrentTimeMs()));
    });

    registerFunc(ctx, "_gamepad_rumble", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
        bool ok = gamepads::rumble(id, static_cast<float>(getArg<double>(args, 1, 0.0)),
                                   static_cast<float>(getArg<double>(args, 2, 0.0)),
                                   static_cast<uint32_t>(std::max(0.0, getArg<double>(args, 3, 0.0))));
        return c.boolean(ok);
    });

    registerFunc(ctx, "_gamepad_rumbleTriggers", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
        bool ok = gamepads::rumbleTriggers(id, static_cast<float>(getArg<double>(args, 1, 0.0)),
                                           static_cast<float>(getArg<double>(args, 2, 0.0)),
                                           static_cast<uint32_t>(std::max(0.0, getArg<double>(args, 3, 0.0))));
        return c.boolean(ok);
    });

    registerFunc(ctx, "_gamepad_setLED", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
        auto channel = [&](size_t i) {
            return static_cast<uint8_t>(std::clamp(getArg<double>(args, i, 0.0), 0.0, 255.0));
        };
        return c.boolean(gamepads::setLED(id, channel(1), channel(2), channel(3)));
    });

    registerFunc(ctx, "_gamepad_setPlayerIndex", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
        return c.boolean(gamepads::setPlayerIndex(id, getArg<int>(args, 1, -1)));
    });

    registerFunc(ctx, "_gamepad_setSensorEnabled", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
        auto sensor = gamepadSensorFromName(getArgStr(args, 1));
        if (!sensor) return c.boolean(false);
        return c.boolean(gamepads::setSensorEnabled(id, *sensor, getArg<bool>(args, 2, true)));
    });

    // [x, y, z] or null
    registerFunc(ctx, "_gamepad_sensorData", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
        auto sensor = gamepadSensorFromName(getArgStr(args, 1));
        if (!sensor) return c.null();
        auto data = gamepads::sensorData(id, *sensor);
        if (!data) return c.null();
        return c.string(std::format("[{},{},{}]", (*data)[0], (*data)[1], (*data)[2]));
    });

    registerFunc(ctx, "_gamepad_addMappings", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        return c.number(gamepads::addMappings(getArgStr(args, 0)));
    });

    // Virtual gamepads, for trying scripts without a controller
    registerFunc(ctx, "_gamepad_attachVirtual", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto name = getArgStr(args, 0, "MGFX Virtual Gamepad");
        auto type = gamepads::typeFromName(getArgStr(args, 1, "xboxone"));
        return c.number(gamepads::attachVirtualGamepad(name, type));
    });

    registerFunc(ctx, "_gamepad_detachVirtual", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        return c.boolean(gamepads::detachVirtualGamepad(static_cast<JoystickID>(getArg<double>(args, 0, 0.0))));
    });

    registerFunc(ctx, "_gamepad_setVirtualButton", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
        auto button = gamepads::buttonFromName(getArgStr(args, 1));
        return c.boolean(button != GamepadButton::Invalid &&
                         gamepads::setVirtualButton(id, button, getArg<bool>(args, 2, true)));
    });

    registerFunc(ctx, "_gamepad_setVirtualAxis", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
        auto axis = gamepads::axisFromName(getArgStr(args, 1));
        return c.boolean(axis != GamepadAxis::Invalid &&
                         gamepads::setVirtualAxis(id, axis, static_cast<float>(getArg<double>(args, 2, 0.0))));
    });

    registerFunc(ctx, "_gamepad_setVirtualTouch", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
        return c.boolean(gamepads::setVirtualTouch(id, getArg<bool>(args, 1, false),
                                                   static_cast<float>(getArg<double>(args, 2, 0.0)),
                                                   static_cast<float>(getArg<double>(args, 3, 0.0))));
    });

    registerFunc(ctx, "_gamepad_available", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.boolean(gamepads::available());
    });
}

const char js_detail::gamepadScript[] = R"JS(// ---------------------------------------------------------------------------
// Game controllers, as in the browser's Gamepad API
//
//   const pads = navigator.getGamepads();      // [Gamepad | null], by index
//   window.addEventListener('gamepadconnected', e => console.log(e.gamepad.id));
//
// Gamepads use the W3C "standard" layout: buttons[0..3] = A/B/X/Y (south, east,
// west, north), 4/5 = shoulders, 6/7 = triggers (analog .value), 8 = back,
// 9 = start, 10/11 = stick clicks, 12..15 = d-pad up/down/left/right,
// 16 = guide, 17 = touchpad click; axes = [leftX, leftY, rightX, rightY].
//
// MGFX additions: gamepad.name, .type ('xbox360', 'ps5', ...), .battery,
// .touch, .extraButtons (paddles, misc1...), .setLED(r, g, b),
// .setPlayerIndex(n), .enableSensor('gyroscope' | 'accelerometer'),
// .sensor(name) -> [x, y, z], .vibrationActuator.playEffect('trigger-rumble'),
// and events 'gamepadbuttondown' / 'gamepadbuttonup' / 'gamepadaxismove'.
// ---------------------------------------------------------------------------
class GamepadButton {
    constructor(pressed, value) {
        this.pressed = pressed;
        this.touched = pressed || value > 0;
        this.value = value;
    }
}

class GamepadHapticActuator {
    constructor(sdlId, hasTriggers) {
        this._id = sdlId;
        this.type = 'dual-rumble';
        this.effects = hasTriggers ? ['dual-rumble', 'trigger-rumble'] : ['dual-rumble'];
    }
    playEffect(type, params = {}) {
        const run = () => {
            const duration = params.duration ?? 200;
            let ok;
            if (type === 'trigger-rumble') {
                ok = _gamepad_rumbleTriggers(this._id, params.leftTrigger ?? 0, params.rightTrigger ?? 0, duration);
                if (params.strongMagnitude !== undefined || params.weakMagnitude !== undefined) {
                    _gamepad_rumble(this._id, params.strongMagnitude ?? 0, params.weakMagnitude ?? 0, duration);
                }
            } else if (type === 'dual-rumble') {
                ok = _gamepad_rumble(this._id, params.strongMagnitude ?? 0, params.weakMagnitude ?? 0, duration);
            } else {
                return Promise.reject(new Error(`Unsupported haptic effect: ${type}`));
            }
            return new Promise(resolve => setTimeout(() => resolve(ok ? 'complete' : 'preempted'), duration));
        };
        const delay = params.startDelay ?? 0;
        if (delay > 0) {
            return new Promise(resolve => setTimeout(() => run().then(resolve), delay));
        }
        return run();
    }
    reset() {
        _gamepad_rumble(this._id, 0, 0, 0);
        _gamepad_rumbleTriggers(this._id, 0, 0, 0);
        return Promise.resolve('complete');
    }
}

class Gamepad {
    constructor(d) {
        this._sdlId = d.sdlId;
        this.id = d.id;
        this.index = d.index;
        this.connected = d.connected;
        this.mapping = 'standard';
        this.timestamp = d.timestamp;
        this.buttons = d.buttons.map(b => new GamepadButton(!!b[0], b[1]));
        this.axes = d.axes;
        this.vibrationActuator = d.hasRumble || d.hasTriggerRumble
            ? new GamepadHapticActuator(d.sdlId, d.hasTriggerRumble) : null;
        // MGFX additions
        this.name = d.name;
        this.type = d.type;
        this.triggers = d.triggers;
        this.extraButtons = d.extraButtons;
        this.touch = d.touch;
        this.touchpads = d.touchpads;
        this.battery = d.battery;
        this.playerIndex = d.playerIndex;
        this.wireless = d.wireless;
        this.hasLED = d.hasLED;
        this.hasAccelerometer = d.hasAccelerometer;
        this.hasGyroscope = d.hasGyroscope;
    }
    setLED(r, g, b) { return _gamepad_setLED(this._sdlId, r, g, b); }
    setPlayerIndex(n) { return _gamepad_setPlayerIndex(this._sdlId, n); }
    enableSensor(name, enabled = true) { return _gamepad_setSensorEnabled(this._sdlId, String(name), !!enabled); }
    sensor(name) {
        const json = _gamepad_sensorData(this._sdlId, String(name));
        return json ? JSON.parse(json) : null;
    }
}

// Last known Gamepad per SDL id, so disconnect events can still describe it
const _gamepadLast = new Map();

function _gamepadFromJson(d) {
    const pad = new Gamepad(d);
    _gamepadLast.set(d.sdlId, pad);
    return pad;
}

function _gamepadForId(sdlId) {
    const json = _gamepad_get(sdlId);
    const d = json ? JSON.parse(json) : null;
    if (d) return _gamepadFromJson(d);
    const last = _gamepadLast.get(sdlId);
    if (last) last.connected = false;
    return last ?? null;
}

// Event object for gamepad events; .gamepad is only read from the device when used
function _gamepadEvent(sdlId, fields, disconnected) {
    const ev = Object.assign({}, fields);
    let pad;
    Object.defineProperty(ev, 'gamepad', {
        enumerable: true,
        get() {
            if (pad === undefined) {
                pad = _gamepadForId(sdlId);
                if (disconnected && pad) {
                    pad.connected = false;
                    _gamepadLast.delete(sdlId);
                }
            }
            return pad;
        }
    });
    return ev;
}

if (typeof navigator === 'undefined') {
    globalThis.navigator = {};
}
navigator.getGamepads = function() {
    const list = JSON.parse(_gamepad_list());
    const out = [];
    for (const d of list) {
        out[d.index] = _gamepadFromJson(d);
    }
    for (let i = 0; i < out.length; i++) {
        if (out[i] === undefined) out[i] = null;
    }
    return out;
};
// Virtual gamepad for trying scripts without a controller. Button names are
// SDL's: 'a' (south), 'b', 'x', 'y', 'back', 'guide', 'start', 'leftstick',
// 'rightstick', 'leftshoulder', 'rightshoulder', 'dpup', 'dpdown', 'dpleft',
// 'dpright', 'touchpad', ...; axes: 'leftx', 'lefty', 'rightx', 'righty',
// 'lefttrigger', 'righttrigger'. type: 'xboxone', 'ps5', 'switchpro', ...
// Returns null until controller support has started (after the first frame).
navigator.attachVirtualGamepad = function(name = 'MGFX Virtual Gamepad', type = 'xboxone') {
    const id = _gamepad_attachVirtual(String(name), String(type));
    if (!id) return null;
    return {
        id,
        setButton(button, down) { return _gamepad_setVirtualButton(id, String(button), !!down); },
        setAxis(axis, value) { return _gamepad_setVirtualAxis(id, String(axis), +value); },
        setTouch(down, x, y) { return _gamepad_setVirtualTouch(id, !!down, +x, +y); },
        detach() { return _gamepad_detachVirtual(id); },
    };
};
// Add SDL_GameControllerDB mappings ("guid,name,a:b0,..." lines)
navigator.addGamepadMappings = function(text) { return _gamepad_addMappings(String(text)); };

// Browser code listens for gamepad events on window
window.addEventListener = function(type, callback) { return canvas.addEventListener(type, callback); };
window.removeEventListener = function(type, fnName) { return canvas.removeEventListener(type, fnName); };
)JS";

} // namespace mgfx

#endif // MGFX_HAS_JS
