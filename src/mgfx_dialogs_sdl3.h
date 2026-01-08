#pragma once

#include "mgfx_dialogs_types.h"
#include <SDL3/SDL.h>
#include <filesystem>
#include <optional>
#include <vector>

namespace mgfx::dialogs {

// SDL3-based implementations for cross-platform dialogs
// These are called by platform-specific DialogContext implementations

std::optional<std::filesystem::path> promptForFileSDL3(
    SDL_Window* window,
    FileDialogMode mode,
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback);

std::vector<std::filesystem::path> promptForFilesSDL3(
    SDL_Window* window,
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    MultiFileDialogCallback callback);

std::optional<std::filesystem::path> promptForDirectorySDL3(
    SDL_Window* window,
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback);

MessageBoxResult showMessageBoxSDL3(
    SDL_Window* window,
    std::string_view message,
    std::string_view title,
    MessageBoxType type,
    MessageBoxCallback callback);

} // namespace mgfx::dialogs
