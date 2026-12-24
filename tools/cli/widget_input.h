#pragma once

#include <mgfx/mgfx_widget_context.h>

namespace js_canvas {

// Event exposes SDL3 keycodes, but the XCFramework does not ship SDL headers.
// Non-printable navigation keys use the SDL scancode mask plus a USB HID usage.
inline constexpr mgfx::WidgetKey sdlToWidgetKey(int32_t keycode) {
    constexpr int32_t scancodeMask = 1 << 30;
    switch (keycode) {
        case '\t': return mgfx::WidgetKey::Tab;
        case '\r': return mgfx::WidgetKey::Enter;
        case ' ': return mgfx::WidgetKey::Space;
        case 0x1b: return mgfx::WidgetKey::Escape;
        case scancodeMask | 82: return mgfx::WidgetKey::Up;
        case scancodeMask | 81: return mgfx::WidgetKey::Down;
        case scancodeMask | 80: return mgfx::WidgetKey::Left;
        case scancodeMask | 79: return mgfx::WidgetKey::Right;
        case scancodeMask | 74: return mgfx::WidgetKey::Home;
        case scancodeMask | 77: return mgfx::WidgetKey::End;
        case scancodeMask | 75: return mgfx::WidgetKey::PageUp;
        case scancodeMask | 78: return mgfx::WidgetKey::PageDown;
        default: return mgfx::WidgetKey::Unknown;
    }
}

// Native, browser and replayed events follow the same path before JS listeners run.
// Mouse events have no modifier field, so keep the last keyboard mask per window.
class WidgetInput {
public:
    // Without a widget context, this only follows the modifiers.
    void dispatch(mgfx::WidgetContext* widgets, const mgfx::Event& event) {
        using Type = mgfx::Event::Type;
        if (event.type == Type::KeyDown || event.type == Type::KeyUp)
            mods = mgfx::Modifiers::fromSDL(static_cast<uint16_t>(event.key.mod));
        else if (event.type == Type::WindowFocusLost)
            mods = {};
        if (!widgets) return;

        switch (event.type) {
            case Type::MouseMotion:
                widgets->dispatchMouseMove(event.motion.x, event.motion.y, mods);
                break;
            case Type::MouseButtonDown:
            case Type::MouseButtonUp: {
                const auto& b = event.button;
                if (b.button == 0 || b.button > 5) break;
                auto button = static_cast<mgfx::MouseButton>(1u << (b.button - 1));
                if (event.type == Type::MouseButtonDown)
                    widgets->dispatchMouseDown(b.x, b.y, button, mods);
                else
                    widgets->dispatchMouseUp(b.x, b.y, button, mods);
                break;
            }
            case Type::MouseWheel:
                widgets->dispatchMouseWheel(event.wheel.mouseX, event.wheel.mouseY,
                                            event.wheel.x, event.wheel.y, mods);
                break;
            case Type::KeyDown:
                widgets->dispatchKeyDown(sdlToWidgetKey(event.key.keycode), mods);
                break;
            case Type::KeyUp:
                widgets->dispatchKeyUp(sdlToWidgetKey(event.key.keycode), mods);
                break;
            default:
                break;
        }
    }

private:
    mgfx::Modifiers mods;
};

} // namespace js_canvas
