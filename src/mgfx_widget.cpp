#include "mgfx_widget.h"
#include "mgfx_widget_context.h"
#include "mgfx_canvas.h"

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

    // Draw background
    drawBackground(canvas);

    // TODO: Apply clipping if mClipChildren

    // Draw children (front to back)
    for (auto& child : mChildren) {
        if (!child->isHidden()) {
            if (child->isDirty()) {
                child->animate();
            }
            child->draw(canvas);
            child->setClean();
        }
    }

    // Draw foreground
    drawForeground(canvas);
}

void Container::setContext(WidgetContext* context) {
    Widget::setContext(context);

    // Propagate to children
    for (auto& child : mChildren) {
        child->setContext(context);
    }
}

} // namespace mgfx
