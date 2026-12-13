#pragma once

#include "mgfx_types.h"
#include <SDL3/SDL_mouse.h>

namespace mgfx::detail {

// ─────────────────────────────────────────────────────────────────────────────
// Cursor Management (static cache for SDL cursors)
// ─────────────────────────────────────────────────────────────────────────────

inline SDL_Cursor* getSDLCursor(CursorType type)
{
    // Static cache of SDL cursors (application-global)
    static SDL_Cursor* cursors[static_cast<int>(CursorType::Hidden) + 1] = {};
    static SDL_Cursor* blankCursor = nullptr;

    int idx = static_cast<int>(type);

    // Handle hidden cursor specially
    if (type == CursorType::Hidden) {
        if (!blankCursor) {
            // Create a 1x1 transparent cursor
            uint8_t data[1] = {0};
            uint8_t mask[1] = {0};
            blankCursor = SDL_CreateCursor(data, mask, 8, 1, 0, 0);
        }
        return blankCursor;
    }

    // Return cached cursor if available
    if (cursors[idx]) {
        return cursors[idx];
    }

    // Map CursorType to SDL system cursor
    SDL_SystemCursor sdlCursor;
    switch (type) {
        case CursorType::Arrow:      sdlCursor = SDL_SYSTEM_CURSOR_DEFAULT; break;
        case CursorType::IBeam:      sdlCursor = SDL_SYSTEM_CURSOR_TEXT; break;
        case CursorType::Hand:       sdlCursor = SDL_SYSTEM_CURSOR_POINTER; break;
        case CursorType::Crosshair:  sdlCursor = SDL_SYSTEM_CURSOR_CROSSHAIR; break;
        case CursorType::ResizeH:    sdlCursor = SDL_SYSTEM_CURSOR_EW_RESIZE; break;
        case CursorType::ResizeV:    sdlCursor = SDL_SYSTEM_CURSOR_NS_RESIZE; break;
        case CursorType::ResizeNESW: sdlCursor = SDL_SYSTEM_CURSOR_NESW_RESIZE; break;
        case CursorType::ResizeNWSE: sdlCursor = SDL_SYSTEM_CURSOR_NWSE_RESIZE; break;
        case CursorType::Move:       sdlCursor = SDL_SYSTEM_CURSOR_MOVE; break;
        case CursorType::NotAllowed: sdlCursor = SDL_SYSTEM_CURSOR_NOT_ALLOWED; break;
        default:                     sdlCursor = SDL_SYSTEM_CURSOR_DEFAULT; break;
    }

    cursors[idx] = SDL_CreateSystemCursor(sdlCursor);
    return cursors[idx];
}

} // namespace mgfx::detail
