#include "mgfx_widget.h"
#include "mgfx_widget_context.h"
#include "mgfx_canvas.h"

#include <algorithm>

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// Modifiers
// ─────────────────────────────────────────────────────────────────────────────

Modifiers Modifiers::fromSDL(uint16_t sdlMod) {
    Modifiers mods;
    mods.shift = (sdlMod & 0x0003) != 0;  // SDL_KMOD_LSHIFT | SDL_KMOD_RSHIFT
    mods.ctrl = (sdlMod & 0x00C0) != 0;   // SDL_KMOD_LCTRL | SDL_KMOD_RCTRL
    mods.alt = (sdlMod & 0x0300) != 0;    // SDL_KMOD_LALT | SDL_KMOD_RALT
    mods.gui = (sdlMod & 0x0C00) != 0;    // SDL_KMOD_LGUI | SDL_KMOD_RGUI
    return mods;
}

// ─────────────────────────────────────────────────────────────────────────────
// Widget
// ─────────────────────────────────────────────────────────────────────────────

Widget::Widget(const Rect& bounds)
    : mBounds(bounds)
    , mTargetBounds(bounds) {
}

Widget::~Widget() = default;

void Widget::setBounds(const Rect& r) {
    if (mBounds != r) {
        mBounds = r;
        mTargetBounds = r;
        mMouseOver = false;
        onResize();
        setDirty(false);
    }
}

void Widget::setTargetBounds(const Rect& r) {
    mTargetBounds = r;
    mMouseOver = false;
}

void Widget::setBoundsAndTarget(const Rect& r) {
    if (mBounds != r || mTargetBounds != r) {
        mBounds = r;
        mTargetBounds = r;
        mMouseOver = false;
        onResize();
        setDirty(false);
    }
}

void Widget::localToWindow(float& x, float& y) const {
    // Walk up parent chain adding offsets (reverse of windowToLocal)
    // For ScrollContainers, subtract scroll offset
    const Widget* widget = this;
    while (widget) {
        Container* parent = widget->parent();
        if (parent) {
            x += parent->bounds().x();
            y += parent->bounds().y();

            // If parent is a ScrollContainer, subtract scroll offset
            if (auto* scroll = dynamic_cast<ScrollContainer*>(parent)) {
                x -= scroll->scrollX();
                y -= scroll->scrollY();
            }
        }
        widget = parent;
    }
}

void Widget::setDirty(bool triggerAction) {
    mDirty = true;

    if (triggerAction && mActionFunc) {
        mActionFunc(this);
    }
}

void Widget::setHidden(bool hidden) {
    if (mHidden != hidden) {
        mHidden = hidden;
        mMouseOver = false;
        setDirty(false);
    }
}

void Widget::setDisabled(bool disabled) {
    if (mDisabled != disabled) {
        mDisabled = disabled;
        setDirty(false);
    }
}

bool Widget::isFocused() const {
    return mContext && mContext->focusedWidget() == this;
}

bool Widget::isCaptured() const {
    return mContext && mContext->capturedWidget() == this;
}

void Widget::setCursor(CursorType type) {
    if (mContext) {
        mContext->setCursor(type);
    }
}

void Widget::requestFocus() {
    if (mContext && isFocusable()) {
        mContext->setFocus(this);
    }
}

void Widget::setContext(WidgetContext* context) {
    if (mContext != context) {
        if (mContext) {
            onDetached();
        }
        mContext = context;
        if (mContext) {
            onAttached();
        }
    }
}

