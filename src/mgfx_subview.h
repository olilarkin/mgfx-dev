/**
 * @ingroup Optional
 * @file mgfx_subview.h
 * @brief Platform-agnostic SubView abstraction for embedding native views
 *
 * SubViews allow embedding native views (like WebViews) at specific positions
 * within an MGFX Window, with support for z-ordering, hit-testing, and bounds updates.
 *
 * Enable with CMake option: `-DMGFX_ENABLE_WEBVIEW=ON`
 */

#pragma once

#ifdef MGFX_HAS_WEBVIEW

#include "mgfx_types.h"
#include <functional>
#include <memory>

namespace mgfx {

class Window;

/// Hit test result for determining event handling
enum class HitTestResult {
    Transparent,  ///< Pass events through to underlying content
    Opaque        ///< SubView handles the event
};

/// Configuration for creating a SubView
struct SubViewConfig {
    float x = 0;               ///< X position (logical coords, top-left origin)
    float y = 0;               ///< Y position (logical coords, top-left origin)
    float width = 100;         ///< Width in logical pixels
    float height = 100;        ///< Height in logical pixels
    bool transparent = false;  ///< Enable click-through for transparent regions
    bool interactionEnabled = true;  ///< Whether the subview receives input events
    int zOrder = 0;            ///< Z-order (higher = on top)
};

/// Callback for custom hit testing (returns whether to pass through events)
using HitTestCallback = std::function<HitTestResult(float x, float y)>;

/**
 * @brief Base class for native sub-views embedded within an MGFX Window
 *
 * SubView provides a platform-agnostic interface for embedding native views
 * (like WebViews) at specific positions within an MGFX window. Subclasses
 * implement platform-specific attachment and positioning logic.
 *
 * Features:
 * - Position and size management in logical coordinates
 * - Z-ordering for multiple overlapping sub-views
 * - Optional hit-test callback for transparent regions
 * - Automatic bounds updates on window resize
 */
class MGFX_API SubView {
public:
    SubView();
    virtual ~SubView();

    // Non-copyable, movable
    SubView(const SubView&) = delete;
    SubView& operator=(const SubView&) = delete;
    SubView(SubView&&) noexcept;
    SubView& operator=(SubView&&) noexcept;

    // -------------------------------------------------------------------------
    // Lifecycle
    // -------------------------------------------------------------------------

    /// Attach to a parent window with the given configuration
    /// @param parent The window to attach to
    /// @param config SubView configuration (position, size, etc.)
    /// @return true if attachment succeeded
    bool attach(Window* parent, const SubViewConfig& config);

    /// Detach from the parent window
    void detach();

    /// Check if the SubView is attached to a window
    bool isAttached() const;

    // -------------------------------------------------------------------------
    // Geometry
    // -------------------------------------------------------------------------

    /// Update the SubView's position and size
    /// @param x Left position in logical pixels
    /// @param y Top position in logical pixels
    /// @param w Width in logical pixels
    /// @param h Height in logical pixels
    void setBounds(float x, float y, float w, float h);

    /// Get current bounds
    void getBounds(float& x, float& y, float& w, float& h) const;

    /// Get the parent window
    Window* parentWindow() const;

    // -------------------------------------------------------------------------
    // Visibility and Z-Order
    // -------------------------------------------------------------------------

    /// Show the SubView
    void show();

    /// Hide the SubView
    void hide();

    /// Check if visible
    bool isVisible() const;

    /// Set z-order (higher values render on top)
    void setZOrder(int order);

    /// Get current z-order
    int zOrder() const;

    // -------------------------------------------------------------------------
    // Interaction
    // -------------------------------------------------------------------------

    /// Enable or disable user interaction
    void setInteractionEnabled(bool enabled);

    /// Check if interaction is enabled
    bool isInteractionEnabled() const;

    /// Set a custom hit-test callback for transparent region handling
    /// When the callback returns Transparent, events pass through to underlying content
    void setHitTestCallback(HitTestCallback callback);

    /// Perform hit test at the given local coordinates
    /// @param x X coordinate relative to SubView origin
    /// @param y Y coordinate relative to SubView origin
    /// @return HitTestResult indicating whether to handle or pass through
    HitTestResult hitTest(float x, float y) const;

    // -------------------------------------------------------------------------
    // Native Handle
    // -------------------------------------------------------------------------

    /// Get the platform-specific native handle
    /// On macOS: NSView*
    /// On Windows: HWND (future)
    void* nativeHandle() const;

protected:
    // Platform-specific hooks (implemented by subclasses)
    virtual bool doAttach(void* parentNativeView, const SubViewConfig& config, float scale) = 0;
    virtual void doDetach() = 0;
    virtual void doSetBounds(float x, float y, float w, float h, float scale) = 0;
    virtual void doShow() = 0;
    virtual void doHide() = 0;
    virtual void doSetZOrder(int order) = 0;
    virtual void doSetInteractionEnabled(bool enabled) = 0;
    virtual void* doGetNativeHandle() const = 0;

    // Called by Window when it resizes
    friend class Window;
    void handleParentResize();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx

#endif // MGFX_HAS_WEBVIEW
