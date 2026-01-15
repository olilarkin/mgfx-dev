// mgfx_accessibility_mac.mm
// macOS platform adapter for AccessKit accessibility

#include "mgfx_accessibility.h"

#ifdef MGFX_HAS_ACCESSIBILITY
#if defined(__APPLE__)
#include <TargetConditionals.h>
#if !TARGET_OS_IPHONE

#include "mgfx_window.h"

#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>
#include <SDL3/SDL.h>
#include <pthread.h>

#include <accesskit.h>

namespace mgfx {

// Callback type for action handling
using PlatformActionCallback = void(*)(void* userData, accesskit_node_id target,
                                        accesskit_action action, const accesskit_action_data* data);

// === macOS Platform Adapter ===
// Uses the subclassing adapter like the working AccessKit SDL example

class MacOSAccessibilityAdapter {
public:
    MacOSAccessibilityAdapter(Window* window, PlatformActionCallback callback, void* callbackData);
    ~MacOSAccessibilityAdapter();

    void updateTree(accesskit_tree_update* update, bool isInitialTree);
    void setWindowFocused(bool focused);

    // Store pending initial tree for activation handler
    void setPendingTree(accesskit_tree_update* tree);
    accesskit_tree_update* takePendingTree();

private:
    // Activation handler - called when accessibility is first activated
    static accesskit_tree_update* handleActivation(void* userdata);
    // Action handler - called when assistive tech triggers an action
    static void handleActionRequest(accesskit_action_request* request, void* userdata);

    Window* window_;
    PlatformActionCallback actionCallback_;
    void* callbackData_;
    accesskit_macos_subclassing_adapter* adapter_ = nullptr;

