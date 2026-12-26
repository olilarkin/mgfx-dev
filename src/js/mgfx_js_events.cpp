#include "mgfx_js_internal.h"

#ifdef MGFX_HAS_JS

#include "mgfx_events.h"
#include "mgfx_gamepad.h"
#include "mgfx_motion.h"
#include <SDL3/SDL.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>

EM_JS(void, mgfxRequestMotionPermission, (), {
    const request = globalThis.DeviceMotionEvent && DeviceMotionEvent.requestPermission;
    if (!request || Module.mgfxMotionPermission === 1 || Module.mgfxMotionPermission === 0) return;
    Module.mgfxMotionPermission = 0;
    // Safari only asks from inside the handler of a tap or a key. Scripts get
    // their events a frame later, so if it refuses now, ask at the next tap.
    const taps = ["touchend", "click", "keydown"];
    let asking = false;
    const ask = () => {
        if (asking) return;
        asking = true;
        DeviceMotionEvent.requestPermission().then(result => {
            Module.mgfxMotionPermission = result === "granted" ? 1 : 2;
            for (const type of taps) removeEventListener(type, ask, true);
        }, () => { asking = false; });
    };
    for (const type of taps) addEventListener(type, ask, true);
    ask();
});
EM_JS(int, mgfxMotionPermission, (), { return Module.mgfxMotionPermission ?? 1; });
EM_JS(int, mgfxScreenAngle, (), {
    return globalThis.screen?.orientation?.angle ?? ((globalThis.orientation ?? 0) + 360) % 360;
});
#endif

namespace mgfx {
using namespace js_detail;

static std::string motionPermission()
{
#ifdef __EMSCRIPTEN__
    const int permission = mgfxMotionPermission();
    return permission == 0 ? "prompt" : permission == 1 ? "granted" : "denied";
#else
    return "granted";
#endif
}

// How far the picture is turned from the way the device is normally held, in
// degrees clockwise: 90 for a phone lying on its left side
static int screenAngle()
{
#ifdef __EMSCRIPTEN__
    return mgfxScreenAngle();
#else
    auto turns = [](SDL_DisplayOrientation o) {
        switch (o) {
            case SDL_ORIENTATION_LANDSCAPE: return 1;
            case SDL_ORIENTATION_PORTRAIT_FLIPPED: return 2;
            case SDL_ORIENTATION_LANDSCAPE_FLIPPED: return 3;
            default: return 0;
        }
    };
    const auto display = SDL_GetPrimaryDisplay();
    const auto current = SDL_GetCurrentDisplayOrientation(display);
    const auto natural = SDL_GetNaturalDisplayOrientation(display);
    if (current == SDL_ORIENTATION_UNKNOWN || natural == SDL_ORIENTATION_UNKNOWN) return 0;
    return (turns(current) - turns(natural) + 4) % 4 * 90;
#endif
}

// The sensors run only while a script listens to them, and not when rendering
// to a file, which has to give the same frames every time
void JsContext::Impl::updateMotionSensors()
{
    auto listening = [this](const char* type) {
        auto it = eventListeners.find(type);
        return it != eventListeners.end() && !it->second.empty();
    };
    const bool wanted = !virtualTime && (listening("devicemotion") || listening("deviceorientation"));
    if (wanted == motionAcquired) return;
    motionAcquired = wanted;
    motionSequence = 0;
    motionUnavailableSent = false;
    if (wanted) motion::acquire();
    else motion::release();
}

// Sends the latest reading, at most once per frame
void JsContext::Impl::dispatchMotion()
{
    if (!motionAcquired) return;

    std::string motionInit, orientationInit;
    if (const auto state = motion::state()) {
        if (state->sequence == motionSequence) return;
        motionSequence = state->sequence;
        auto xyz = [](const std::array<float, 3>& v) {
            return std::format("{{x:{},y:{},z:{}}}", v[0], v[1], v[2]);
        };
        const auto& r = state->rotationRate;
        motionInit = std::format("{{acceleration:{},accelerationIncludingGravity:{},rotationRate:{},interval:{}}}",
                                 xyz(state->acceleration), xyz(state->accelerationIncludingGravity),
                                 state->hasRotationRate
                                     ? std::format("{{alpha:{},beta:{},gamma:{}}}", r[0], r[1], r[2]) : "null",
                                 state->intervalMs);
        orientationInit = std::format("{{alpha:{},beta:{},gamma:{}}}", state->alpha, state->beta, state->gamma);
    } else {
        // As in browsers, one event without values says that there is no sensor
        if (motionUnavailableSent || motion::status() != motion::Status::Unavailable) return;
        motionUnavailableSent = true;
        motionInit = orientationInit = "{}";
    }
    evalCallback(std::format("_dispatchMotion({}, {})", motionInit, orientationInit));
}

void JsContext::Impl::registerEventBindings()
{
    auto& ctx = *jsContext;
    // Event listeners
    registerFunc(ctx, "_addEventListener", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto eventType = getArgStr(args, 0);
        auto callbackName = getArgStr(args, 1);
        if (!eventType.empty() && !callbackName.empty()) {
            eventListeners[eventType].push_back(callbackName);
            updateMotionSensors();
        }
        return c.undefined();
    });