void Widget::triggerAction() {
    if (mActionFunc) {
        mActionFunc(this);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Widget - Event Handlers (default implementations)
// ─────────────────────────────────────────────────────────────────────────────

bool Widget::onMouseDown(float /*x*/, float /*y*/, MouseButton /*button*/, Modifiers /*mods*/) {
    return false;
}

bool Widget::onMouseUp(float /*x*/, float /*y*/, MouseButton /*button*/, Modifiers /*mods*/) {
    return false;
}

void Widget::onMouseDrag(float /*x*/, float /*y*/, float /*dx*/, float /*dy*/, Modifiers /*mods*/) {
}

void Widget::onMouseMove(float /*x*/, float /*y*/, Modifiers /*mods*/) {
}

void Widget::onMouseEnter() {
    mMouseOver = true;
    setDirty(false);
}

void Widget::onMouseLeave() {
    mMouseOver = false;
    setDirty(false);
}

bool Widget::onMouseWheel(float /*x*/, float /*y*/, float /*deltaX*/, float /*deltaY*/, Modifiers /*mods*/) {
    return false;
}

bool Widget::onDoubleClick(float /*x*/, float /*y*/, MouseButton /*button*/, Modifiers /*mods*/) {
    return false;
}

bool Widget::onKeyDown(WidgetKey /*key*/, Modifiers /*mods*/) {
    return false;
}

bool Widget::onKeyUp(WidgetKey /*key*/, Modifiers /*mods*/) {
    return false;
}

void Widget::onTextInput(std::string_view /*text*/) {
}

bool Widget::hitTest(float x, float y) const {
    return mTargetBounds.contains(x, y);
}

// ─────────────────────────────────────────────────────────────────────────────
// Widget - Animation
// ─────────────────────────────────────────────────────────────────────────────

void Widget::startAnimation(AnimationFunc func, double durationMs) {
    mAnimationFunc = std::move(func);
    mAnimationDurationMs = durationMs;
    mAnimationStartTime = std::chrono::steady_clock::now();
    setDirty(false);
}

void Widget::stopAnimation() {
    mAnimationFunc = nullptr;
    mAnimationDurationMs = 0;
}

double Widget::animationProgress() const {
    if (!mAnimationFunc || mAnimationDurationMs <= 0) {
        return 0.0;
    }

    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration<double, std::milli>(now - mAnimationStartTime).count();
    return elapsed / mAnimationDurationMs;
}

void Widget::animate() {
    if (!mAnimationFunc) {
        return;
    }

    double progress = animationProgress();

    if (progress >= 1.0) {
        // Animation complete
        mAnimationFunc(this, 1.0);
        mAnimationFunc = nullptr;
        onAnimationEnd();

        if (mAnimationEndFunc) {
            mAnimationEndFunc(this);
        }

        setDirty(false);
    } else {
        // Animation in progress
        mAnimationFunc(this, progress);
        setDirty(false);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Widget - Accessibility
// ─────────────────────────────────────────────────────────────────────────────

#ifdef MGFX_HAS_ACCESSIBILITY
void Widget::declareAccessibility(AccessibilityContext& /*a11y*/) {
    // Default implementation does nothing
    // Subclasses override to declare their accessibility properties
}
#endif

// ─────────────────────────────────────────────────────────────────────────────
// Container
// ─────────────────────────────────────────────────────────────────────────────

Container::Container(const Rect& bounds)
    : Widget(bounds) {
}

Container::~Container() = default;

Widget* Container::addChild(std::unique_ptr<Widget> child, Tag tag) {
    if (!child) {
        return nullptr;
    }

    Widget* ptr = child.get();
    ptr->setParent(this);
    ptr->setContext(mContext);

    if (tag != kNoTag) {
        ptr->setTag(tag);
    }

    mChildren.push_back(std::move(child));
    setDirty(false);
    return ptr;
}

void Container::removeChild(Widget* child) {
    if (!child) {
        return;
    }

    auto it = std::find_if(mChildren.begin(), mChildren.end(),
        [child](const std::unique_ptr<Widget>& w) {
            return w.get() == child;
        });

    if (it != mChildren.end()) {
        (*it)->setParent(nullptr);
        (*it)->setContext(nullptr);
        mChildren.erase(it);
        setDirty(false);
    }
}

void Container::removeAllChildren() {
    for (auto& child : mChildren) {
        child->setParent(nullptr);
        child->setContext(nullptr);
    }
    mChildren.clear();
    setDirty(false);
}

Widget* Container::childAt(size_t index) {
    if (index >= mChildren.size()) {
        return nullptr;
    }
    return mChildren[index].get();
}

const Widget* Container::childAt(size_t index) const {
    if (index >= mChildren.size()) {
        return nullptr;
    }
    return mChildren[index].get();
}

Widget* Container::childWithTag(Tag tag) {
    for (auto& child : mChildren) {
        if (child->tag() == tag) {
            return child.get();
        }
    }
    return nullptr;
}

const Widget* Container::childWithTag(Tag tag) const {
    for (auto& child : mChildren) {
        if (child->tag() == tag) {
            return child.get();
        }
    }
    return nullptr;
}

void Container::layout() {
    if (mLayoutMode == LayoutMode::Manual) {
        return;
    }

    Rect contentBounds = mBounds.padded(mPadding);
    size_t numChildren = mChildren.size();

    if (numChildren == 0) {
        return;
    }

    // Calculate available space after gaps
    float totalGap = mGap * static_cast<float>(numChildren - 1);

    if (mLayoutMode == LayoutMode::FlexRow) {
        float availableWidth = contentBounds.width() - totalGap;
        float childWidth = availableWidth / static_cast<float>(numChildren);
        float x = contentBounds.left;

        for (auto& child : mChildren) {
            child->setBounds(Rect(x, contentBounds.top,
                                  x + childWidth, contentBounds.bottom));
            x += childWidth + mGap;
        }
    } else if (mLayoutMode == LayoutMode::FlexColumn) {
        float availableHeight = contentBounds.height() - totalGap;
        float childHeight = availableHeight / static_cast<float>(numChildren);
        float y = contentBounds.top;

        for (auto& child : mChildren) {
            child->setBounds(Rect(contentBounds.left, y,
                                  contentBounds.right, y + childHeight));
            y += childHeight + mGap;
        }
    }
}

void Container::setHidden(bool hidden) {
    Widget::setHidden(hidden);

    // Propagate to children
    for (auto& child : mChildren) {
        child->setHidden(hidden);
    }
}

void Container::setDisabled(bool disabled) {
    Widget::setDisabled(disabled);

    // Propagate to children
    for (auto& child : mChildren) {
        child->setDisabled(disabled);
    }
}

void Container::draw(Canvas2D& canvas) {
    if (mHidden) {
        return;
    }

    canvas.save();

    // Translate to container's local coordinate space
    canvas.translate(mBounds.x(), mBounds.y());

    // Apply clipping if enabled
    if (mClipChildren) {
        canvas.beginPath();
        canvas.rect(0, 0, mBounds.width(), mBounds.height());
        canvas.clip();
    }

    // Draw background (now in local coordinates)
    drawBackground(canvas);

    // Draw children (front to back) - children use local coordinates
    for (auto& child : mChildren) {
        if (!child->isHidden()) {
            if (child->isDirty()) {
                child->animate();
            }
            child->draw(canvas);
            child->setClean();
        }
    }

    // Draw foreground (in local coordinates)
    drawForeground(canvas);

    canvas.restore();
}

void Container::setContext(WidgetContext* context) {
    Widget::setContext(context);

    // Propagate to children
    for (auto& child : mChildren) {
        child->setContext(context);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// ScrollContainer
// ─────────────────────────────────────────────────────────────────────────────

ScrollContainer::ScrollContainer(const Rect& bounds)
    : Container(bounds) {
    // Always clip for scroll containers
    mClipChildren = true;
}

ScrollContainer::~ScrollContainer() = default;

void ScrollContainer::setScrollOffset(float x, float y) {
    float clampedX = std::clamp(x, 0.f, maxScrollX());
    float clampedY = std::clamp(y, 0.f, maxScrollY());

    if (clampedX != mScrollX || clampedY != mScrollY) {
        mScrollX = clampedX;
        mScrollY = clampedY;
        setDirty(false);
    }
}

void ScrollContainer::scrollBy(float dx, float dy) {
    setScrollOffset(mScrollX + dx, mScrollY + dy);
}

void ScrollContainer::scrollToRect(const Rect& rect) {
    // Ensure the rectangle is visible in the viewport
    float viewWidth = mBounds.width();
    float viewHeight = mBounds.height();

    float newScrollX = mScrollX;
    float newScrollY = mScrollY;

    // Horizontal
    if (rect.left < mScrollX) {
        newScrollX = rect.left;
    } else if (rect.right > mScrollX + viewWidth) {
        newScrollX = rect.right - viewWidth;
    }

    // Vertical
    if (rect.top < mScrollY) {
        newScrollY = rect.top;
    } else if (rect.bottom > mScrollY + viewHeight) {
        newScrollY = rect.bottom - viewHeight;
    }

    setScrollOffset(newScrollX, newScrollY);
}

void ScrollContainer::setContentSize(float width, float height) {
    mContentWidth = width;
    mContentHeight = height;

    // Clamp scroll offset to new bounds
    setScrollOffset(mScrollX, mScrollY);
}

void ScrollContainer::updateContentSize() {
    float maxRight = 0;
    float maxBottom = 0;

    for (auto& child : mChildren) {
        if (!child->isHidden()) {
            maxRight = std::max(maxRight, child->bounds().right);
            maxBottom = std::max(maxBottom, child->bounds().bottom);
        }
    }

    setContentSize(maxRight, maxBottom);
}

float ScrollContainer::maxScrollX() const {
    float viewWidth = mBounds.width();
    return std::max(0.f, mContentWidth - viewWidth);
}

float ScrollContainer::maxScrollY() const {
    float viewHeight = mBounds.height();
    return std::max(0.f, mContentHeight - viewHeight);
}

void ScrollContainer::draw(Canvas2D& canvas) {
    if (mHidden) {
        return;
    }

    canvas.save();

    // Translate to container's origin
    canvas.translate(mBounds.x(), mBounds.y());

    // Always clip for scroll viewport
    canvas.beginPath();
    canvas.rect(0, 0, mBounds.width(), mBounds.height());
    canvas.clip();

    // Draw background (at container origin, before scroll offset)
    drawBackground(canvas);

    // Apply scroll offset for children
    canvas.translate(-mScrollX, -mScrollY);

    // Draw children in scrolled coordinate space
    for (auto& child : mChildren) {
        if (!child->isHidden()) {
            if (child->isDirty()) {
                child->animate();
            }
            child->draw(canvas);
            child->setClean();
        }
    }

    canvas.restore();

    // Draw foreground and scrollbars (not affected by scroll offset)
    canvas.save();
    canvas.translate(mBounds.x(), mBounds.y());
    drawForeground(canvas);
    drawScrollbars(canvas);
    canvas.restore();
}

void ScrollContainer::drawScrollbars(Canvas2D& canvas) {
    float viewWidth = mBounds.width();
    float viewHeight = mBounds.height();

    // Horizontal scrollbar (if content is wider than viewport)
    if (mShowHScrollbar && mContentWidth > viewWidth) {
        float trackHeight = mScrollbarWidth;
        float trackY = viewHeight - trackHeight;

        // Draw track
        canvas.setFillStyle(mScrollbarTrackColor);
        canvas.beginPath();
        canvas.roundRect(0, trackY, viewWidth, trackHeight, trackHeight / 2);
        canvas.fill();

        // Calculate thumb size and position
        float thumbRatio = viewWidth / mContentWidth;
        float thumbWidth = std::max(thumbRatio * viewWidth, mScrollbarWidth * 2);
        float scrollRatio = (maxScrollX() > 0) ? mScrollX / maxScrollX() : 0;
        float thumbX = scrollRatio * (viewWidth - thumbWidth);

        // Draw thumb
        canvas.setFillStyle(mScrollbarThumbColor);
        canvas.beginPath();
        canvas.roundRect(thumbX, trackY, thumbWidth, trackHeight, trackHeight / 2);
        canvas.fill();
    }

    // Vertical scrollbar (if content is taller than viewport)
    if (mShowVScrollbar && mContentHeight > viewHeight) {
        float trackWidth = mScrollbarWidth;
        float trackX = viewWidth - trackWidth;
        float trackHeight = viewHeight;

        // Adjust if horizontal scrollbar is also showing
        if (mShowHScrollbar && mContentWidth > viewWidth) {
            trackHeight -= mScrollbarWidth;
        }

        // Draw track
        canvas.setFillStyle(mScrollbarTrackColor);
        canvas.beginPath();
        canvas.roundRect(trackX, 0, trackWidth, trackHeight, trackWidth / 2);
        canvas.fill();

        // Calculate thumb size and position
        float thumbRatio = viewHeight / mContentHeight;
        float thumbHeight = std::max(thumbRatio * trackHeight, mScrollbarWidth * 2);
        float scrollRatio = (maxScrollY() > 0) ? mScrollY / maxScrollY() : 0;
        float thumbY = scrollRatio * (trackHeight - thumbHeight);

        // Draw thumb
        canvas.setFillStyle(mScrollbarThumbColor);
        canvas.beginPath();
        canvas.roundRect(trackX, thumbY, trackWidth, thumbHeight, trackWidth / 2);
        canvas.fill();
    }
}

Rect ScrollContainer::horizontalScrollbarThumbRect() const {
    float viewWidth = mBounds.width();
    float viewHeight = mBounds.height();

    if (mContentWidth <= viewWidth) return Rect();

    float trackHeight = mScrollbarWidth;
    float trackY = viewHeight - trackHeight;
    float thumbRatio = viewWidth / mContentWidth;
    float thumbWidth = std::max(thumbRatio * viewWidth, mScrollbarWidth * 2);
    float scrollRatio = (maxScrollX() > 0) ? mScrollX / maxScrollX() : 0;
    float thumbX = scrollRatio * (viewWidth - thumbWidth);

    return Rect(thumbX, trackY, thumbX + thumbWidth, trackY + trackHeight);
}

Rect ScrollContainer::verticalScrollbarThumbRect() const {
    float viewWidth = mBounds.width();
    float viewHeight = mBounds.height();

    if (mContentHeight <= viewHeight) return Rect();

    float trackWidth = mScrollbarWidth;
    float trackX = viewWidth - trackWidth;
    float trackHeight = viewHeight;

    if (mShowHScrollbar && mContentWidth > viewWidth) {
        trackHeight -= mScrollbarWidth;
    }

    float thumbRatio = viewHeight / mContentHeight;
    float thumbHeight = std::max(thumbRatio * trackHeight, mScrollbarWidth * 2);
    float scrollRatio = (maxScrollY() > 0) ? mScrollY / maxScrollY() : 0;
    float thumbY = scrollRatio * (trackHeight - thumbHeight);

    return Rect(trackX, thumbY, trackX + trackWidth, thumbY + thumbHeight);
}

bool ScrollContainer::hitTestHScrollbar(float x, float y) const {
    float viewWidth = mBounds.width();
    float viewHeight = mBounds.height();

    if (!mShowHScrollbar || mContentWidth <= viewWidth) return false;

    // Check if in scrollbar track area
    float trackY = viewHeight - mScrollbarWidth;
    return y >= trackY && y < viewHeight && x >= 0 && x < viewWidth;
}

bool ScrollContainer::hitTestVScrollbar(float x, float y) const {
    float viewWidth = mBounds.width();
    float viewHeight = mBounds.height();

    if (!mShowVScrollbar || mContentHeight <= viewHeight) return false;

    // Check if in scrollbar track area
    float trackX = viewWidth - mScrollbarWidth;
    float trackHeight = viewHeight;
    if (mShowHScrollbar && mContentWidth > viewWidth) {
        trackHeight -= mScrollbarWidth;
    }

    return x >= trackX && x < viewWidth && y >= 0 && y < trackHeight;
}

bool ScrollContainer::onMouseWheel(float /*x*/, float /*y*/, float dx, float dy, Modifiers /*mods*/) {
    // Invert direction for natural scrolling and apply speed multiplier
    scrollBy(-dx * mScrollSpeed, -dy * mScrollSpeed);
    return true;  // Always consume wheel events
}

bool ScrollContainer::onMouseDown(float x, float y, MouseButton button, Modifiers mods) {
    if (button != MouseButton::Left) {
        return false;
    }

    // Convert to local coordinates (x, y are in parent-local space)
    float localX = x - mBounds.x();
    float localY = y - mBounds.y();

    // Check if clicking on scrollbar
    if (hitTestHScrollbar(localX, localY)) {
        mDraggingHScrollbar = true;
        mScrollbarDragStart = localX;
        return true;  // Consume the event
    }

    if (hitTestVScrollbar(localX, localY)) {
        mDraggingVScrollbar = true;
        mScrollbarDragStart = localY;
        return true;  // Consume the event
    }

    // Set up for drag-to-scroll on content area
    if (mDragToScroll) {
        mDragging = true;
    }

    (void)mods;
    return false;  // Don't consume, let children handle if needed
}

bool ScrollContainer::onMouseUp(float /*x*/, float /*y*/, MouseButton button, Modifiers /*mods*/) {
    if (button == MouseButton::Left) {
        mDragging = false;
        mDraggingHScrollbar = false;
        mDraggingVScrollbar = false;
    }
    return false;
}

void ScrollContainer::onMouseDrag(float x, float y, float dx, float dy, Modifiers /*mods*/) {
    if (mDraggingHScrollbar) {
        // Convert to local coordinates
        float localX = x - mBounds.x();
        float viewWidth = mBounds.width();
        float thumbRatio = viewWidth / mContentWidth;
        float thumbWidth = std::max(thumbRatio * viewWidth, mScrollbarWidth * 2);
        float trackWidth = viewWidth - thumbWidth;

        if (trackWidth > 0) {
            // Calculate new scroll position based on thumb position
            float thumbX = localX - thumbWidth / 2;  // Center thumb on cursor
            float scrollRatio = std::clamp(thumbX / trackWidth, 0.f, 1.f);
            setScrollOffset(scrollRatio * maxScrollX(), mScrollY);
        }
        return;
    }

    if (mDraggingVScrollbar) {
        // Convert to local coordinates
        float localY = y - mBounds.y();
        float viewHeight = mBounds.height();
        float trackHeight = viewHeight;
        if (mShowHScrollbar && mContentWidth > mBounds.width()) {
            trackHeight -= mScrollbarWidth;
        }

        float thumbRatio = viewHeight / mContentHeight;
        float thumbHeight = std::max(thumbRatio * trackHeight, mScrollbarWidth * 2);
        float availableTrack = trackHeight - thumbHeight;

        if (availableTrack > 0) {
            // Calculate new scroll position based on thumb position
            float thumbY = localY - thumbHeight / 2;  // Center thumb on cursor
            float scrollRatio = std::clamp(thumbY / availableTrack, 0.f, 1.f);
            setScrollOffset(mScrollX, scrollRatio * maxScrollY());
        }
        return;
    }

    if (mDragging && mDragToScroll) {
        // Drag moves content opposite to drag direction
        scrollBy(-dx, -dy);
    }
}

} // namespace mgfx
