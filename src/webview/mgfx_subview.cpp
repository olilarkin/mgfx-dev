/**
 * @file mgfx_subview.cpp
 * @brief Platform-agnostic SubView base implementation
 */

#include "mgfx_subview.h"

#ifdef MGFX_HAS_WEBVIEW

#include "mgfx_window.h"
#include <SDL3/SDL.h>

namespace mgfx {

// Helper to get native view from SDL_Window
static void* getNativeViewFromWindow(Window* window)
{
    if (!window) return nullptr;
    SDL_Window* sdlWindow = window->sdlWindow();
    if (!sdlWindow) return nullptr;

#ifdef __APPLE__
    // On macOS, get the NSView
    return SDL_GetPointerProperty(
        SDL_GetWindowProperties(sdlWindow),
        SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,  // Get NSWindow*
        nullptr
    );
#elif defined(_WIN32)
    // On Windows, get the HWND
    return SDL_GetPointerProperty(
        SDL_GetWindowProperties(sdlWindow),
        SDL_PROP_WINDOW_WIN32_HWND_POINTER,
        nullptr
    );
#elif defined(__linux__)
    // On Linux, the SDL window itself (the WebView draws through its mgfx::Window)
    return sdlWindow;
#else
    return nullptr;
#endif
}

// ─────────────────────────────────────────────────────────────────────────────
// SubView::Impl
// ─────────────────────────────────────────────────────────────────────────────

struct SubView::Impl {
    Window* parentWindow = nullptr;
    SubViewConfig config;
    bool attached = false;
    bool visible = true;
    HitTestCallback hitTestCallback;
};

// ─────────────────────────────────────────────────────────────────────────────
// SubView Public Interface
// ─────────────────────────────────────────────────────────────────────────────

SubView::SubView()
    : impl_(std::make_unique<Impl>())
{
}

SubView::~SubView()
{
    if (impl_->attached) {
        detach();
    }
}

SubView::SubView(SubView&&) noexcept = default;
SubView& SubView::operator=(SubView&&) noexcept = default;

bool SubView::attach(Window* parent, const SubViewConfig& config)
{
    if (!parent || impl_->attached) {
        return false;
    }

    void* nativeView = getNativeViewFromWindow(parent);
    if (!nativeView) {
        return false;
    }

    impl_->parentWindow = parent;
    impl_->config = config;

    float scale = parent->displayScale();
    if (!doAttach(nativeView, config, scale)) {
        impl_->parentWindow = nullptr;
        return false;
    }

    impl_->attached = true;
    impl_->visible = true;
    return true;
}

void SubView::detach()
{
    if (!impl_->attached) {
        return;
    }

    doDetach();
    impl_->attached = false;
    impl_->parentWindow = nullptr;
}

bool SubView::isAttached() const
{
    return impl_->attached;
}

void SubView::setBounds(float x, float y, float w, float h)
{
    impl_->config.x = x;
    impl_->config.y = y;
    impl_->config.width = w;
    impl_->config.height = h;

    if (impl_->attached && impl_->parentWindow) {
        float scale = impl_->parentWindow->displayScale();
        doSetBounds(x, y, w, h, scale);
    }
}

void SubView::getBounds(float& x, float& y, float& w, float& h) const
{
    x = impl_->config.x;
    y = impl_->config.y;
    w = impl_->config.width;
    h = impl_->config.height;
}

Window* SubView::parentWindow() const
{
    return impl_->parentWindow;
}

void SubView::show()
{
    if (impl_->attached && !impl_->visible) {
        doShow();
        impl_->visible = true;
    }
}

void SubView::hide()
{
    if (impl_->attached && impl_->visible) {
        doHide();
        impl_->visible = false;
    }
}

bool SubView::isVisible() const
{
    return impl_->visible;
}

void SubView::setZOrder(int order)
{
    impl_->config.zOrder = order;
    if (impl_->attached) {
        doSetZOrder(order);
    }
}

int SubView::zOrder() const
{
    return impl_->config.zOrder;
}

void SubView::setInteractionEnabled(bool enabled)
{
    impl_->config.interactionEnabled = enabled;
    if (impl_->attached) {
        doSetInteractionEnabled(enabled);
    }
}

bool SubView::isInteractionEnabled() const
{
    return impl_->config.interactionEnabled;
}

void SubView::setHitTestCallback(HitTestCallback callback)
{
    impl_->hitTestCallback = std::move(callback);
}

HitTestResult SubView::hitTest(float x, float y) const
{
    if (impl_->hitTestCallback) {
        return impl_->hitTestCallback(x, y);
    }
    // Default: opaque everywhere
    return HitTestResult::Opaque;
}

void* SubView::nativeHandle() const
{
    if (!impl_->attached) {
        return nullptr;
    }
    return doGetNativeHandle();
}

void SubView::handleParentResize()
{
    // Re-apply bounds with current scale
    if (impl_->attached && impl_->parentWindow) {
        float scale = impl_->parentWindow->displayScale();
        doSetBounds(impl_->config.x, impl_->config.y,
                    impl_->config.width, impl_->config.height, scale);
    }
}

} // namespace mgfx

#endif // MGFX_HAS_WEBVIEW