    // Pending tree update for activation
    accesskit_tree_update* pendingInitialTree_ = nullptr;
};

// One-time initialization for SDL3 window class
static bool g_focusForwarderAdded = false;

MacOSAccessibilityAdapter::MacOSAccessibilityAdapter(Window* window, PlatformActionCallback callback, void* callbackData)
    : window_(window), actionCallback_(callback), callbackData_(callbackData) {

    // Add focus forwarder for SDL3Window class (only once)
    // Required because SDL puts keyboard focus on the window, not the content view
    if (!g_focusForwarderAdded) {
        accesskit_macos_add_focus_forwarder_to_window_class("SDL3Window");
        g_focusForwarderAdded = true;
        fprintf(stderr, "[AccessKit] Added focus forwarder for SDL3Window\n");
    }

    // Get NSWindow from SDL window
    SDL_PropertiesID props = SDL_GetWindowProperties(window->sdlWindow());
    NSWindow* nsWindow = (__bridge NSWindow*)SDL_GetPointerProperty(
        props, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);

    if (nsWindow) {
        const char* windowClassName = class_getName([nsWindow class]);
        fprintf(stderr, "[AccessKit] Window class: %s\n", windowClassName);
        fprintf(stderr, "[AccessKit] Window frame: %.0f x %.0f\n",
                nsWindow.frame.size.width, nsWindow.frame.size.height);

        // Create the subclassing adapter with the NSWindow (like the working example)
        adapter_ = accesskit_macos_subclassing_adapter_for_window(
            (__bridge void*)nsWindow,
            handleActivation,
            this,
            handleActionRequest,
            this
        );

        if (adapter_) {
            fprintf(stderr, "[AccessKit] Created subclassing adapter for window\n");
        } else {
            fprintf(stderr, "[AccessKit] ERROR: Failed to create adapter\n");
        }
    } else {
        fprintf(stderr, "[AccessKit] ERROR: Could not get NSWindow from SDL\n");
    }
}

MacOSAccessibilityAdapter::~MacOSAccessibilityAdapter() {
    if (pendingInitialTree_) {
        accesskit_tree_update_free(pendingInitialTree_);
        pendingInitialTree_ = nullptr;
    }

    if (adapter_) {
        accesskit_macos_subclassing_adapter_free(adapter_);
    }
}

void MacOSAccessibilityAdapter::setPendingTree(accesskit_tree_update* tree) {
    fprintf(stderr, "[AccessKit] setPendingTree: storing tree=%p\n", (void*)tree);
    if (pendingInitialTree_) {
        fprintf(stderr, "[AccessKit] setPendingTree: freeing old pending tree=%p\n", (void*)pendingInitialTree_);
        accesskit_tree_update_free(pendingInitialTree_);
    }
    pendingInitialTree_ = tree;
}

accesskit_tree_update* MacOSAccessibilityAdapter::takePendingTree() {
    accesskit_tree_update* tree = pendingInitialTree_;
    pendingInitialTree_ = nullptr;
    return tree;
}

accesskit_tree_update* MacOSAccessibilityAdapter::handleActivation(void* userdata) {
    auto* self = static_cast<MacOSAccessibilityAdapter*>(userdata);
    if (!self) {
        fprintf(stderr, "[AccessKit] Activation handler called with null self\n");
        return nullptr;
    }

    fprintf(stderr, "[AccessKit] Activation handler called!\n");

    // Return the pending initial tree if we have one
    accesskit_tree_update* tree = self->takePendingTree();
    if (tree) {
        fprintf(stderr, "[AccessKit] Returning pending initial tree=%p\n", (void*)tree);
        return tree;
    }

    // Otherwise, create a minimal tree so AccessKit has something valid
    fprintf(stderr, "[AccessKit] Creating minimal tree for activation\n");
    accesskit_node* rootNode = accesskit_node_new(ACCESSKIT_ROLE_WINDOW);
    accesskit_node_set_label(rootNode, "Window");
    accesskit_tree_update* update = accesskit_tree_update_with_capacity_and_focus(1, 0);
    accesskit_tree_update_push_node(update, 0, rootNode);
    accesskit_tree_update_set_tree(update, accesskit_tree_new(0));
    return update;
}

void MacOSAccessibilityAdapter::updateTree(accesskit_tree_update* update, bool isInitialTree) {
    if (!adapter_ || !update) return;

    fprintf(stderr, "[AccessKit] updateTree: ENTER (isInitialTree=%s)\n", isInitialTree ? "true" : "false");

    // Track whether the factory was called (AccessKit took ownership)
    struct FactoryContext {
        accesskit_tree_update* update;
        bool consumed;
    };
    FactoryContext ctx = { update, false };

    fprintf(stderr, "[AccessKit] updateTree: calling update_if_active...\n");
    accesskit_macos_queued_events* events = accesskit_macos_subclassing_adapter_update_if_active(
        adapter_, [](void* userdata) -> accesskit_tree_update* {
            auto* ctx = static_cast<FactoryContext*>(userdata);
            ctx->consumed = true;
            fprintf(stderr, "[AccessKit] Tree update factory called\n");
            return ctx->update;
        }, &ctx);
    fprintf(stderr, "[AccessKit] updateTree: update_if_active returned, events=%p\n", (void*)events);

    if (events) {
        fprintf(stderr, "[AccessKit] updateTree: BEFORE raise events\n");
        accesskit_macos_queued_events_raise(events);
        fprintf(stderr, "[AccessKit] updateTree: AFTER raise events\n");
    } else if (ctx.consumed) {
        fprintf(stderr, "[AccessKit] Tree update consumed but no events\n");
    } else {
        // Adapter not active yet
        if (isInitialTree) {
            fprintf(stderr, "[AccessKit] Adapter not active - storing initial tree as pending\n");
            // Store for later activation (only initial trees can be stored)
            setPendingTree(update);
            return;  // Don't free - we stored it
        } else {
            fprintf(stderr, "[AccessKit] Adapter not active - discarding focus-only update\n");
            // Focus-only updates are useless before activation - just free
            accesskit_tree_update_free(update);
            return;
        }
    }

    // If accessibility wasn't active, the factory wasn't called and we still own the update
    if (!ctx.consumed) {
        accesskit_tree_update_free(update);
    }
    fprintf(stderr, "[AccessKit] updateTree: EXIT\n");
}

void MacOSAccessibilityAdapter::setWindowFocused(bool focused) {
    if (!adapter_) return;

    fprintf(stderr, "[AccessKit] setWindowFocused(%s)\n", focused ? "true" : "false");

    accesskit_macos_queued_events* events = accesskit_macos_subclassing_adapter_update_view_focus_state(
        adapter_, focused);

    if (events) {
        fprintf(stderr, "[AccessKit] Focus change produced events, raising them\n");
        accesskit_macos_queued_events_raise(events);
    }
}

void MacOSAccessibilityAdapter::handleActionRequest(accesskit_action_request* request, void* userdata) {
    auto* self = static_cast<MacOSAccessibilityAdapter*>(userdata);
    if (!self || !request) return;

    fprintf(stderr, "[AccessKit] Action request received: target=%llu action=%d\n",
            request->target, request->action);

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
    return new MacOSAccessibilityAdapter(window, callback, callbackData);
}

void destroyPlatformAdapter(void* adapter) {
    delete static_cast<MacOSAccessibilityAdapter*>(adapter);
}

void updatePlatformAdapter(void* adapter, accesskit_tree_update* update, bool isInitialTree) {
    if (adapter && update) {
        static_cast<MacOSAccessibilityAdapter*>(adapter)->updateTree(update, isInitialTree);
    }
}

} // namespace mgfx

#endif // !TARGET_OS_IPHONE
#endif // __APPLE__
#endif // MGFX_HAS_ACCESSIBILITY
