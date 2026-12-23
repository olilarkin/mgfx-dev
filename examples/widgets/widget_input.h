#pragma once

#include <mgfx/mgfx_widget_context.h>
#include <SDL3/SDL_keycode.h>

// Helper to convert SDL keycodes to WidgetKey
namespace widget_demo {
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

// Mouse events have no modifier field. Keep the last keyboard mask per window.
inline void dispatchInput(mgfx::WidgetContext& context, const mgfx::Event& event,
                          mgfx::Modifiers& mods) {
    using Type = mgfx::Event::Type;
    switch (event.type) {
        case Type::KeyDown:
        case Type::KeyUp: {
            mods = mgfx::Modifiers::fromSDL(static_cast<uint16_t>(event.key.mod));
            auto key = sdlToWidgetKey(event.key.keycode);
            if (event.type == Type::KeyDown) context.dispatchKeyDown(key, mods);
            else context.dispatchKeyUp(key, mods);
            break;
        }
        case Type::WindowFocusLost:
            mods = {};
            break;
        case Type::MouseMotion:
            context.dispatchMouseMove(event.motion.x, event.motion.y, mods);
            break;
        case Type::MouseButtonDown:
        case Type::MouseButtonUp: {
            const auto& b = event.button;
            if (b.button == 0 || b.button > 32) break;
            auto button = static_cast<mgfx::MouseButton>(1u << (b.button - 1));
            if (event.type == Type::MouseButtonDown) context.dispatchMouseDown(b.x, b.y, button, mods);
            else context.dispatchMouseUp(b.x, b.y, button, mods);
            break;
        }
        case Type::MouseWheel:
            context.dispatchMouseWheel(event.wheel.mouseX, event.wheel.mouseY,
                                       event.wheel.x, event.wheel.y, mods);
            break;
        default:
            break;
    }
}
} // namespace widget_demo
