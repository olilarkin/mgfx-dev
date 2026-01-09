#include "mgfx_dialogs.h"

#include <SDL3/SDL.h>
#include <atomic>
#include <mutex>
#include <condition_variable>

namespace mgfx::dialogs {

//------------------------------------------------------------------------------
// Clipboard Operations (SDL3)
//------------------------------------------------------------------------------

std::optional<std::string> getClipboardText() {
    if (!SDL_HasClipboardText()) {
        return std::nullopt;
    }

    char* text = SDL_GetClipboardText();
    if (!text || text[0] == '\0') {
        SDL_free(text);
        return std::nullopt;
    }

    std::string result(text);
    SDL_free(text);
    return result;
}

bool setClipboardText(std::string_view text) {
    // SDL_SetClipboardText expects null-terminated string
    std::string str(text);
    return SDL_SetClipboardText(str.c_str());
}

//------------------------------------------------------------------------------
// URL Operations (SDL3)
//------------------------------------------------------------------------------

bool openURL(std::string_view url) {
    std::string str(url);
    return SDL_OpenURL(str.c_str());
}

//------------------------------------------------------------------------------
// File Dialog Helpers
//------------------------------------------------------------------------------

// Helper to parse semicolon-separated extensions into SDL filter array
static std::vector<SDL_DialogFileFilter> parseExtensions(std::string_view extensions) {
    std::vector<SDL_DialogFileFilter> filters;

    if (extensions.empty()) {
        return filters;
    }

    // Create a "Supported Files" filter with all extensions
    // SDL expects pattern like "*.wav;*.mp3;*.aif"
    std::string pattern;
    std::string ext(extensions);
    size_t start = 0;
    size_t pos;

    while ((pos = ext.find(';', start)) != std::string::npos) {
        if (!pattern.empty()) pattern += ";";
        pattern += "*.";
        pattern += ext.substr(start, pos - start);
        start = pos + 1;
    }

    if (start < ext.size()) {
        if (!pattern.empty()) pattern += ";";
        pattern += "*.";
        pattern += ext.substr(start);
    }

    // SDL_DialogFileFilter needs persistent strings, so we use static storage
    // This is safe because dialogs are modal and single-threaded
    static std::string filterName;
    static std::string filterPattern;
    filterName = "Supported Files";
    filterPattern = pattern;

    filters.push_back({filterName.c_str(), filterPattern.c_str()});

    return filters;
}

//------------------------------------------------------------------------------
// Synchronous Dialog Support
//
// SDL3 dialogs are async-only. We provide sync wrappers using condition variables.
//------------------------------------------------------------------------------

struct FileDialogState {
    std::mutex mutex;
    std::condition_variable cv;
    std::vector<std::filesystem::path> results;
    bool completed = false;
};

static void SDLCALL fileDialogCallback(void* userdata, const char* const* filelist, int filter) {
    (void)filter;
    auto* state = static_cast<FileDialogState*>(userdata);

    std::lock_guard<std::mutex> lock(state->mutex);

    if (filelist) {
        for (int i = 0; filelist[i] != nullptr; ++i) {
            state->results.emplace_back(filelist[i]);
        }
    }

    state->completed = true;
    state->cv.notify_one();
}

//------------------------------------------------------------------------------
// Single File Dialog (SDL3)
//------------------------------------------------------------------------------

std::optional<std::filesystem::path> promptForFileSDL3(
    SDL_Window* window,
    FileDialogMode mode,
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    auto filters = parseExtensions(extensions);
    const SDL_DialogFileFilter* filterPtr = filters.empty() ? nullptr : filters.data();
    int filterCount = static_cast<int>(filters.size());

    std::string defaultLocation;
    if (!defaultPath.empty()) {
        if (std::filesystem::is_directory(defaultPath)) {
            defaultLocation = defaultPath.string();
        } else {
            defaultLocation = defaultPath.parent_path().string();
        }
    }
    const char* defaultLocationPtr = defaultLocation.empty() ? nullptr : defaultLocation.c_str();

    if (callback) {
        // Async mode - use user's callback
        struct AsyncState {
            FileDialogCallback userCallback;
        };
        auto* asyncState = new AsyncState{callback};

        auto asyncCallback = [](void* userdata, const char* const* filelist, int filter) {
            (void)filter;
            auto* state = static_cast<AsyncState*>(userdata);
            std::filesystem::path result;
            if (filelist && filelist[0]) {
                result = filelist[0];
            }
            state->userCallback(result);
            delete state;
        };

        if (mode == FileDialogMode::Save) {
            SDL_ShowSaveFileDialog(asyncCallback, asyncState, window, filterPtr, filterCount, defaultLocationPtr);
        } else {
            SDL_ShowOpenFileDialog(asyncCallback, asyncState, window, filterPtr, filterCount, defaultLocationPtr, false);
        }
        return std::nullopt;
    }

    // Sync mode - block until dialog completes
    FileDialogState state;

    if (mode == FileDialogMode::Save) {
        SDL_ShowSaveFileDialog(fileDialogCallback, &state, window, filterPtr, filterCount, defaultLocationPtr);
    } else {
        SDL_ShowOpenFileDialog(fileDialogCallback, &state, window, filterPtr, filterCount, defaultLocationPtr, false);
    }

    // Pump events while waiting for dialog
    std::unique_lock<std::mutex> lock(state.mutex);
    while (!state.completed) {
        lock.unlock();
        SDL_PumpEvents();
        SDL_Delay(10);
        lock.lock();
    }

    if (!state.results.empty()) {
        return state.results[0];
    }
    return std::nullopt;
}

//------------------------------------------------------------------------------
// Multiple Files Dialog (SDL3)
//------------------------------------------------------------------------------

std::vector<std::filesystem::path> promptForFilesSDL3(
    SDL_Window* window,
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    MultiFileDialogCallback callback)
{
    auto filters = parseExtensions(extensions);
    const SDL_DialogFileFilter* filterPtr = filters.empty() ? nullptr : filters.data();
    int filterCount = static_cast<int>(filters.size());

    std::string defaultLocation;
    if (!defaultPath.empty()) {
        defaultLocation = defaultPath.string();
    }
    const char* defaultLocationPtr = defaultLocation.empty() ? nullptr : defaultLocation.c_str();

    if (callback) {
        // Async mode
        struct AsyncState {
            MultiFileDialogCallback userCallback;
        };
        auto* asyncState = new AsyncState{callback};

        auto asyncCallback = [](void* userdata, const char* const* filelist, int filter) {
            (void)filter;
            auto* state = static_cast<AsyncState*>(userdata);
            std::vector<std::filesystem::path> results;
            if (filelist) {
                for (int i = 0; filelist[i] != nullptr; ++i) {
                    results.emplace_back(filelist[i]);
                }
            }
            state->userCallback(results);
            delete state;
        };

        SDL_ShowOpenFileDialog(asyncCallback, asyncState, window, filterPtr, filterCount, defaultLocationPtr, true);
        return {};
    }

    // Sync mode
    FileDialogState state;
    SDL_ShowOpenFileDialog(fileDialogCallback, &state, window, filterPtr, filterCount, defaultLocationPtr, true);

    std::unique_lock<std::mutex> lock(state.mutex);
    while (!state.completed) {
        lock.unlock();
        SDL_PumpEvents();
        SDL_Delay(10);
        lock.lock();
    }

    return state.results;
}

//------------------------------------------------------------------------------
// Directory Dialog (SDL3)
//------------------------------------------------------------------------------

std::optional<std::filesystem::path> promptForDirectorySDL3(
    SDL_Window* window,
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    std::string defaultLocation;
    if (!defaultPath.empty()) {
        defaultLocation = defaultPath.string();
    }
    const char* defaultLocationPtr = defaultLocation.empty() ? nullptr : defaultLocation.c_str();

    if (callback) {
        // Async mode
        struct AsyncState {
            FileDialogCallback userCallback;
        };
        auto* asyncState = new AsyncState{callback};

        auto asyncCallback = [](void* userdata, const char* const* filelist, int filter) {
            (void)filter;
            auto* state = static_cast<AsyncState*>(userdata);
            std::filesystem::path result;
            if (filelist && filelist[0]) {
                result = filelist[0];
            }
            state->userCallback(result);
            delete state;
        };

        SDL_ShowOpenFolderDialog(asyncCallback, asyncState, window, defaultLocationPtr, false);
        return std::nullopt;
    }

    // Sync mode
    FileDialogState state;
    SDL_ShowOpenFolderDialog(fileDialogCallback, &state, window, defaultLocationPtr, false);

    std::unique_lock<std::mutex> lock(state.mutex);
    while (!state.completed) {
        lock.unlock();
        SDL_PumpEvents();
        SDL_Delay(10);
        lock.lock();
    }

    if (!state.results.empty()) {
        return state.results[0];
    }
    return std::nullopt;
}

//------------------------------------------------------------------------------
// Message Box (SDL3)
//------------------------------------------------------------------------------

MessageBoxResult showMessageBoxSDL3(
    SDL_Window* window,
    std::string_view message,
    std::string_view title,
    MessageBoxType type,
    MessageBoxCallback callback)
{
    std::string msgStr(message);
    std::string titleStr(title);

    // Build button array based on type
    std::vector<SDL_MessageBoxButtonData> buttons;

    switch (type) {
        case MessageBoxType::OK:
            buttons.push_back({SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "OK"});
            break;
        case MessageBoxType::OKCancel:
            buttons.push_back({SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "OK"});
            buttons.push_back({SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 2, "Cancel"});
            break;
        case MessageBoxType::YesNo:
            buttons.push_back({SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 6, "Yes"});
            buttons.push_back({SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 7, "No"});
            break;
        case MessageBoxType::YesNoCancel:
            buttons.push_back({SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 6, "Yes"});
            buttons.push_back({0, 7, "No"});
            buttons.push_back({SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 2, "Cancel"});
            break;
        case MessageBoxType::RetryCancel:
            buttons.push_back({SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 4, "Retry"});
            buttons.push_back({SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 2, "Cancel"});
            break;
    }

    SDL_MessageBoxData data{};
    data.flags = SDL_MESSAGEBOX_INFORMATION;
    data.window = window;
    data.title = titleStr.c_str();
    data.message = msgStr.c_str();
    data.numbuttons = static_cast<int>(buttons.size());
    data.buttons = buttons.data();

    int buttonId = 0;
    bool success = SDL_ShowMessageBox(&data, &buttonId);

    MessageBoxResult result = MessageBoxResult::Cancel;
    if (success) {
        result = static_cast<MessageBoxResult>(buttonId);
    }

    if (callback) {
        callback(result);
    }

    return result;
}

} // namespace mgfx::dialogs
