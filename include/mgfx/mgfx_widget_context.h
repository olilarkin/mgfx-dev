#pragma once

/**
 * @ingroup Widgets
 * @file mgfx_widget_context.h
 * @brief WidgetContext class for managing the widget tree
 *
 * Manages the widget tree for a window, including focus, capture, dirty
 * rectangles, and event dispatch. Each window has one WidgetContext.
 *
 * Example usage:
 * @code
 * // Get the context from a window
 * auto* ctx = window->widgetContext();
 *
 * // Create widgets
 * auto* knob = ctx->root()->createChild<VectorKnob>(bounds, kGainParam);
 *
 * // Focus management
 * ctx->setFocus(knob);           // Set focus to a widget
 * ctx->focusNext();              // Tab to next focusable widget
 * ctx->focusPrevious();          // Shift+Tab to previous
 *
 * // Parameter sync from host
 * ctx->setParameter(kGainParam, 0.75);
 * @endcode
 */

#include "mgfx_widget.h"
#include "mgfx_param.h"
#include "mgfx_window.h"

#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <vector>

namespace mgfx {

// Forward declarations
class Canvas2D;

/// Manages the widget tree, focus, capture, and event dispatch for a window.
class MGFX_API WidgetContext {
public:
    /// Create a widget context for a window
    explicit WidgetContext(Window* window);
    ~WidgetContext();

    // Non-copyable
    WidgetContext(const WidgetContext&) = delete;
    WidgetContext& operator=(const WidgetContext&) = delete;

    // ─────────────────────────────────────────────────────────────────────────
    // Root Widget
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the root container (covers the entire window)
    Container* root() { return mRoot.get(); }
    const Container* root() const { return mRoot.get(); }

    // ─────────────────────────────────────────────────────────────────────────
    // Widget Lookup
    // ─────────────────────────────────────────────────────────────────────────

    /// Find a widget by tag
    Widget* widgetWithTag(Widget::Tag tag);

    /// Find a widget by name
    Widget* widgetWithName(std::string_view name);

    /// Find the widget at a point
    Widget* widgetAtPoint(float x, float y);

