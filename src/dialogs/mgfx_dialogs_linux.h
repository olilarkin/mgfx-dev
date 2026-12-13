/**
 * @file mgfx_dialogs_linux.h
 * @brief Linux dialog helpers shared by the dialog and popup menu code
 * @internal This is an internal header, not part of the public API
 */

#pragma once

#include "mgfx_dialogs_types.h"

#include <string>
#include <vector>

struct SDL_Window;

namespace mgfx::dialogs::detail {

/// The window dialogs belong to: the DialogContext's window (an SDL_Window*
/// on Linux), else the window with the keyboard or mouse focus. May be null.
SDL_Window* dialogParent(void* nativeWindow);

struct MessageBoxButton {
    std::string label;
};

/// A message box drawn by MGFX, modal to the parent: returns the index of the
/// chosen button (the first one is the default), or escapeIndex if dismissed
int runMessageBox(SDL_Window* parent, const std::string& title, const std::string& message,
                  const std::vector<MessageBoxButton>& buttons, int escapeIndex);

/// Shows a popup menu over a parent window and runs it until the user picks
/// an item or dismisses it. The anchor is in the parent's logical coordinates;
/// the menu opens below it (or above, if !preferBelow) at its left edge.
MenuSelection runPopupMenu(SDL_Window* parent, PopupMenu& menu, const Rect& anchor, bool preferBelow);

} // namespace mgfx::dialogs::detail