    registerFunc(ctx, "_removeEventListener", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto eventType = getArgStr(args, 0);
        auto callbackName = getArgStr(args, 1);
        if (eventListeners.count(eventType)) {
            auto& listeners = eventListeners[eventType];
            listeners.erase(
                std::remove(listeners.begin(), listeners.end(), callbackName),
                listeners.end());
            updateMotionSensors();
        }
        return c.undefined();
    });

    registerFunc(ctx, "_motion_requestPermission", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
#ifdef __EMSCRIPTEN__
        mgfxRequestMotionPermission();
#endif
        return c.string(motionPermission());
    });
    registerFunc(ctx, "_screen_angle", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.number(screenAngle());
    });
    registerFunc(ctx, "_motion_permission", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.string(motionPermission());
    });
}

const char js_detail::eventsScript[] = R"JS(// Event listener storage and canvas object
const _eventListeners = new Map();
let _eventListenerId = 0;

// Dynamic Pixi targets dispatch a mousemove even when the mouse is still.
globalThis.MouseEvent = class MouseEvent {
    constructor(type, init = {}) {
        Object.assign(this, {button: 0, buttons: 0, clientX: 0, clientY: 0}, init);
        this.type = type;
        this.pageX = this.clientX;
        this.pageY = this.clientY;
    }
};

function _prepareEvent(type, event) {
    if ((type.startsWith('mouse') || type === 'click') && !(event instanceof MouseEvent))
        event = new MouseEvent(type, event);
    event.type = type;
    event.preventDefault = () => { event.defaultPrevented = true; };
    if (type.startsWith('mouse') || type.startsWith('pointer') || type === 'click' || type === 'wheel')
        Object.defineProperty(event, 'target', {
            value: globalThis.document?.querySelector?.('canvas') ?? canvas, configurable: true
        });
    if (type.startsWith('pointer')) {
        event.pointerId = 1;
        event.pointerType = 'mouse';
        event.pageX = event.clientX;
        event.pageY = event.clientY;
    }
    return event;
}

const canvas = {
    addEventListener: function(type, callback) {
        const id = _eventListenerId++;
        const fnName = `_eventCb_${type}_${id}`;
        _eventListeners.set(fnName, callback);
        globalThis[fnName] = (event) => {
            const cb = _eventListeners.get(fnName);
            if (cb) cb(_prepareEvent(type, event));
        };
        _addEventListener(type, fnName);
        return fnName;
    },
    dispatchEvent(event) {
        // Every listener must see the same MouseEvent and cancellation state.
        event = _prepareEvent(event.type, event);
        const prefix = '_eventCb_' + event.type + '_';
        // Snapshot the names, like native dispatch, in case a callback
        // adds or removes listeners while handling the event.
        for (const name of [..._eventListeners.keys()]) {
            if (name.startsWith(prefix)) _eventListeners.get(name)?.(event);
        }
        return !event.defaultPrevented;
    },
    removeEventListener: function(type, fnName) {
        if (typeof fnName === 'function') {
            for (const [key, callback] of _eventListeners) {
                if (callback === fnName && key.startsWith('_eventCb_' + type + '_'))
                    canvas.removeEventListener(type, key);
            }
            return;
        }
        _eventListeners.delete(fnName);
        delete globalThis[fnName];
        _removeEventListener(type, fnName);
    },
    dispatchEvent: function(event) {
        for (const key of [..._eventListeners.keys()])
            if (key.startsWith(`_eventCb_${event.type}_`)) globalThis[key]?.(event);
        return !event.defaultPrevented;
    },
    get width() { return _canvas_getWidth(); },
    get height() { return _canvas_getHeight(); }
};

)JS";

