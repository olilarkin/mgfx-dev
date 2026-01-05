// mgfx_accessibility_mac.mm
// macOS platform adapter for AccessKit accessibility

#include "mgfx_accessibility.h"

#ifdef MGFX_HAS_ACCESSIBILITY
#if defined(__APPLE__) && !defined(TARGET_OS_IPHONE)

#include "mgfx_window.h"

#import <Cocoa/Cocoa.h>
#include <SDL3/SDL.h>

#include <accesskit.h>

namespace mgfx {

// Forward declaration of Impl
struct AccessibilityContext::Impl;

// === macOS Platform Adapter ===

class MacOSAccessibilityAdapter {
public:
    MacOSAccessibilityAdapter(Window* window, AccessibilityContext::Impl* context);
    ~MacOSAccessibilityAdapter();

    void updateTree(accesskit_tree_update* update);
    void setWindowFocused(bool focused);
    void announce(const char* message, bool assertive);

private:
    static void handleActionRequest(accesskit_action_request* request, void* userdata);
    static accesskit_tree_update* buildInitialTree(void* userdata);

    Window* window_;
    AccessibilityContext::Impl* context_;
    accesskit_macos_adapter* adapter_ = nullptr;
    NSView* view_ = nullptr;
};

MacOSAccessibilityAdapter::MacOSAccessibilityAdapter(Window* window, AccessibilityContext::Impl* context)
    : window_(window), context_(context) {

    // Get NSView from SDL window
    SDL_PropertiesID props = SDL_GetWindowProperties(window->sdlWindow());
    NSWindow* nsWindow = (__bridge NSWindow*)SDL_GetPointerProperty(
        props, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);

    if (nsWindow) {
        view_ = [nsWindow contentView];

        // Create initial tree with just the root window node
        accesskit_node_builder* rootBuilder = accesskit_node_builder_new(ACCESSKIT_ROLE_WINDOW);

        // Get window title
        const char* title = [[nsWindow title] UTF8String];
        if (title) {
            accesskit_node_builder_set_name(rootBuilder, title);
        }

        accesskit_node* rootNode = accesskit_node_builder_build(rootBuilder);

        // Create tree with root node
        accesskit_tree_update* initialTree = accesskit_tree_update_with_capacity_and_focus(1, 0);
        accesskit_tree_update_push_node(initialTree, 0, rootNode);
        accesskit_tree_update_set_tree(initialTree, accesskit_tree_new(0));

        // Create the adapter
        accesskit_macos_activation_handler_callback activationCallback = nullptr; // Optional
        adapter_ = accesskit_macos_adapter_new(
            (__bridge void*)view_,
            false,  // is_view_focused initially
            handleActionRequest,
            this
        );

        // Initialize with tree
        if (adapter_) {
            accesskit_macos_queued_events* events = accesskit_macos_adapter_update_view_focus_state(
                adapter_, [nsWindow isKeyWindow]);
            if (events) {
                accesskit_macos_queued_events_raise(events);
            }
        }

        accesskit_tree_update_free(initialTree);
    }
}

MacOSAccessibilityAdapter::~MacOSAccessibilityAdapter() {
    if (adapter_) {
        accesskit_macos_adapter_free(adapter_);
    }
}

void MacOSAccessibilityAdapter::updateTree(accesskit_tree_update* update) {
    if (!adapter_ || !update) return;

    accesskit_macos_queued_events* events = accesskit_macos_adapter_update_if_active(
        adapter_, [](void* userdata) -> accesskit_tree_update* {
            return static_cast<accesskit_tree_update*>(userdata);
        }, update);

    if (events) {
        accesskit_macos_queued_events_raise(events);
    }
}

void MacOSAccessibilityAdapter::setWindowFocused(bool focused) {
    if (!adapter_) return;

    accesskit_macos_queued_events* events = accesskit_macos_adapter_update_view_focus_state(
        adapter_, focused);

    if (events) {
        accesskit_macos_queued_events_raise(events);
    }
}

void MacOSAccessibilityAdapter::announce(const char* message, bool assertive) {
    if (!message) return;

    // Use NSAccessibility announcement
    NSString* msg = [NSString stringWithUTF8String:message];
    NSDictionary* userInfo = @{
        NSAccessibilityAnnouncementKey: msg,
        NSAccessibilityPriorityKey: @(assertive ?
            NSAccessibilityPriorityHigh : NSAccessibilityPriorityMedium)
    };

    [[NSNotificationCenter defaultCenter]
        postNotificationName:NSAccessibilityAnnouncementRequestedNotification
        object:nil
        userInfo:userInfo];
}

void MacOSAccessibilityAdapter::handleActionRequest(accesskit_action_request* request, void* userdata) {
    auto* self = static_cast<MacOSAccessibilityAdapter*>(userdata);
    if (!self || !self->context_ || !request) return;

    accesskit_node_id targetId = accesskit_action_request_target(request);
    accesskit_action action = accesskit_action_request_action(request);
    const accesskit_action_data* data = accesskit_action_request_data(request);

    // Dispatch to context's action handler
    self->context_->handleAction(targetId, action, data);

    accesskit_action_request_free(request);
}

// === Extend AccessibilityContext::Impl with macOS adapter ===

// Note: This would need to be integrated with the main Impl struct
// For now, providing the factory function that Window would call

std::unique_ptr<MacOSAccessibilityAdapter> createMacOSAdapter(
    Window* window, AccessibilityContext::Impl* context) {
    return std::make_unique<MacOSAccessibilityAdapter>(window, context);
}

} // namespace mgfx

#endif // __APPLE__ && !TARGET_OS_IPHONE
#endif // MGFX_HAS_ACCESSIBILITY
