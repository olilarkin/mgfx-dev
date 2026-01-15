// mgfx_accessibility_win.cpp
// Windows platform adapter for AccessKit accessibility (UI Automation)

#include "mgfx_accessibility.h"

#ifdef MGFX_HAS_ACCESSIBILITY
#ifdef _WIN32

#include "mgfx_window.h"

#include <windows.h>
#include <commctrl.h>
#include <SDL3/SDL.h>

#include <accesskit.h>

#pragma comment(lib, "comctl32.lib")

namespace mgfx {

// Callback type for action handling
using PlatformActionCallback = void(*)(void* userData, accesskit_node_id target,
                                        accesskit_action action, const accesskit_action_data* data);

// === Windows Platform Adapter ===

class WindowsAccessibilityAdapter {
public:
    WindowsAccessibilityAdapter(Window* window, PlatformActionCallback callback, void* callbackData);
    ~WindowsAccessibilityAdapter();

    void updateTree(accesskit_tree_update* update);
    void setWindowFocused(bool focused);

    static LRESULT CALLBACK subclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                          UINT_PTR subclassId, DWORD_PTR refData);

private:
    static void handleActionRequest(accesskit_action_request* request, void* userdata);

    Window* window_;
    PlatformActionCallback actionCallback_;
    void* callbackData_;
    accesskit_windows_adapter* adapter_ = nullptr;
    HWND hwnd_ = nullptr;
};

WindowsAccessibilityAdapter::WindowsAccessibilityAdapter(Window* window, PlatformActionCallback callback, void* callbackData)
    : window_(window), actionCallback_(callback), callbackData_(callbackData) {

    // Get HWND from SDL window
    SDL_PropertiesID props = SDL_GetWindowProperties(window->sdlWindow());
    hwnd_ = (HWND)SDL_GetPointerProperty(
        props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);

    if (hwnd_) {
        // Create initial tree with root window node
        accesskit_node* rootNode = accesskit_node_new(ACCESSKIT_ROLE_WINDOW);

        // Get window title
        char title[256];
        if (GetWindowTextA(hwnd_, title, sizeof(title)) > 0) {
            accesskit_node_set_label(rootNode, title);
        }

        // Create tree update
        accesskit_tree_update* initialTree = accesskit_tree_update_with_capacity_and_focus(1, 0);
        accesskit_tree_update_push_node(initialTree, 0, rootNode);
        accesskit_tree_update_set_tree(initialTree, accesskit_tree_new(0));

        // Determine if window has focus
        bool isFocused = (GetForegroundWindow() == hwnd_);

        // Create Windows adapter
        adapter_ = accesskit_windows_adapter_new(
            hwnd_,
            initialTree,
            isFocused,
            handleActionRequest,
            this
        );

        // Subclass the window to intercept accessibility messages
        if (adapter_) {
            SetWindowSubclass(hwnd_, subclassProc, 0, (DWORD_PTR)this);
        }
    }
}

WindowsAccessibilityAdapter::~WindowsAccessibilityAdapter() {
    if (hwnd_) {
        RemoveWindowSubclass(hwnd_, subclassProc, 0);
    }
    if (adapter_) {
        accesskit_windows_adapter_free(adapter_);
    }
}

void WindowsAccessibilityAdapter::updateTree(accesskit_tree_update* update) {
    if (!adapter_ || !update) return;

    accesskit_windows_queued_events* events = accesskit_windows_adapter_update(adapter_, update);
    if (events) {
        accesskit_windows_queued_events_raise(events);
    }
}

void WindowsAccessibilityAdapter::setWindowFocused(bool focused) {
    if (!adapter_) return;

    accesskit_windows_queued_events* events =
        accesskit_windows_adapter_update_window_focus_state(adapter_, focused);

    if (events) {
        accesskit_windows_queued_events_raise(events);
    }
}

LRESULT CALLBACK WindowsAccessibilityAdapter::subclassProc(
    HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
    UINT_PTR subclassId, DWORD_PTR refData) {

    auto* self = reinterpret_cast<WindowsAccessibilityAdapter*>(refData);

    if (self && self->adapter_) {
        // Let AccessKit handle WM_GETOBJECT messages
        accesskit_opt_lresult result = accesskit_windows_adapter_handle_wm_getobject(
            self->adapter_, wParam, lParam);

        if (result.has_value) {
            return result.value;
        }
    }

    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

void WindowsAccessibilityAdapter::handleActionRequest(accesskit_action_request* request, void* userdata) {
    auto* self = static_cast<WindowsAccessibilityAdapter*>(userdata);
    if (!self || !request) return;

    // Extract fields from the request struct
    accesskit_node_id targetId = request->target;
    accesskit_action action = request->action;
    const accesskit_action_data* data = request->data.has_value ? &request->data.value : nullptr;

    // Forward to the callback
    if (self->actionCallback_) {
        self->actionCallback_(self->callbackData_, targetId, action, data);
    }

    accesskit_action_request_free(request);
}

// === Platform adapter interface ===

void* createPlatformAdapter(Window* window, PlatformActionCallback callback, void* callbackData) {
    return new WindowsAccessibilityAdapter(window, callback, callbackData);
}

void destroyPlatformAdapter(void* adapter) {
    delete static_cast<WindowsAccessibilityAdapter*>(adapter);
}

void updatePlatformAdapter(void* adapter, accesskit_tree_update* update, bool isInitialTree) {
    (void)isInitialTree;  // Windows doesn't need to distinguish (no pending tree mechanism)
    if (adapter && update) {
        static_cast<WindowsAccessibilityAdapter*>(adapter)->updateTree(update);
    }
}

} // namespace mgfx

#endif // _WIN32
#endif // MGFX_HAS_ACCESSIBILITY