const char js_detail::motionScript[] = R"JS(// ---------------------------------------------------------------------------
// The device's motion sensors, as in the browser's Device Orientation API
//
//   window.addEventListener('devicemotion', e => e.accelerationIncludingGravity.x);
//   window.addEventListener('deviceorientation', e => e.beta);
//
// Without a sensor one event arrives whose values are null. To try a script
// there: window.dispatchEvent(new DeviceMotionEvent('devicemotion', {...})).
// ---------------------------------------------------------------------------
class DeviceMotionEvent {
    constructor(type, {acceleration, accelerationIncludingGravity, rotationRate, interval = 0} = {}) {
        this.type = type;
        this.acceleration = acceleration ? {x: null, y: null, z: null, ...acceleration} : null;
        this.accelerationIncludingGravity = accelerationIncludingGravity
            ? {x: null, y: null, z: null, ...accelerationIncludingGravity} : null;
        this.rotationRate = rotationRate ? {alpha: null, beta: null, gamma: null, ...rotationRate} : null;
        this.interval = interval;
    }
    static requestPermission() { return _requestMotionPermission(); }
}

class DeviceOrientationEvent {
    constructor(type, {alpha = null, beta = null, gamma = null, absolute = false} = {}) {
        this.type = type;
        Object.assign(this, {alpha, beta, gamma, absolute});
    }
    static requestPermission() { return _requestMotionPermission(); }
}

// Only Safari on iOS has a prompt. It appears at the next tap on the page.
async function _requestMotionPermission() {
    let result = _motion_requestPermission();
    while (result === 'prompt') {
        await new Promise(resolve => setTimeout(resolve, 50));
        result = _motion_permission();
    }
    return result;
}

function _dispatchMotion(motion, orientation) {
    canvas.dispatchEvent(new DeviceMotionEvent('devicemotion', motion));
    canvas.dispatchEvent(new DeviceOrientationEvent('deviceorientation', orientation));
}

Object.assign(window, {DeviceMotionEvent, DeviceOrientationEvent});

// The sensor's axes stay with the device when the picture turns
globalThis.screen ??= {};
if (!screen.orientation) screen.orientation = {get angle() { return _screen_angle(); }};
window.screen = screen;
for (const type of ['devicemotion', 'deviceorientation']) {
    let handler = null;
    Object.defineProperty(window, 'on' + type, {
        get: () => handler,
        set(value) {
            if (handler) canvas.removeEventListener(type, handler);
            handler = typeof value === 'function' ? value : null;
            if (handler) canvas.addEventListener(type, handler);
        }
    });
}
)JS";

// Helper function to convert keycode to JavaScript key name
static std::string keycodeToKeyString(int32_t keycode)
{
    // Handle special keys (SDL scancodes use high values)
    switch (keycode) {
        // The key string is interpolated into a single-quoted JS literal.
        case '\'': return "\\'";
        case '\\': return "\\\\";
        // Arrow keys
        case 0x4000004F: return "ArrowRight";
        case 0x40000050: return "ArrowLeft";
        case 0x40000051: return "ArrowDown";
        case 0x40000052: return "ArrowUp";
        // Control keys
        case 0x0D: case 0x4000009C: return "Enter";
        case 0x1B: return "Escape";
        case 0x08: return "Backspace";
        case 0x09: return "Tab";
        case 0x20: return " ";
        case 0x7F: return "Delete";
        // Modifier keys
        case 0x400000E0: return "Control";
        case 0x400000E1: return "Shift";
        case 0x400000E2: return "Alt";
        case 0x400000E3: case 0x400000E7: return "Meta";
        // Function keys F1-F12
        case 0x4000003A: return "F1";
        case 0x4000003B: return "F2";
        case 0x4000003C: return "F3";
        case 0x4000003D: return "F4";
        case 0x4000003E: return "F5";
        case 0x4000003F: return "F6";
        case 0x40000040: return "F7";
        case 0x40000041: return "F8";
        case 0x40000042: return "F9";
        case 0x40000043: return "F10";
        case 0x40000044: return "F11";
        case 0x40000045: return "F12";
        default:
            // For printable ASCII characters
            if (keycode >= 32 && keycode < 127) {
                return std::string(1, static_cast<char>(keycode));
            }
            // Return empty string for unknown keys to avoid UTF-8 errors
            return "";
    }
}

