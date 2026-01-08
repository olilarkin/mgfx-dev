#include "mgfx_widget_context.h"
#include "mgfx_canvas.h"
#include "mgfx_window.h"

#ifdef MGFX_HAS_ACCESSIBILITY
#include "mgfx_accessibility.h"
#endif

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// WidgetContext
// ─────────────────────────────────────────────────────────────────────────────

WidgetContext::WidgetContext(Window* window)
    : mWindow(window) {
    // Create root container covering the entire window
    // Bounds will be set when we know the window size
    mRoot = std::make_unique<Container>(Rect(0, 0, 0, 0));
    mRoot->setContext(this);
}

WidgetContext::~WidgetContext() = default;

// ─────────────────────────────────────────────────────────────────────────────
// Widget Lookup
// ─────────────────────────────────────────────────────────────────────────────

Widget* WidgetContext::widgetWithTag(Widget::Tag tag) {
    return widgetWithTagRecursive(mRoot.get(), tag);
}

Widget* WidgetContext::widgetWithTagRecursive(Widget* widget, Widget::Tag tag) {
    if (!widget) return nullptr;

    if (widget->tag() == tag) {
        return widget;
    }

    if (auto* container = dynamic_cast<Container*>(widget)) {
        for (size_t i = 0; i < container->childCount(); ++i) {
            if (auto* found = widgetWithTagRecursive(container->childAt(i), tag)) {
                return found;
            }
        }
    }

    return nullptr;
}

Widget* WidgetContext::widgetWithName(std::string_view name) {
    return widgetWithNameRecursive(mRoot.get(), name);
}

Widget* WidgetContext::widgetWithNameRecursive(Widget* widget, std::string_view name) {
    if (!widget) return nullptr;

    if (!name.empty() && widget->name() == name) {
        return widget;
    }

    if (auto* container = dynamic_cast<Container*>(widget)) {
        for (size_t i = 0; i < container->childCount(); ++i) {
            if (auto* found = widgetWithNameRecursive(container->childAt(i), name)) {
                return found;
            }
        }
    }

    return nullptr;
}

Widget* WidgetContext::widgetAtPoint(float x, float y) {
    return widgetAtPointRecursive(mRoot.get(), x, y);
}

Widget* WidgetContext::widgetAtPointRecursive(Widget* widget, float x, float y) {
    if (!widget || widget->isHidden()) {
        return nullptr;
    }

    // Check children in reverse order (front to back for hit testing)
    if (auto* container = dynamic_cast<Container*>(widget)) {
        for (auto it = container->childCount(); it > 0; --it) {
            auto* child = container->childAt(it - 1);
            if (auto* hit = widgetAtPointRecursive(child, x, y)) {
                return hit;
            }
        }
    }

    // Check this widget
    if (widget->hitTest(x, y)) {
        return widget;
    }

    return nullptr;
}

// ─────────────────────────────────────────────────────────────────────────────
// Focus Management
// ─────────────────────────────────────────────────────────────────────────────

void WidgetContext::setFocus(Widget* widget) {
    if (mFocusedWidget == widget) {
        return;
    }

    // Notify old widget
    if (mFocusedWidget) {
        mFocusedWidget->onFocusLost();
        mFocusedWidget->setDirty(false);
    }

    mFocusedWidget = widget;

    // Notify new widget
    if (mFocusedWidget) {
        mFocusedWidget->onFocusGained();
        mFocusedWidget->setDirty(false);
    }
}

void WidgetContext::collectFocusableWidgets(Widget* widget, std::vector<Widget*>& focusable) {
    if (!widget || widget->isHidden() || widget->isDisabled()) {
        return;
    }

    if (widget->isFocusable()) {
        focusable.push_back(widget);
    }

    if (auto* container = dynamic_cast<Container*>(widget)) {
        for (size_t i = 0; i < container->childCount(); ++i) {
            collectFocusableWidgets(container->childAt(i), focusable);
        }
    }
}

