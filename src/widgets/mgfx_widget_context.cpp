#include "mgfx_widget_context.h"
#include "mgfx_controls.h"
#include "mgfx_canvas.h"
#include "mgfx_window.h"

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
        // Check if point is within container bounds (skip for root which may have zero bounds)
        bool isRoot = (widget->parent() == nullptr);
        if (!isRoot && !widget->hitTest(x, y)) {
            return nullptr;
        }

        // Translate to container's local coordinate space
        float localX = x - widget->bounds().x();
        float localY = y - widget->bounds().y();

        // If this is a ScrollContainer, add scroll offset to get content coordinates
        if (auto* scroll = dynamic_cast<ScrollContainer*>(container)) {
            localX += scroll->scrollX();
            localY += scroll->scrollY();
        }

        // Check children with local coordinates
        for (auto it = container->childCount(); it > 0; --it) {
            auto* child = container->childAt(it - 1);
            if (auto* hit = widgetAtPointRecursive(child, localX, localY)) {
                return hit;
            }
        }

        // Point is in container but not in any child - return container
        return widget;
    }

    // Non-container widget: check hit test with original coordinates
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

        // Scroll into view if inside a ScrollContainer
        scrollWidgetIntoView(mFocusedWidget);
    }
}

void WidgetContext::scrollWidgetIntoView(Widget* widget) {
    if (!widget) return;

    // Walk up parents to find a ScrollContainer
    Container* parent = widget->parent();
    while (parent) {
        if (auto* scroll = dynamic_cast<ScrollContainer*>(parent)) {
            // Widget bounds are in scroll container's content space
            scroll->scrollToRect(widget->bounds());
            scroll->setDirty(false);
            break;  // Only scroll the immediate scroll container ancestor
        }
        parent = parent->parent();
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
        optimizeDirtyRects();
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
    if (!mRoot || mDirtyRects.empty()) return;
    // Clip once so overlapping damage never draws translucent children twice.
    Path2D damage;
    for (const auto& r : mDirtyRects)
        damage.rect(r.x(), r.y(), r.width(), r.height());
    canvas.save();
    canvas.clip(damage);
    for (const auto& r : mDirtyRects)
        canvas.clearRect(r.x(), r.y(), r.width(), r.height());
    drawAll(canvas);
    canvas.restore();
}

void WidgetContext::drawAll(Canvas2D& canvas) {
    // Animations and draw callbacks can invalidate the next frame.
    clearDirty();
    if (mRoot) mRoot->draw(canvas);
}

// ─────────────────────────────────────────────────────────────────────────────
// Coordinate Conversion
// ─────────────────────────────────────────────────────────────────────────────

namespace {

// Convert window coordinates to widget's parent-local coordinates
// by walking up the parent chain and subtracting each container's offset
// (and adding scroll offset for ScrollContainers).
void windowToLocal(Widget* widget, float& x, float& y) {
    if (!widget) return;

    // Collect parents from widget to root
    std::vector<Container*> parents;
    Container* parent = widget->parent();
    while (parent) {
        parents.push_back(parent);
        parent = parent->parent();
    }

    // Apply transformations from root to widget (reverse order)
    for (auto it = parents.rbegin(); it != parents.rend(); ++it) {
        x -= (*it)->bounds().x();
        y -= (*it)->bounds().y();

        // If parent is a ScrollContainer, add scroll offset
        if (auto* scroll = dynamic_cast<ScrollContainer*>(*it)) {
            x += scroll->scrollX();
            y += scroll->scrollY();
        }
    }
}

} // anonymous namespace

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
    // Another button doesn't end or take over a drag
    if (mMouseButtonDown && mCapturedWidget && button != mPressedButton) {
        float localX = x, localY = y;
        windowToLocal(mCapturedWidget, localX, localY);
        return mCapturedWidget->onMouseDown(localX, localY, button, mods);
    }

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

        // Convert to widget-local coordinates
        float localX = x, localY = y;
        windowToLocal(target, localX, localY);

        return target->onMouseDown(localX, localY, button, mods);
    }

    return false;
}

bool WidgetContext::dispatchMouseUp(float x, float y, MouseButton button, Modifiers mods) {
    if (mMouseButtonDown && mCapturedWidget && button != mPressedButton) {
        float localX = x, localY = y;
        windowToLocal(mCapturedWidget, localX, localY);
        return mCapturedWidget->onMouseUp(localX, localY, button, mods);
    }

    mMouseButtonDown = false;

    bool handled = false;

    if (mCapturedWidget) {
        // Convert to widget-local coordinates
        float localX = x, localY = y;
        windowToLocal(mCapturedWidget, localX, localY);

        handled = mCapturedWidget->onMouseUp(localX, localY, button, mods);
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
        // Dragging - convert to widget-local coordinates
        float localX = x, localY = y;
        windowToLocal(mCapturedWidget, localX, localY);
        mCapturedWidget->onMouseDrag(localX, localY, dx, dy, mods);
    } else {
        // Moving (not dragging)
        updateMouseOver(x, y);

        if (mMouseOverWidget) {
            // Convert to widget-local coordinates
            float localX = x, localY = y;
            windowToLocal(mMouseOverWidget, localX, localY);
            mMouseOverWidget->onMouseMove(localX, localY, mods);
        }
    }
}

bool WidgetContext::dispatchMouseWheel(float x, float y, float dx, float dy, Modifiers mods) {
    // First try captured widget
    if (mCapturedWidget) {
        float localX = x, localY = y;
        windowToLocal(mCapturedWidget, localX, localY);
        if (mCapturedWidget->onMouseWheel(localX, localY, dx, dy, mods)) {
            return true;
        }
    }

    // Then try widget under cursor
    Widget* target = widgetAtPoint(x, y);
    if (target && target != mCapturedWidget) {
        float localX = x, localY = y;
        windowToLocal(target, localX, localY);
        return target->onMouseWheel(localX, localY, dx, dy, mods);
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

void WidgetContext::setParameterProvider(ParameterProvider provider) {
    mParameterProvider = std::move(provider);
}

IParameter* WidgetContext::parameterForIndex(int paramIdx) const {
    if (mParameterProvider) {
        return mParameterProvider(paramIdx);
    }
    return nullptr;
}

void WidgetContext::setParameter(int paramIdx, double normalizedValue) {
    forEachWidget([paramIdx, normalizedValue](Widget* widget) {
        if (auto* pw = dynamic_cast<ParameterWidget*>(widget)) {
            for (int i = 0; i < pw->numValues(); ++i) {
                if (pw->paramIndex(i) == paramIdx) {
                    pw->setValueFromHost(normalizedValue, i);
                }
            }
        }
    });
}

void WidgetContext::syncPeers(Widget* source, int paramIdx, double normalizedValue) {
    forEachWidget([source, paramIdx, normalizedValue](Widget* widget) {
        if (widget == source) return;
        if (auto* pw = dynamic_cast<ParameterWidget*>(widget)) {
            for (int i = 0; i < pw->numValues(); ++i) {
                if (pw->paramIndex(i) == paramIdx) {
                    pw->setValueFromHost(normalizedValue, i);
                }
            }
        }
    });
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

} // namespace mgfx