void JsContext::dispatchEvent(const Event& event)
{
    std::lock_guard<std::recursive_mutex> lock(impl_->jsMutex);

    // Skip keyboard events for unfocused main window
    // This ensures only the focused window receives keyboard input
    if (impl_->window && !impl_->window->hasFocus()) {
        if (event.type == Event::Type::KeyDown ||
            event.type == Event::Type::KeyUp ||
            event.type == Event::Type::TextInput) {
            return;
        }
    }

    // Convert event to JS and dispatch
    // Mouse coordinates are already in logical pixels from SDL, no scaling needed
    // since the host application handles HiDPI scaling at the canvas level
    std::string eventType;
    std::string eventInit;

    switch (event.type) {
        case Event::Type::MouseMotion:
            eventType = "mousemove";
            eventInit = std::format("{{ clientX: {}, clientY: {} }}",
                                    event.motion.x, event.motion.y);
            break;
        case Event::Type::MouseButtonDown:
            {
                // Convert SDL button (1=left, 2=middle, 3=right) to JS button (0=left, 1=middle, 2=right)
                int jsButton = event.button.button > 0 ? event.button.button - 1 : 0;
                eventType = "mousedown";
                eventInit = std::format("{{ clientX: {}, clientY: {}, button: {} }}",
                                        event.button.x, event.button.y, jsButton);
            }
            break;
        case Event::Type::MouseButtonUp:
            {
                // Convert SDL button (1=left, 2=middle, 3=right) to JS button (0=left, 1=middle, 2=right)
                int jsButton = event.button.button > 0 ? event.button.button - 1 : 0;
                eventType = "mouseup";
                eventInit = std::format("{{ clientX: {}, clientY: {}, button: {} }}",
                                        event.button.x, event.button.y, jsButton);
                // Also dispatch click event on button up
                if (impl_->eventListeners.count("click")) {
                    auto clickInit = std::format("{{ clientX: {}, clientY: {}, button: {} }}",
                                                 event.button.x, event.button.y, jsButton);
                    for (const auto& listener : impl_->eventListeners["click"]) {
                        try {
                            auto code = std::format("{}({})", listener, clickInit);
                            impl_->evalCallback(code);
                        } catch (const std::exception& e) {
                            impl_->reportError(e.what());
                        }
                    }
                }
            }
            break;
        case Event::Type::MouseWheel:
            eventType = "wheel";
            eventInit = std::format("{{ deltaX: {}, deltaY: {}, clientX: {}, clientY: {} }}",
                                    event.wheel.x, event.wheel.y, event.wheel.mouseX, event.wheel.mouseY);
            break;
        case Event::Type::KeyDown:
            eventType = "keydown";
            eventInit = std::format("{{ key: '{}', keyCode: {}, shiftKey: {}, ctrlKey: {}, altKey: {}, metaKey: {}, repeat: {} }}",
                                    keycodeToKeyString(event.key.keycode),
                                    event.key.keycode,
                                    !!(event.key.mod & KeyMod::Shift),
                                    !!(event.key.mod & KeyMod::Ctrl),
                                    !!(event.key.mod & KeyMod::Alt),
                                    !!(event.key.mod & KeyMod::Gui),
                                    event.key.repeat);
            break;
        case Event::Type::KeyUp:
            eventType = "keyup";
            eventInit = std::format("{{ key: '{}', keyCode: {}, shiftKey: {}, ctrlKey: {}, altKey: {}, metaKey: {} }}",
                                    keycodeToKeyString(event.key.keycode),
                                    event.key.keycode,
                                    !!(event.key.mod & KeyMod::Shift),
                                    !!(event.key.mod & KeyMod::Ctrl),
                                    !!(event.key.mod & KeyMod::Alt),
                                    !!(event.key.mod & KeyMod::Gui));
            break;
        case Event::Type::TextInput:
            if (event.text.text) {
                eventType = "textinput";
                // Escape single quotes in the text
                std::string escapedText;
                for (const char* p = event.text.text; *p; ++p) {
                    if (*p == '\'' || *p == '\\') escapedText += '\\';
                    escapedText += *p;
                }
                eventInit = std::format("{{ data: '{}' }}", escapedText);
            }
            break;
        case Event::Type::WindowFocusLost:
            eventType = "blur";
            eventInit = "{}";
            break;
        case Event::Type::WindowResized:
            eventType = "resize";
            eventInit = std::format("{{ width: {}, height: {} }}",
                                    event.window.data1, event.window.data2);
            break;
        // Game controllers. The event's .gamepad is read from the device only
        // if the listener uses it (see _gamepadEvent in the preamble).
        case Event::Type::GamepadAdded:
        case Event::Type::GamepadRemoved: {
            const bool added = event.type == Event::Type::GamepadAdded;
            eventType = added ? "gamepadconnected" : "gamepaddisconnected";
            if (!impl_->eventListeners.count(eventType)) return;
            eventInit = std::format("_gamepadEvent({}, {{ gamepadIndex: {} }}, {})",
                                    event.gdevice.gamepadID, gamepads::slot(event.gdevice.gamepadID),
                                    added ? "false" : "true");
            break;
        }
        case Event::Type::GamepadButtonDown:
        case Event::Type::GamepadButtonUp: {
            eventType = event.type == Event::Type::GamepadButtonDown ? "gamepadbuttondown" : "gamepadbuttonup";
            if (!impl_->eventListeners.count(eventType)) return;
            eventInit = std::format("_gamepadEvent({}, {{ gamepadIndex: {}, button: {}, name: '{}' }}, false)",
                                    event.gbutton.gamepadID, gamepads::slot(event.gbutton.gamepadID),
                                    gamepads::standardButtonIndex(event.gbutton.button),
                                    gamepads::buttonName(event.gbutton.button));
            break;
        }
        case Event::Type::GamepadAxisMotion: {
            eventType = "gamepadaxismove";
            if (!impl_->eventListeners.count(eventType)) return;
            // Standard axis index for sticks; triggers (standard buttons 6/7) have -1
            const int axis = static_cast<int>(event.gaxis.axis);
            const int standardAxis = axis < 4 ? axis : -1;
            float value = event.gaxis.value < 0 ? event.gaxis.value / 32768.0f : event.gaxis.value / 32767.0f;
            eventInit = std::format("_gamepadEvent({}, {{ gamepadIndex: {}, axis: {}, name: '{}', value: {} }}, false)",
                                    event.gaxis.gamepadID, gamepads::slot(event.gaxis.gamepadID),
                                    standardAxis, gamepads::axisName(event.gaxis.axis), value);
            break;
        }
        default:
            return;
    }

    // A pointer handler may remove itself (or another listener) during dispatch.
    auto dispatch = [&](const std::string& type) {
        auto it = impl_->eventListeners.find(type);
        if (it == impl_->eventListeners.end()) return;
        const auto listeners = it->second;
        for (const auto& listener : listeners) {
            if (std::find(it->second.begin(), it->second.end(), listener) == it->second.end()) continue;
            try {
                auto code = std::format("{}({})", listener, eventInit);
                impl_->evalCallback(code);
            } catch (const std::exception& e) {
                impl_->reportError(e.what());
            }
        }
    };
    if (eventType.starts_with("mouse")) dispatch("pointer" + eventType.substr(5));
    dispatch(eventType);
}

} // namespace mgfx

#endif // MGFX_HAS_JS
