#pragma once

/**
 * @defgroup Widgets Widget System
 * @brief Retained-mode widget library for building plugin UIs
 *
 * A retained-mode widget library for building plugin UIs with MGFX.
 * Inspired by iPlug2's IControl system, modernized with proper focus
 * management and accessibility support.
 *
 * Example usage:
 * @code
 * auto* ctx = window->widgetContext();
 * auto* root = ctx->root();
 *
 * // Create a knob
 * auto* knob = root->createChild<VectorKnob>(
 *     bounds.gridCell(2, 2, 0, 0).padded(10),
 *     kGainParam
 * );
 * knob->setActionFunc([](Widget* w) {
 *     printf("Gain changed: %f\n", w->asParameter()->value());
 * });
 *
 * // Later, in the host's parameter callback:
 * ctx->setParameter(kGainParam, newValue);
 * @endcode
 *
 * @see mgfx::Widget
 * @see mgfx::WidgetContext
 * @see mgfx::Container
 */

#include "mgfx_events.h"  // For MouseButton, Event
#include "mgfx_rect.h"
#include "mgfx_types.h"

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace mgfx {

// Forward declarations
class Canvas2D;
class Container;
class WidgetContext;
class Widget;

#ifdef MGFX_HAS_ACCESSIBILITY
class AccessibilityContext;
using AccessibilityNodeId = uint64_t;
#endif

// ─────────────────────────────────────────────────────────────────────────────
// Input Types
// ─────────────────────────────────────────────────────────────────────────────

// MouseButton is defined in mgfx_events.h

/// Keyboard modifier flags
struct Modifiers {
    bool shift = false;
    bool ctrl = false;
    bool alt = false;     // Option on macOS
    bool gui = false;     // Cmd on macOS, Win on Windows

    /// Check if fine-control modifier is held (Alt on macOS/Windows)
    bool isFineControl() const { return alt; }

    /// Check if any modifier is held
    bool any() const { return shift || ctrl || alt || gui; }

    /// Create from SDL modifier mask
    static Modifiers fromSDL(uint16_t sdlMod);
};

/// Key codes for widget keyboard events.
/// Uses SDL_Keycode values directly for easy translation.
/// Note: mgfx_textinput.h has a separate KeyCode for text editing - this is
/// a more comprehensive enum for general widget keyboard handling.
enum class WidgetKey {
    Unknown = 0,

    // Letters
    A, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,

    // Numbers
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,

    // Function keys
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,

    // Navigation
    Left, Right, Up, Down,
    Home, End, PageUp, PageDown,

    // Editing
    Backspace, Delete, Insert,
    Tab, Enter, Escape, Space,

    // Modifiers (for key events)
    LeftShift, RightShift,
    LeftCtrl, RightCtrl,
    LeftAlt, RightAlt,
    LeftGui, RightGui,
};

// ─────────────────────────────────────────────────────────────────────────────
// Widget Base Class
// ─────────────────────────────────────────────────────────────────────────────

/// Base class for all UI widgets.
///
/// Widgets are retained objects with dirty tracking, event handling, and
/// optional accessibility declarations. They form a tree structure through
/// Container widgets.
class MGFX_API Widget {
public:
    /// Widget identification tag (for lookup)
    using Tag = int;
    static constexpr Tag kNoTag = -1;

    // ─────────────────────────────────────────────────────────────────────────
    // Construction
    // ─────────────────────────────────────────────────────────────────────────

    explicit Widget(const Rect& bounds);
    virtual ~Widget();

    // Non-copyable
    Widget(const Widget&) = delete;
    Widget& operator=(const Widget&) = delete;

    // ─────────────────────────────────────────────────────────────────────────
    // Identity
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the widget's tag (for lookup via WidgetContext)
    Tag tag() const { return mTag; }

    /// Set the widget's tag
    void setTag(Tag tag) { mTag = tag; }

    /// Get the widget's name (for lookup via WidgetContext)
    std::string_view name() const { return mName; }

    /// Set the widget's name (for CLI screenshot targeting)
    void setName(std::string_view name) { mName = name; }

    /// Get the widget's group name (for batch show/hide)
    std::string_view group() const { return mGroup; }

    /// Set the widget's group name
    void setGroup(std::string_view group) { mGroup = group; }

    // ─────────────────────────────────────────────────────────────────────────
    // Bounds
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the drawing bounds (in parent's coordinate space)
    const Rect& bounds() const { return mBounds; }

    /// Get the hit-testing bounds (defaults to drawing bounds)
    const Rect& targetBounds() const { return mTargetBounds; }

    /// Convert local (parent-content-space) coordinates to window coordinates
    void localToWindow(float& x, float& y) const;

    /// Set the drawing bounds (also sets target bounds)
    void setBounds(const Rect& r);

    /// Set just the hit-testing bounds (can differ from drawing bounds)
    void setTargetBounds(const Rect& r);

    /// Set both drawing and hit-testing bounds
    void setBoundsAndTarget(const Rect& r);

    /// Called when bounds change (override for layout updates)
    virtual void onResize() {}

    // ─────────────────────────────────────────────────────────────────────────
    // Dirty State
    // ─────────────────────────────────────────────────────────────────────────

    /// Check if widget needs redrawing
    bool isDirty() const { return mDirty || isAnimating(); }

    /// Mark widget as needing redraw
    /// @param triggerAction If true, also calls the action function
    void setDirty(bool triggerAction = true);

    /// Clear the dirty flag (called after drawing)
    void setClean() { mDirty = false; }

    // ─────────────────────────────────────────────────────────────────────────
    // Visibility and Enabled State
    // ─────────────────────────────────────────────────────────────────────────

    /// Check if widget is hidden
    bool isHidden() const { return mHidden; }

    /// Hide or show the widget
    virtual void setHidden(bool hidden);

    /// Check if widget is disabled
    bool isDisabled() const { return mDisabled; }

    /// Enable or disable the widget
    virtual void setDisabled(bool disabled);

    // ─────────────────────────────────────────────────────────────────────────
    // Focus (NEW: proper focus system unlike iPlug2)
    // ─────────────────────────────────────────────────────────────────────────

    /// Check if this widget currently has focus
    bool isFocused() const;

    /// Check if this widget can receive focus
    virtual bool isFocusable() const { return !mDisabled && !mHidden; }

    /// Request focus for this widget
    void requestFocus();

    /// Called when widget gains focus
    virtual void onFocusGained() {}

    /// Called when widget loses focus
    virtual void onFocusLost() {}

    // ─────────────────────────────────────────────────────────────────────────
    // Mouse State
    // ─────────────────────────────────────────────────────────────────────────

    /// Check if mouse is currently over this widget
    bool isMouseOver() const { return mMouseOver; }

    /// Check if this widget is currently captured (receiving all mouse events)
    bool isCaptured() const;

    // ─────────────────────────────────────────────────────────────────────────
    // Cursor
    // ─────────────────────────────────────────────────────────────────────────

    /// Set the mouse cursor
    /// Call from onMouseMove to change cursor based on position within widget.
    /// The cursor resets to Arrow when mouse leaves all widgets.
    void setCursor(CursorType type);

    // ─────────────────────────────────────────────────────────────────────────
    // Rendering
    // ─────────────────────────────────────────────────────────────────────────

    /// Draw the widget (pure virtual - must implement)
    virtual void draw(Canvas2D& canvas) = 0;

    // ─────────────────────────────────────────────────────────────────────────
    // Event Handlers
    // ─────────────────────────────────────────────────────────────────────────

    /// Called on mouse button press
    /// @return true if event was handled
    virtual bool onMouseDown(float x, float y, MouseButton button, Modifiers mods);

    /// Called on mouse button release
    /// @return true if event was handled
    virtual bool onMouseUp(float x, float y, MouseButton button, Modifiers mods);

    /// Called on mouse drag (mouse move with button held)
    virtual void onMouseDrag(float x, float y, float dx, float dy, Modifiers mods);

    /// Called on mouse move (no button held)
    virtual void onMouseMove(float x, float y, Modifiers mods);

    /// Called when mouse enters widget bounds
    virtual void onMouseEnter();

    /// Called when mouse leaves widget bounds
    virtual void onMouseLeave();

    /// Called on scroll wheel
    /// @return true if event was handled
    virtual bool onMouseWheel(float x, float y, float deltaX, float deltaY, Modifiers mods);

    /// Called on double-click
    /// @return true if event was handled
    virtual bool onDoubleClick(float x, float y, MouseButton button, Modifiers mods);

    /// Called on key press (when focused)
    /// @return true if event was handled
    virtual bool onKeyDown(WidgetKey key, Modifiers mods);

    /// Called on key release (when focused)
    /// @return true if event was handled
    virtual bool onKeyUp(WidgetKey key, Modifiers mods);

    /// Called on text input (when focused)
    virtual void onTextInput(std::string_view text);

    /// Test if a point is inside this widget
    virtual bool hitTest(float x, float y) const;

    // ─────────────────────────────────────────────────────────────────────────
    // Hierarchy
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the parent container (nullptr if root)
    Container* parent() const { return mParent; }

    /// Get the owning widget context (nullptr if not attached)
    WidgetContext* context() const { return mContext; }

    // ─────────────────────────────────────────────────────────────────────────
    // Actions
    // ─────────────────────────────────────────────────────────────────────────

    /// Callback type for action functions
    using ActionFunc = std::function<void(Widget*)>;

    /// Set the action function (called on interaction)
    void setActionFunc(ActionFunc func) { mActionFunc = std::move(func); }

    /// Get the action function
    const ActionFunc& actionFunc() const { return mActionFunc; }

    // ─────────────────────────────────────────────────────────────────────────
    // Animation
    // ─────────────────────────────────────────────────────────────────────────

    /// Animation callback type (progress is 0.0 to 1.0)
    using AnimationFunc = std::function<void(Widget*, double progress)>;

    /// Start an animation
    /// @param func Animation callback (called each frame with progress 0-1)
    /// @param durationMs Animation duration in milliseconds
    void startAnimation(AnimationFunc func, double durationMs);

    /// Stop the current animation
    void stopAnimation();

    /// Check if currently animating
    bool isAnimating() const { return mAnimationFunc != nullptr; }

    /// Get current animation progress (0-1, or >1 if past duration)
    double animationProgress() const;

    /// Called each frame during animation (internal)
    void animate();

    /// Called when animation completes
    virtual void onAnimationEnd() {}

    /// Set callback for animation completion
    void setAnimationEndFunc(ActionFunc func) { mAnimationEndFunc = std::move(func); }

    // ─────────────────────────────────────────────────────────────────────────
    // Accessibility
    // ─────────────────────────────────────────────────────────────────────────

#ifdef MGFX_HAS_ACCESSIBILITY
    /// Declare this widget's accessibility properties
    /// Override to provide custom accessibility information
    virtual void declareAccessibility(AccessibilityContext& a11y);

    /// Get the accessibility node ID
    AccessibilityNodeId accessibilityId() const { return mAccessibilityId; }

    /// Set the accessibility node ID
    void setAccessibilityId(AccessibilityNodeId id) { mAccessibilityId = id; }
#endif

    // ─────────────────────────────────────────────────────────────────────────
    // Tooltip
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the tooltip text
    std::string_view tooltip() const { return mTooltip; }

    /// Set the tooltip text
    void setTooltip(std::string_view text) { mTooltip = text; }

protected:
    friend class Container;
    friend class WidgetContext;

    /// Trigger the action function
    void triggerAction();

    /// Set the parent container (called by Container)
    void setParent(Container* parent) { mParent = parent; }

    /// Set the widget context (called by WidgetContext/Container)
    void setContext(WidgetContext* context);

    /// Called when attached to a context
    virtual void onAttached() {}

    /// Called when detached from a context
    virtual void onDetached() {}

    // State
    Rect mBounds;
    Rect mTargetBounds;
    Tag mTag = kNoTag;
    std::string mName;
    std::string mGroup;
    std::string mTooltip;

    bool mDirty = true;
    bool mHidden = false;
    bool mDisabled = false;
    bool mMouseOver = false;

    // Hierarchy
    Container* mParent = nullptr;
    WidgetContext* mContext = nullptr;

    // Actions
    ActionFunc mActionFunc;

    // Animation
    AnimationFunc mAnimationFunc;
    ActionFunc mAnimationEndFunc;
    std::chrono::steady_clock::time_point mAnimationStartTime;
    double mAnimationDurationMs = 0;

#ifdef MGFX_HAS_ACCESSIBILITY
    AccessibilityNodeId mAccessibilityId = 0;
#endif
};

// ─────────────────────────────────────────────────────────────────────────────
// Container Widget
// ─────────────────────────────────────────────────────────────────────────────

/// A widget that can contain child widgets.
///
/// Unlike iPlug2's IContainerBase (which was a retrofit), Container is a
/// first-class widget type designed for hierarchical UI.
class MGFX_API Container : public Widget {
public:
    explicit Container(const Rect& bounds);
    ~Container() override;

    // ─────────────────────────────────────────────────────────────────────────
    // Child Management
    // ─────────────────────────────────────────────────────────────────────────

    /// Add a child widget
    /// @param child The widget to add (takes ownership)
    /// @param tag Optional tag for lookup
    /// @return Pointer to the added widget
    Widget* addChild(std::unique_ptr<Widget> child, Tag tag = kNoTag);

    /// Create and add a child widget
    /// @tparam T Widget type to create
    /// @param args Constructor arguments for T
    /// @return Pointer to the created widget
    template<typename T, typename... Args>
    T* createChild(Args&&... args) {
        auto child = std::make_unique<T>(std::forward<Args>(args)...);
        auto* ptr = child.get();
        addChild(std::move(child));
        return ptr;
    }

    /// Remove a child widget
    void removeChild(Widget* child);

    /// Remove all children
    void removeAllChildren();

    /// Get child at index
    Widget* childAt(size_t index);
    const Widget* childAt(size_t index) const;

    /// Find child by tag
    Widget* childWithTag(Tag tag);
    const Widget* childWithTag(Tag tag) const;

    /// Get number of children
    size_t childCount() const { return mChildren.size(); }

    /// Iterate over children (front to back, for drawing)
    template<typename Func>
    void forEachChild(Func&& func) {
        for (auto& child : mChildren) {
            func(child.get());
        }
    }

    /// Iterate over children (back to front, for hit testing)
    template<typename Func>
    void forEachChildReverse(Func&& func) {
        for (auto it = mChildren.rbegin(); it != mChildren.rend(); ++it) {
            func(it->get());
        }
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Layout
    // ─────────────────────────────────────────────────────────────────────────

    /// Layout modes
    enum class LayoutMode {
        Manual,      ///< Children positioned manually
        FlexRow,     ///< Horizontal flexbox layout
        FlexColumn   ///< Vertical flexbox layout
    };

    /// Set the layout mode
    void setLayoutMode(LayoutMode mode) { mLayoutMode = mode; }

    /// Get the layout mode
    LayoutMode layoutMode() const { return mLayoutMode; }

    /// Set gap between flex items
    void setGap(float gap) { mGap = gap; }

    /// Set internal padding
    void setPadding(float padding) { mPadding = padding; }

    /// Recalculate child positions based on layout mode
    void layout();

    // ─────────────────────────────────────────────────────────────────────────
    // Clipping
    // ─────────────────────────────────────────────────────────────────────────

    /// Check if children are clipped to container bounds
    bool clipsChildren() const { return mClipChildren; }

    /// Set whether to clip children to container bounds
    void setClipChildren(bool clip) { mClipChildren = clip; }

    // ─────────────────────────────────────────────────────────────────────────
    // Overrides
    // ─────────────────────────────────────────────────────────────────────────

    void draw(Canvas2D& canvas) override;
    void setHidden(bool hidden) override;
    void setDisabled(bool disabled) override;

    /// Override to draw container background before children
    virtual void drawBackground(Canvas2D& /*canvas*/) {}

    /// Override to draw container foreground after children
    virtual void drawForeground(Canvas2D& /*canvas*/) {}

protected:
    friend class WidgetContext;

    void setContext(WidgetContext* context);

    std::vector<std::unique_ptr<Widget>> mChildren;
    LayoutMode mLayoutMode = LayoutMode::Manual;
    float mGap = 0.f;
    float mPadding = 0.f;
    bool mClipChildren = false;
};

// ─────────────────────────────────────────────────────────────────────────────
// Scroll Container Widget
// ─────────────────────────────────────────────────────────────────────────────

/// A container that supports scrolling content.
///
/// ScrollContainer provides a scrollable viewport for content that exceeds
/// the container bounds. Children use local coordinates relative to the
/// container origin, and the scroll offset controls which portion is visible.
///
/// Features:
/// - Mouse wheel scrolling
/// - Optional drag-to-scroll
/// - Content size tracking (auto or manual)
/// - Always clips children to viewport
class MGFX_API ScrollContainer : public Container {
public:
    explicit ScrollContainer(const Rect& bounds);
    ~ScrollContainer() override;

    // ─────────────────────────────────────────────────────────────────────────
    // Scroll Offset
    // ─────────────────────────────────────────────────────────────────────────

    /// Get horizontal scroll offset
    float scrollX() const { return mScrollX; }

    /// Get vertical scroll offset
    float scrollY() const { return mScrollY; }

    /// Set scroll offset
    void setScrollOffset(float x, float y);

    /// Scroll by a delta amount (clamped to valid range)
    void scrollBy(float dx, float dy);

    /// Scroll to make a rectangle visible
    void scrollToRect(const Rect& rect);

    // ─────────────────────────────────────────────────────────────────────────
    // Content Size
    // ─────────────────────────────────────────────────────────────────────────

    /// Get content width
    float contentWidth() const { return mContentWidth; }

    /// Get content height
    float contentHeight() const { return mContentHeight; }

    /// Set content size manually
    void setContentSize(float width, float height);

    /// Calculate content size from children's bounds
    void updateContentSize();

    /// Get maximum scroll offset for X axis
    float maxScrollX() const;

    /// Get maximum scroll offset for Y axis
    float maxScrollY() const;

    // ─────────────────────────────────────────────────────────────────────────
    // Scroll Behavior
    // ─────────────────────────────────────────────────────────────────────────

    /// Enable/disable drag-to-scroll (default: true)
    void setDragToScroll(bool enabled) { mDragToScroll = enabled; }

    /// Check if drag-to-scroll is enabled
    bool dragToScroll() const { return mDragToScroll; }

    /// Set scroll wheel multiplier (default: 30.0)
    void setScrollSpeed(float speed) { mScrollSpeed = speed; }

    /// Get scroll wheel multiplier
    float scrollSpeed() const { return mScrollSpeed; }

    // ─────────────────────────────────────────────────────────────────────────
    // Scrollbar Appearance
    // ─────────────────────────────────────────────────────────────────────────

    /// Enable/disable horizontal scrollbar (default: true if content wider than viewport)
    void setShowHorizontalScrollbar(bool show) { mShowHScrollbar = show; }
    bool showHorizontalScrollbar() const { return mShowHScrollbar; }

    /// Enable/disable vertical scrollbar (default: true if content taller than viewport)
    void setShowVerticalScrollbar(bool show) { mShowVScrollbar = show; }
    bool showVerticalScrollbar() const { return mShowVScrollbar; }

    /// Set scrollbar width (default: 8.0)
    void setScrollbarWidth(float width) { mScrollbarWidth = width; }
    float scrollbarWidth() const { return mScrollbarWidth; }

    /// Set scrollbar colors
    void setScrollbarColor(uint32_t track, uint32_t thumb) {
        mScrollbarTrackColor = track;
        mScrollbarThumbColor = thumb;
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Overrides
    // ─────────────────────────────────────────────────────────────────────────

    void draw(Canvas2D& canvas) override;
    bool onMouseWheel(float x, float y, float dx, float dy, Modifiers mods) override;
    bool onMouseDown(float x, float y, MouseButton button, Modifiers mods) override;
    bool onMouseUp(float x, float y, MouseButton button, Modifiers mods) override;
    void onMouseDrag(float x, float y, float dx, float dy, Modifiers mods) override;

private:
    void drawScrollbars(Canvas2D& canvas);
    Rect horizontalScrollbarThumbRect() const;
    Rect verticalScrollbarThumbRect() const;
    bool hitTestHScrollbar(float x, float y) const;
    bool hitTestVScrollbar(float x, float y) const;

    float mScrollX = 0;
    float mScrollY = 0;
    float mContentWidth = 0;
    float mContentHeight = 0;
    float mScrollSpeed = 30.0f;
    bool mDragToScroll = true;
    bool mDragging = false;

    // Scrollbar state
    bool mShowHScrollbar = true;
    bool mShowVScrollbar = true;
    float mScrollbarWidth = 8.0f;
    uint32_t mScrollbarTrackColor = 0x20FFFFFF;
    uint32_t mScrollbarThumbColor = 0x60FFFFFF;
    bool mDraggingHScrollbar = false;
    bool mDraggingVScrollbar = false;
    float mScrollbarDragStart = 0;
};

// ─────────────────────────────────────────────────────────────────────────────
// JavaScript Bindings
// ─────────────────────────────────────────────────────────────────────────────

#ifdef MGFX_HAS_JS
class JsContext;

/// Register widget system bindings with a JavaScript context.
/// Call this after creating both the JsContext and WidgetContext.
/// @param js The JavaScript context to register bindings with
/// @param ctx The widget context to expose to JavaScript
MGFX_API void registerWidgetBindings(JsContext& js, WidgetContext& ctx);
#endif

} // namespace mgfx
