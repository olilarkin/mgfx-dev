// mgfx_accessibility_linux.cpp
// Linux platform adapter for AccessKit accessibility (AT-SPI via D-Bus)

#include "mgfx_accessibility.h"

#ifdef MGFX_HAS_ACCESSIBILITY
#if defined(__linux__) && !defined(__ANDROID__)

#include "mgfx_window.h"

#include <SDL3/SDL.h>

#include <accesskit.h>

namespace mgfx {

// Callback type for action handling
using PlatformActionCallback = void(*)(void* userData, accesskit_node_id target,
                                        accesskit_action action, const accesskit_action_data* data);

// === Linux/Unix Platform Adapter ===

class LinuxAccessibilityAdapter {
public:
    LinuxAccessibilityAdapter(Window* window, PlatformActionCallback callback, void* callbackData);
    ~LinuxAccessibilityAdapter();

    void updateTree(accesskit_tree_update* update);
    void setWindowFocused(bool focused);

private:
    static void handleActionRequest(accesskit_action_request* request, void* userdata);
    static void handleDeactivation(void* userdata);

    Window* window_;
    PlatformActionCallback actionCallback_;
    void* callbackData_;
    accesskit_unix_adapter* adapter_ = nullptr;
};

LinuxAccessibilityAdapter::LinuxAccessibilityAdapter(Window* window, PlatformActionCallback callback, void* callbackData)
    : window_(window), actionCallback_(callback), callbackData_(callbackData) {

    // Create initial tree with root window node
    accesskit_node* rootNode = accesskit_node_new(ACCESSKIT_ROLE_WINDOW);

    // Get window title from SDL
    const char* title = SDL_GetWindowTitle(window->sdlWindow());
    if (title) {
        accesskit_node_set_label(rootNode, title);
    }

    // Create tree update
    accesskit_tree_update* initialTree = accesskit_tree_update_with_capacity_and_focus(1, 0);
    accesskit_tree_update_push_node(initialTree, 0, rootNode);
    accesskit_tree_update_set_tree(initialTree, accesskit_tree_new(0));

    // Create Unix adapter
    adapter_ = accesskit_unix_adapter_new(
        initialTree,
        false,  // is_window_focused initially
        handleActionRequest,
        this,
        handleDeactivation,
        this
    );
}

LinuxAccessibilityAdapter::~LinuxAccessibilityAdapter() {
    if (adapter_) {
        accesskit_unix_adapter_free(adapter_);
    }
}

void LinuxAccessibilityAdapter::updateTree(accesskit_tree_update* update) {
    if (!adapter_ || !update) return;
    accesskit_unix_adapter_update(adapter_, update);
}

void LinuxAccessibilityAdapter::setWindowFocused(bool focused) {
    if (!adapter_) return;
    accesskit_unix_adapter_set_window_focus(adapter_, focused);
}

void LinuxAccessibilityAdapter::handleActionRequest(accesskit_action_request* request, void* userdata) {
    auto* self = static_cast<LinuxAccessibilityAdapter*>(userdata);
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

void LinuxAccessibilityAdapter::handleDeactivation(void* userdata) {
    (void)userdata;
}

// === Platform adapter interface ===

void* createPlatformAdapter(Window* window, PlatformActionCallback callback, void* callbackData) {
    return new LinuxAccessibilityAdapter(window, callback, callbackData);
}

void destroyPlatformAdapter(void* adapter) {
    delete static_cast<LinuxAccessibilityAdapter*>(adapter);
}

void updatePlatformAdapter(void* adapter, accesskit_tree_update* update, bool isInitialTree) {
    (void)isInitialTree;  // Linux doesn't need to distinguish (no pending tree mechanism)
    if (adapter && update) {
        static_cast<LinuxAccessibilityAdapter*>(adapter)->updateTree(update);
    }
}

} // namespace mgfx

#endif // __linux__ && !__ANDROID__
#endif // MGFX_HAS_ACCESSIBILITY