void WidgetContext::focusNext() {
    std::vector<Widget*> focusable;
    collectFocusableWidgets(mRoot.get(), focusable);

    if (focusable.empty()) {
        return;
    }

    if (!mFocusedWidget) {
        setFocus(focusable.front());
        return;
    }

    // Find current position and move to next
    auto it = std::find(focusable.begin(), focusable.end(), mFocusedWidget);
    if (it != focusable.end()) {
        ++it;
        if (it == focusable.end()) {
            it = focusable.begin(); // Wrap around
        }
        setFocus(*it);
    } else {
        setFocus(focusable.front());
    }
}

void WidgetContext::focusPrevious() {
    std::vector<Widget*> focusable;
    collectFocusableWidgets(mRoot.get(), focusable);

    if (focusable.empty()) {
        return;
    }

    if (!mFocusedWidget) {
        setFocus(focusable.back());
        return;
    }

    // Find current position and move to previous
    auto it = std::find(focusable.begin(), focusable.end(), mFocusedWidget);
    if (it != focusable.end()) {
        if (it == focusable.begin()) {
            it = focusable.end(); // Wrap around
        }
        --it;
        setFocus(*it);
    } else {
        setFocus(focusable.back());
    }
}

void WidgetContext::setWindowFocused(bool focused) {
    mWindowFocused = focused;

    if (!focused && mFocusedWidget) {
        mFocusedWidget->onFocusLost();
    } else if (focused && mFocusedWidget) {
        mFocusedWidget->onFocusGained();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Mouse Capture
// ─────────────────────────────────────────────────────────────────────────────

void WidgetContext::setCapture(Widget* widget) {
    mCapturedWidget = widget;
}

// ─────────────────────────────────────────────────────────────────────────────
// Cursor
// ─────────────────────────────────────────────────────────────────────────────

void WidgetContext::setCursor(CursorType type) {
    if (mWindow) {
        mWindow->setCursor(type);
    }
}

void WidgetContext::resetCursor() {
    setCursor(CursorType::Arrow);
}

// ─────────────────────────────────────────────────────────────────────────────
// Dirty Rectangle Management
// ─────────────────────────────────────────────────────────────────────────────

void WidgetContext::markDirty(const Rect& area) {
    if (!area.isEmpty()) {
        mDirtyRects.push_back(area);
    }
}

void WidgetContext::markAllDirty() {
    mDirtyRects.clear();
    mDirtyRects.push_back(mRoot->bounds());
}

void WidgetContext::optimizeDirtyRects() {
    if (mDirtyRects.size() < 2) {
        return;
    }

    // Simple optimization: merge into bounding box if many small rects
    // A more sophisticated algorithm would merge overlapping rectangles
    if (mDirtyRects.size() > 10) {
        Rect combined = mDirtyRects[0];
        for (size_t i = 1; i < mDirtyRects.size(); ++i) {
            combined = combined.united(mDirtyRects[i]);
        }
        mDirtyRects.clear();
        mDirtyRects.push_back(combined);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Rendering
// ─────────────────────────────────────────────────────────────────────────────

void WidgetContext::draw(Canvas2D& canvas) {
    // For now, just draw everything
    // TODO: Implement proper dirty rect rendering
    drawAll(canvas);
}

void WidgetContext::drawAll(Canvas2D& canvas) {
    if (mRoot) {
        mRoot->draw(canvas);
    }
    clearDirty();
}

// ─────────────────────────────────────────────────────────────────────────────
// Event Dispatch
// ─────────────────────────────────────────────────────────────────────────────

void WidgetContext::updateMouseOver(float x, float y) {
    Widget* newMouseOver = widgetAtPoint(x, y);

    if (newMouseOver != mMouseOverWidget) {
        if (mMouseOverWidget) {
            mMouseOverWidget->onMouseLeave();
        }
        mMouseOverWidget = newMouseOver;
        if (mMouseOverWidget) {
            mMouseOverWidget->onMouseEnter();
        } else if (!mCapturedWidget) {
            // Mouse left all widgets and no capture - reset cursor
            resetCursor();
        }
    }
}

bool WidgetContext::dispatchMouseDown(float x, float y, MouseButton button, Modifiers mods) {
    mLastMouseX = x;
    mLastMouseY = y;
    mMouseButtonDown = true;
    mPressedButton = button;

    Widget* target = widgetAtPoint(x, y);

    if (target) {
        // Set capture so this widget receives all mouse events until release
        setCapture(target);

        // Focus on click (unless disabled)
        if (target->isFocusable()) {
            setFocus(target);
        }

        return target->onMouseDown(x, y, button, mods);
    }

    return false;
}

bool WidgetContext::dispatchMouseUp(float x, float y, MouseButton button, Modifiers mods) {
    mMouseButtonDown = false;

    bool handled = false;

    if (mCapturedWidget) {
        handled = mCapturedWidget->onMouseUp(x, y, button, mods);
        releaseCapture();
    }

    // Update mouse-over state after release
    updateMouseOver(x, y);

    return handled;
}

void WidgetContext::dispatchMouseMove(float x, float y, Modifiers mods) {
    float dx = x - mLastMouseX;
    float dy = y - mLastMouseY;
    mLastMouseX = x;
    mLastMouseY = y;

    if (mMouseButtonDown && mCapturedWidget) {
        // Dragging
        mCapturedWidget->onMouseDrag(x, y, dx, dy, mods);
    } else {
        // Moving (not dragging)
        updateMouseOver(x, y);

        if (mMouseOverWidget) {
            mMouseOverWidget->onMouseMove(x, y, mods);
        }
    }
}

bool WidgetContext::dispatchMouseWheel(float x, float y, float dx, float dy, Modifiers mods) {
    // First try captured widget
    if (mCapturedWidget) {
        if (mCapturedWidget->onMouseWheel(x, y, dx, dy, mods)) {
            return true;
        }
    }

    // Then try widget under cursor
    Widget* target = widgetAtPoint(x, y);
    if (target && target != mCapturedWidget) {
        return target->onMouseWheel(x, y, dx, dy, mods);
    }

    return false;
}

bool WidgetContext::dispatchKeyDown(WidgetKey key, Modifiers mods) {
    // Handle Tab for focus navigation
    if (key == WidgetKey::Tab) {
        if (mods.shift) {
            focusPrevious();
        } else {
            focusNext();
        }
        return true;
    }

    // Send to focused widget
    if (mFocusedWidget) {
        return mFocusedWidget->onKeyDown(key, mods);
    }

    return false;
}

bool WidgetContext::dispatchKeyUp(WidgetKey key, Modifiers mods) {
    if (mFocusedWidget) {
        return mFocusedWidget->onKeyUp(key, mods);
    }
    return false;
}

void WidgetContext::dispatchTextInput(std::string_view text) {
    if (mFocusedWidget) {
        mFocusedWidget->onTextInput(text);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Parameter Binding
// ─────────────────────────────────────────────────────────────────────────────

void WidgetContext::setParameter(int /*paramIdx*/, double /*normalizedValue*/) {
    // Will be fully implemented when ParameterWidget is added
    // For now, this is a placeholder
}

void WidgetContext::syncPeers(Widget* /*source*/, int /*paramIdx*/, double /*normalizedValue*/) {
    // Will be fully implemented when ParameterWidget is added
}

// ─────────────────────────────────────────────────────────────────────────────
// Thread-Safe Updates
// ─────────────────────────────────────────────────────────────────────────────

void WidgetContext::postToUI(std::function<void()> func) {
    std::lock_guard<std::mutex> lock(mPostedMutex);
    mPostedUpdates.push(std::move(func));
}

void WidgetContext::processPostedUpdates() {
    std::queue<std::function<void()>> updates;

    {
        std::lock_guard<std::mutex> lock(mPostedMutex);
        std::swap(updates, mPostedUpdates);
    }

    while (!updates.empty()) {
        updates.front()();
        updates.pop();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Accessibility
// ─────────────────────────────────────────────────────────────────────────────

#ifdef MGFX_HAS_ACCESSIBILITY
void WidgetContext::updateAccessibilityTree() {
    if (!mAccessibility) {
        return;
    }

    mAccessibility->beginUpdate();

    // Walk the widget tree and declare accessibility nodes
    forEachWidget([this](Widget* widget) {
        if (!widget->isHidden()) {
            widget->declareAccessibility(*mAccessibility);
        }
    });

    mAccessibility->endUpdate();
}
#endif

} // namespace mgfx