    /// Iterate over all widgets (depth-first)
    template<typename Func>
    void forEachWidget(Func&& func) {
        forEachWidgetRecursive(mRoot.get(), std::forward<Func>(func));
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Focus Management
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the currently focused widget (nullptr if none)
    Widget* focusedWidget() const { return mFocusedWidget; }

    /// Set focus to a widget (or nullptr to clear)
    void setFocus(Widget* widget);

    /// Clear focus from all widgets
    void clearFocus() { setFocus(nullptr); }

    /// Move focus to the next focusable widget (Tab key)
    void focusNext();

    /// Move focus to the previous focusable widget (Shift+Tab)
    void focusPrevious();

    /// Check if the window has focus
    bool windowHasFocus() const { return mWindowFocused; }

    /// Set whether the window has focus (called by Window)
    void setWindowFocused(bool focused);

    /// Scroll a widget into view if it's inside a ScrollContainer
    void scrollWidgetIntoView(Widget* widget);

    // ─────────────────────────────────────────────────────────────────────────
    // Mouse Capture
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the widget that has captured mouse events
    Widget* capturedWidget() const { return mCapturedWidget; }

    /// Set which widget captures mouse events
    void setCapture(Widget* widget);

    /// Release mouse capture
    void releaseCapture() { setCapture(nullptr); }

    // ─────────────────────────────────────────────────────────────────────────
    // Mouse-over Tracking
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the widget the mouse is currently over
    Widget* mouseOverWidget() const { return mMouseOverWidget; }

    // ─────────────────────────────────────────────────────────────────────────
    // Cursor
    // ─────────────────────────────────────────────────────────────────────────

    /// Set the mouse cursor
    void setCursor(CursorType type);

    /// Reset cursor to default arrow
    void resetCursor();

    // ─────────────────────────────────────────────────────────────────────────
    // Dirty Rectangle Management
    // ─────────────────────────────────────────────────────────────────────────

    /// Mark a region as needing redraw
    void markDirty(const Rect& area);

    /// Mark the entire window as needing redraw
    void markAllDirty();

    /// Check if there are any dirty areas
    bool hasDirtyAreas() const { return !mDirtyRects.empty(); }

    /// Get the dirty rectangles
    const std::vector<Rect>& dirtyRects() const { return mDirtyRects; }

    /// Clear dirty rectangles (called after drawing)
    void clearDirty() { mDirtyRects.clear(); }

    /// Optimize dirty rectangles (merge overlapping)
    void optimizeDirtyRects();

    // ─────────────────────────────────────────────────────────────────────────
    // Rendering
    // ─────────────────────────────────────────────────────────────────────────

    /// Clear and repaint damaged regions on a persistent transparent widget layer.
    /// Use drawAll on fresh frames or when compositing over another drawing.
    void draw(Canvas2D& canvas);

    /// Force redraw of everything
    void drawAll(Canvas2D& canvas);

    // ─────────────────────────────────────────────────────────────────────────
    // Event Dispatch
    // ─────────────────────────────────────────────────────────────────────────

    /// Dispatch a mouse down event
    bool dispatchMouseDown(float x, float y, MouseButton button, Modifiers mods);

    /// Dispatch a mouse up event
    bool dispatchMouseUp(float x, float y, MouseButton button, Modifiers mods);

    /// Dispatch a mouse move event
    void dispatchMouseMove(float x, float y, Modifiers mods);

    /// Dispatch a mouse wheel event
    bool dispatchMouseWheel(float x, float y, float dx, float dy, Modifiers mods);

    /// Dispatch a key down event
    bool dispatchKeyDown(WidgetKey key, Modifiers mods);

    /// Dispatch a key up event
    bool dispatchKeyUp(WidgetKey key, Modifiers mods);

    /// Dispatch a text input event
    void dispatchTextInput(std::string_view text);

    // ─────────────────────────────────────────────────────────────────────────
    // Parameter Binding
    // ─────────────────────────────────────────────────────────────────────────

    /// Callback type for looking up parameters by index
    using ParameterProvider = std::function<IParameter*(int paramIdx)>;

    /// Set the parameter provider callback
    void setParameterProvider(ParameterProvider provider);

    /// Get a parameter by index (returns nullptr if no provider or invalid index)
    IParameter* parameterForIndex(int paramIdx) const;

    /// Update parameter value from host (called when parameter changes externally)
    void setParameter(int paramIdx, double normalizedValue);

    /// Notify that a widget changed a parameter (syncs peer widgets)
    void syncPeers(Widget* source, int paramIdx, double normalizedValue);

    // ─────────────────────────────────────────────────────────────────────────
    // Thread-Safe Updates
    // ─────────────────────────────────────────────────────────────────────────

    /// Post a function to be called on the UI thread
    void postToUI(std::function<void()> func);

    /// Process all posted updates (called each frame)
    void processPostedUpdates();

    // ─────────────────────────────────────────────────────────────────────────
    // Window Access
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the owning window
    Window* window() const { return mWindow; }

private:
    // Recursive helpers
    template<typename Func>
    void forEachWidgetRecursive(Widget* widget, Func&& func) {
        if (!widget) return;
        func(widget);
        if (auto* container = dynamic_cast<Container*>(widget)) {
            container->forEachChild([this, &func](Widget* child) {
                forEachWidgetRecursive(child, func);
            });
        }
    }

    Widget* widgetWithTagRecursive(Widget* widget, Widget::Tag tag);
    Widget* widgetWithNameRecursive(Widget* widget, std::string_view name);
    Widget* widgetAtPointRecursive(Widget* widget, float x, float y);
    void collectFocusableWidgets(Widget* widget, std::vector<Widget*>& focusable);

    // Update mouse-over state
    void updateMouseOver(float x, float y);

    // State
    WindowRef mWindow;
    std::unique_ptr<Container> mRoot;

    Widget* mFocusedWidget = nullptr;
    Widget* mCapturedWidget = nullptr;
    Widget* mMouseOverWidget = nullptr;
    bool mWindowFocused = true;

    // Mouse state for drag detection
    float mLastMouseX = 0;
    float mLastMouseY = 0;
    bool mMouseButtonDown = false;
    MouseButton mPressedButton = MouseButton::None;

    // Dirty rectangles
    std::vector<Rect> mDirtyRects;

    // Parameter provider
    ParameterProvider mParameterProvider;

    // Thread-safe update queue
    std::mutex mPostedMutex;
    std::queue<std::function<void()>> mPostedUpdates;
};

} // namespace mgfx
