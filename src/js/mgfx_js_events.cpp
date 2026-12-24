#include "mgfx_js_internal.h"

#ifdef MGFX_HAS_JS

#include "mgfx_events.h"
#include "mgfx_gamepad.h"
#include <SDL3/SDL.h>

namespace mgfx {
using namespace js_detail;

void JsContext::Impl::registerEventBindings()
{
    auto& ctx = *jsContext;
    // Event listeners
    registerFunc(ctx, "_addEventListener", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto eventType = getArgStr(args, 0);
        auto callbackName = getArgStr(args, 1);
        if (!eventType.empty() && !callbackName.empty()) {
            eventListeners[eventType].push_back(callbackName);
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
        }
        return c.undefined();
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
    get width() { return _canvas_getWidth(); },
    get height() { return _canvas_getHeight(); }
};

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
