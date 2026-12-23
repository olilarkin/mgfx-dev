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

// Native and replayed events follow the same path before JS listeners run.
inline void dispatchWidgetEvent(mgfx::WidgetContext& widgets, const mgfx::Event& event) {
    using Type = mgfx::Event::Type;
    switch (event.type) {
        case Type::MouseMotion:
            widgets.dispatchMouseMove(event.motion.x, event.motion.y, {});
            break;
        case Type::MouseButtonDown:
        case Type::MouseButtonUp: {
            const auto& b = event.button;
            if (b.button == 0 || b.button > 5) break;
            auto button = static_cast<mgfx::MouseButton>(1u << (b.button - 1));
            if (event.type == Type::MouseButtonDown)
                widgets.dispatchMouseDown(b.x, b.y, button, {});
            else
                widgets.dispatchMouseUp(b.x, b.y, button, {});
            break;
        }
        case Type::MouseWheel:
            widgets.dispatchMouseWheel(event.wheel.mouseX, event.wheel.mouseY,
                                       event.wheel.x, event.wheel.y, {});
            break;
        case Type::KeyDown:
        case Type::KeyUp: {
            const auto key = sdlToWidgetKey(event.key.keycode);
            const auto mod = event.key.mod;
            mgfx::Modifiers mods;
            mods.shift = !!(mod & mgfx::KeyMod::Shift);
            mods.ctrl = !!(mod & mgfx::KeyMod::Ctrl);
            mods.alt = !!(mod & mgfx::KeyMod::Alt);
            mods.gui = !!(mod & mgfx::KeyMod::Gui);
            if (event.type == Type::KeyDown)
                widgets.dispatchKeyDown(key, mods);
            else
                widgets.dispatchKeyUp(key, mods);
            break;
        }
        default:
            break;
    }
}

} // namespace js_canvas
