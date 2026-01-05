// mgfx_accessibility_linux.cpp
// Linux platform adapter for AccessKit accessibility (AT-SPI via D-Bus)

#include "mgfx_accessibility.h"

#ifdef MGFX_HAS_ACCESSIBILITY
#if defined(__linux__) && !defined(__ANDROID__)

#include "mgfx_window.h"

#include <SDL3/SDL.h>

#include <accesskit.h>

namespace mgfx {

// Forward declaration of Impl
struct AccessibilityContext::Impl;

// === Linux/Unix Platform Adapter ===

class LinuxAccessibilityAdapter {
public:
    LinuxAccessibilityAdapter(Window* window, AccessibilityContext::Impl* context);
    ~LinuxAccessibilityAdapter();

    void updateTree(accesskit_tree_update* update);
    void setWindowFocused(bool focused);
    void announce(const char* message, bool assertive);

    // Process pending AT-SPI events (call from main loop)
    void processEvents();

private:
    static void handleActionRequest(accesskit_action_request* request, void* userdata);
    static void handleDeactivation(void* userdata);

    Window* window_;
    AccessibilityContext::Impl* context_;
    accesskit_unix_adapter* adapter_ = nullptr;
};

LinuxAccessibilityAdapter::LinuxAccessibilityAdapter(Window* window, AccessibilityContext::Impl* context)
    : window_(window), context_(context) {

    // Create initial tree with root window node
    accesskit_node_builder* rootBuilder = accesskit_node_builder_new(ACCESSKIT_ROLE_WINDOW);

    // Get window title from SDL
    const char* title = SDL_GetWindowTitle(window->sdlWindow());
    if (title) {
        accesskit_node_builder_set_name(rootBuilder, title);
    }

    accesskit_node* rootNode = accesskit_node_builder_build(rootBuilder);

    // Create tree update
    accesskit_tree_update* initialTree = accesskit_tree_update_with_capacity_and_focus(1, 0);
    accesskit_tree_update_push_node(initialTree, 0, rootNode);
    accesskit_tree_update_set_tree(initialTree, accesskit_tree_new(0));

    // Create Unix adapter
    // Note: The Unix adapter connects to AT-SPI via D-Bus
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

void LinuxAccessibilityAdapter::announce(const char* message, bool assertive) {
    // AT-SPI supports announcements through the Document interface
    // This is a simplified implementation
    if (!message) return;

    // Create a temporary live region node to announce the message
    // This is a workaround; proper implementation would use AT-SPI's
    // Announcement signal if available

    (void)assertive;  // Would set live region to assertive vs polite
}

void LinuxAccessibilityAdapter::processEvents() {
    // The Unix adapter handles events internally via the D-Bus connection
    // No explicit polling needed in most cases
}

void LinuxAccessibilityAdapter::handleActionRequest(accesskit_action_request* request, void* userdata) {
    auto* self = static_cast<LinuxAccessibilityAdapter*>(userdata);
    if (!self || !self->context_ || !request) return;

    accesskit_node_id targetId = accesskit_action_request_target(request);
    accesskit_action action = accesskit_action_request_action(request);
    const accesskit_action_data* data = accesskit_action_request_data(request);

    // Dispatch to context's action handler
    self->context_->handleAction(targetId, action, data);

    accesskit_action_request_free(request);
}

void LinuxAccessibilityAdapter::handleDeactivation(void* userdata) {
    // Called when the accessibility connection is deactivated
    // (e.g., screen reader stopped)
    auto* self = static_cast<LinuxAccessibilityAdapter*>(userdata);
    (void)self;
}

// Factory function
std::unique_ptr<LinuxAccessibilityAdapter> createLinuxAdapter(
    Window* window, AccessibilityContext::Impl* context) {
    return std::make_unique<LinuxAccessibilityAdapter>(window, context);
}

} // namespace mgfx

#endif // __linux__ && !__ANDROID__
#endif // MGFX_HAS_ACCESSIBILITY
