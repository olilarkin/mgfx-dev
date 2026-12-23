#pragma once

#include <mgfx/mgfx_widget_context.h>
#include <SDL3/SDL_keycode.h>

namespace js_canvas {

inline mgfx::WidgetKey sdlToWidgetKey(int32_t keycode) {
    switch (keycode) {
        case SDLK_TAB: return mgfx::WidgetKey::Tab;
        case SDLK_RETURN: return mgfx::WidgetKey::Enter;
        case SDLK_SPACE: return mgfx::WidgetKey::Space;
        case SDLK_ESCAPE: return mgfx::WidgetKey::Escape;
        case SDLK_UP: return mgfx::WidgetKey::Up;
        case SDLK_DOWN: return mgfx::WidgetKey::Down;
        case SDLK_LEFT: return mgfx::WidgetKey::Left;
        case SDLK_RIGHT: return mgfx::WidgetKey::Right;
        case SDLK_HOME: return mgfx::WidgetKey::Home;
        case SDLK_END: return mgfx::WidgetKey::End;
        case SDLK_PAGEUP: return mgfx::WidgetKey::PageUp;
        case SDLK_PAGEDOWN: return mgfx::WidgetKey::PageDown;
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
