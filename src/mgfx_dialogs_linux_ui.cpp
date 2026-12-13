/**
 * @file mgfx_dialogs_linux_ui.cpp
 * @brief Popup menus and message boxes on Linux, drawn by MGFX
 *
 * Neither GTK nor the desktop portal can attach a menu to an SDL window (on
 * Wayland a popup needs a parent surface from the same client), so each menu
 * level is an SDL popup window (an xdg_popup on Wayland, an override-redirect
 * window on X11) painted with Skia on the CPU. The message box, used where
 * there is nothing better, is a modal SDL window painted the same way.
 *
 * Both run their own event loop until the user is done, like TrackPopupMenu
 * and MessageBox on Windows; events that aren't theirs are put back.
 */

#include "mgfx_dialogs_linux.h"
#include "mgfx_fonts.h"
#include "mgfx_popup_menu.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMetrics.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "include/core/SkSurface.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace mgfx::dialogs::detail {

namespace {

// Layout, in logical pixels
constexpr float kPad = 4;          // around the items
constexpr float kItemHeight = 24;
constexpr float kSeparatorHeight = 9;
constexpr float kTitleHeight = 22;
constexpr float kCheckWidth = 24;  // left column for check marks
constexpr float kArrowWidth = 18;  // right column for submenu arrows
constexpr float kTextRight = 16;
constexpr float kMinWidth = 140;
constexpr float kFontSize = 14;
constexpr float kTitleFontSize = 11;
constexpr float kDragThreshold = 4;  // pointer travel that makes a release a choice

// Colors
constexpr SkColor kBackground = SkColorSetRGB(43, 43, 46);
constexpr SkColor kBorder = SkColorSetRGB(70, 70, 76);
constexpr SkColor kText = SkColorSetRGB(235, 235, 238);
constexpr SkColor kDisabledText = SkColorSetRGB(120, 120, 126);
constexpr SkColor kTitleText = SkColorSetRGB(150, 150, 156);
constexpr SkColor kHighlight = SkColorSetRGB(53, 116, 220);
constexpr SkColor kSeparator = SkColorSetRGB(70, 70, 76);

std::string itemLabel(const PopupMenu& menu, int index) {
    const MenuItem& item = menu.items()[static_cast<size_t>(index)];
    if (menu.prefix() == MenuPrefix::None || item.isSeparator() || item.isTitle()) return item.text;
    const char* format = menu.prefix() == MenuPrefix::ZeroPad1 ? "%02d " :
                         menu.prefix() == MenuPrefix::ZeroPad2 ? "%03d " : "%d ";
    char prefix[16];
    std::snprintf(prefix, sizeof(prefix), format, index + 1);
    return prefix + item.text;
}

// Items the pointer and arrow keys can land on
bool isHoverable(const MenuItem& item) {
    return !item.isSeparator() && !item.isTitle() && !item.isDisabled();
}

SkFont uiFont(float size, bool bold = false) {
    auto fontMgr = mgfx::getFontManager();
    SkFont font(fontMgr->matchFamilyStyle(nullptr, bold ? SkFontStyle::Bold() : SkFontStyle::Normal()), size);
    font.setSubpixel(true);
    return font;
}

// Paints a window with Skia on the CPU, in logical units
void paintWindow(SDL_Window* window, float logicalWidth, const std::function<void(SkCanvas*)>& draw) {
    SDL_Surface* target = SDL_GetWindowSurface(window);
    if (!target || target->w <= 0 || target->h <= 0) return;
    const float scale = static_cast<float>(target->w) / logicalWidth;

    // Draw into a known format, then let SDL convert to the window's
    SDL_Surface* pixels = SDL_CreateSurface(target->w, target->h, SDL_PIXELFORMAT_ARGB8888);
    if (!pixels) return;
    SkImageInfo info = SkImageInfo::Make(pixels->w, pixels->h, kBGRA_8888_SkColorType, kPremul_SkAlphaType);
    if (auto surface = SkSurfaces::WrapPixels(info, pixels->pixels, static_cast<size_t>(pixels->pitch))) {
        SkCanvas* canvas = surface->getCanvas();
        canvas->scale(scale, scale);
        draw(canvas);
    }
    SDL_BlitSurface(pixels, nullptr, target, nullptr);
    SDL_DestroySurface(pixels);
    SDL_UpdateWindowSurface(window);
}

// Events a modal loop took off the queue but that belong to the app, put back
// when the loop ends. SDL frees the strings some events point to (text input,
// drops, clipboard MIME types) at its next pump, so those are copied here, and
// the copies live until the next loop puts its own events back, by which time
// the app has handled these. (A loop run while some are still queued copies
// them before they go.)
class DeferredEvents {
public:
    void add(SDL_Event event) {
        switch (event.type) {
        case SDL_EVENT_TEXT_EDITING: event.edit.text = copy(event.edit.text); break;
        case SDL_EVENT_TEXT_INPUT: event.text.text = copy(event.text.text); break;
        case SDL_EVENT_TEXT_EDITING_CANDIDATES:
            event.edit_candidates.candidates =
                copy(event.edit_candidates.candidates, event.edit_candidates.num_candidates);
            break;
        case SDL_EVENT_DROP_BEGIN:
        case SDL_EVENT_DROP_FILE:
        case SDL_EVENT_DROP_TEXT:
        case SDL_EVENT_DROP_COMPLETE:
        case SDL_EVENT_DROP_POSITION:
            event.drop.source = copy(event.drop.source);
            event.drop.data = copy(event.drop.data);
            break;
        case SDL_EVENT_CLIPBOARD_UPDATE:
            event.clipboard.mime_types = const_cast<const char**>(
                copy(event.clipboard.mime_types, event.clipboard.num_mime_types));
            break;
        default: break;
        }
        events_.push_back(event);
    }

    void replay() {
        for (auto& event : events_) SDL_PushEvent(&event);
        events_.clear();
        // Free the previous loop's copies, keep these until the next loop
        static Storage replayed;
        replayed = std::move(storage_);
    }

private:
    struct Storage {
        std::vector<std::unique_ptr<std::string>> strings;
        std::vector<std::unique_ptr<std::vector<const char*>>> lists;
    };

    const char* copy(const char* text) {
        if (!text) return nullptr;
        storage_.strings.push_back(std::make_unique<std::string>(text));
        return storage_.strings.back()->c_str();
    }

    const char* const* copy(const char* const* list, int count) {
        if (!list) return nullptr;
        auto copied = std::make_unique<std::vector<const char*>>();
        for (int i = 0; i < count; ++i) copied->push_back(copy(list[i]));
        copied->push_back(nullptr);
        storage_.lists.push_back(std::move(copied));
        return storage_.lists.back()->data();
    }

    std::vector<SDL_Event> events_;
    Storage storage_;
};

float baselineFor(const SkFont& font, float top, float height) {
    SkFontMetrics m;
    font.getMetrics(&m);
    return top + (height - (m.fDescent - m.fAscent)) / 2 - m.fAscent;
}

struct Level {
    PopupMenu* menu = nullptr;
    SDL_Window* window = nullptr;
    SDL_WindowID id = 0;
    float width = 0, height = 0;
    std::vector<float> rowTop, rowHeight;
    int hover = -1;
};

class MenuRun {
public:
    MenuRun(SDL_Window* parent, PopupMenu& root)
        : parent_(parent), root_(root), font_(uiFont(kFontSize)), titleFont_(uiFont(kTitleFontSize, true)) {}

    ~MenuRun() {
        while (!levels_.empty()) closeLevel();
    }

    MenuSelection run(const Rect& anchor, bool preferBelow) {
        Level level = layout(root_);
        const float x = anchor.x;
        const float y = preferBelow ? anchor.y + anchor.height : anchor.y - level.height;
        if (!openLevel(std::move(level), parent_, x, y)) return {};

        SDL_GetGlobalMouseState(&startX_, &startY_);
        DeferredEvents deferred;
        while (!done_) {
            SDL_Event event;
            if (SDL_WaitEventTimeout(&event, 50)) {
                if (!handle(event)) deferred.add(event);
            }
            checkFocus();
        }
        while (!levels_.empty()) closeLevel();
        // Everything that wasn't the menu's goes back to the app
        deferred.replay();
        return result_;
    }

private:
    Level layout(PopupMenu& menu) {
        Level level;
        level.menu = &menu;
        bool anySubmenu = false;
        float textWidth = 0;
        float y = kPad;
        const auto& items = menu.items();
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            const MenuItem& item = items[static_cast<size_t>(i)];
            float h = item.isSeparator() ? kSeparatorHeight : item.isTitle() ? kTitleHeight : kItemHeight;
            level.rowTop.push_back(y);
            level.rowHeight.push_back(h);
            y += h;
            if (!item.isSeparator()) {
                const std::string label = itemLabel(menu, i);
                const SkFont& f = item.isTitle() ? titleFont_ : font_;
                textWidth = std::max(textWidth, f.measureText(label.data(), label.size(), SkTextEncoding::kUTF8));
            }
            anySubmenu = anySubmenu || item.hasSubmenu();
        }
        level.width = std::ceil(std::max(kMinWidth, kPad * 2 + kCheckWidth + textWidth + kTextRight +
                                                        (anySubmenu ? kArrowWidth : 0)));
        level.height = std::ceil(std::max(y + kPad, kPad * 2 + kItemHeight));
        return level;
    }

    bool openLevel(Level level, SDL_Window* parentWindow, float x, float y) {
        if (!parentWindow) return false;
        level.window = SDL_CreatePopupWindow(parentWindow, static_cast<int>(std::lround(x)),
                                             static_cast<int>(std::lround(y)),
                                             static_cast<int>(level.width), static_cast<int>(level.height),
                                             SDL_WINDOW_POPUP_MENU | SDL_WINDOW_HIGH_PIXEL_DENSITY);
        if (!level.window) {
            SDL_Log("PopupMenu: %s", SDL_GetError());
            return false;
        }
        level.id = SDL_GetWindowID(level.window);
        levels_.push_back(std::move(level));
        render(levels_.back());
        return true;
    }

    void closeLevel() {
        SDL_DestroyWindow(levels_.back().window);
        levels_.pop_back();
        if (!levels_.empty()) render(levels_.back());
    }

    Level* levelFor(SDL_WindowID id) {
        for (auto& level : levels_) {
            if (level.id == id) return &level;
        }
        return nullptr;
    }

    size_t depthOf(const Level& level) const {
        return static_cast<size_t>(&level - levels_.data());
    }

    int rowAt(const Level& level, float y) const {
        for (size_t i = 0; i < level.rowTop.size(); ++i) {
            if (y >= level.rowTop[i] && y < level.rowTop[i] + level.rowHeight[i]) return static_cast<int>(i);
        }
        return -1;
    }

    const MenuItem& item(const Level& level, int row) const {
        return level.menu->items()[static_cast<size_t>(row)];
    }

    // Hover a row of a level; opens its submenu, closes deeper menus that aren't it
    void setHover(size_t depth, int row) {
        Level& level = levels_[depth];
        if (row >= 0 && !isHoverable(item(level, row))) row = -1;
        const bool childIsThisSubmenu = depth + 1 < levels_.size() && row >= 0 &&
                                        levels_[depth + 1].menu == item(level, row).submenu.get();
        if (!childIsThisSubmenu) {
            while (levels_.size() > depth + 1) closeLevel();
        }
        if (level.hover != row) {
            level.hover = row;
            render(level);
        }
        if (row >= 0 && item(level, row).hasSubmenu() && !childIsThisSubmenu) {
            openSubmenu(depth, row);
        }
    }

    void openSubmenu(size_t depth, int row) {
        Level child = layout(*item(levels_[depth], row).submenu);
        const Level& level = levels_[depth];
        openLevel(std::move(child), level.window, level.width - 3, level.rowTop[static_cast<size_t>(row)] - kPad);
    }

    void choose(const Level& level, int row) {
        result_.menu = level.menu;
        result_.index = row;
        result_.tag = item(level, row).tag;
        level.menu->setChosenItemIdx(row);
        done_ = true;
    }

    void cancel() { done_ = true; }

    // Enter, Space, a click or a release on a row
    void activate(size_t depth, int row) {
        if (row < 0) return;
        const MenuItem& it = item(levels_[depth], row);
        if (it.hasSubmenu()) {
            setHover(depth, row);
            if (depth + 1 < levels_.size()) moveHover(depth + 1, +1);
        } else if (it.isSelectable()) {
            choose(levels_[depth], row);
        }
    }

    void moveHover(size_t depth, int direction) {
        Level& level = levels_[depth];
        const int count = static_cast<int>(level.menu->items().size());
        int row = level.hover;
        for (int step = 0; step < count; ++step) {
            row = row < 0 ? (direction > 0 ? 0 : count - 1) : (row + direction + count) % count;
            if (isHoverable(item(level, row))) {
                // Moving with keys selects the row without opening its submenu
                while (levels_.size() > depth + 1) closeLevel();
                level.hover = row;
                render(level);
                return;
            }
        }
    }

    bool isOurWindow(SDL_Window* window) const {
        if (!window) return false;
        if (window == parent_) return true;
        for (const auto& level : levels_) {
            if (level.window == window) return true;
        }
        return false;
    }

    // Another application took the keyboard: X11 doesn't tell popups about clicks elsewhere
    void checkFocus() {
        if (isOurWindow(SDL_GetKeyboardFocus())) {
            focusLostAt_ = 0;
            return;
        }
        const Uint64 now = SDL_GetTicks();
        if (!focusLostAt_) focusLostAt_ = now;
        else if (now - focusLostAt_ > 200) cancel();  // allow for focus moving between our windows
    }

    // Returns false for events that aren't the menu's
    bool handle(const SDL_Event& event) {
        switch (event.type) {
            case SDL_EVENT_MOUSE_MOTION: {
                Level* level = levelFor(event.motion.windowID);
                if (event.motion.state) {
                    float gx = 0, gy = 0;
                    SDL_GetGlobalMouseState(&gx, &gy);
                    if (std::hypot(gx - startX_, gy - startY_) > kDragThreshold) armed_ = true;
                }
                if (level) setHover(depthOf(*level), rowAt(*level, event.motion.y));
                return level != nullptr || isOurWindow(SDL_GetWindowFromID(event.motion.windowID));
            }
            case SDL_EVENT_MOUSE_BUTTON_DOWN: {
                Level* level = levelFor(event.button.windowID);
                if (!level) {
                    cancel();  // a click outside the menu dismisses it
                    return true;
                }
                armed_ = true;
                const int row = rowAt(*level, event.button.y);
                if (row >= 0 && item(*level, row).hasSubmenu()) activate(depthOf(*level), row);
                return true;
            }
            case SDL_EVENT_MOUSE_BUTTON_UP: {
                Level* level = levelFor(event.button.windowID);
                // The release of the click that opened the menu isn't a choice,
                // unless the pointer was dragged onto an item first
                if (level && armed_) {
                    const int row = rowAt(*level, event.button.y);
                    if (row >= 0 && item(*level, row).isSelectable()) choose(*level, row);
                }
                armed_ = true;
                return true;
            }
            case SDL_EVENT_MOUSE_WHEEL:
                return levelFor(event.wheel.windowID) != nullptr;
            case SDL_EVENT_KEY_DOWN:
                handleKey(event.key.key);
                return true;
            case SDL_EVENT_KEY_UP:
            case SDL_EVENT_TEXT_INPUT:
            case SDL_EVENT_TEXT_EDITING:
                return true;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                // A Wayland compositor dismisses popups (click elsewhere) with this
                if (levelFor(event.window.windowID)) {
                    cancel();
                    return true;
                }
                return false;
            case SDL_EVENT_WINDOW_EXPOSED:
            case SDL_EVENT_WINDOW_SHOWN:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            case SDL_EVENT_WINDOW_RESIZED:
                if (Level* level = levelFor(event.window.windowID)) {
                    render(*level);
                    return true;
                }
                return false;
            case SDL_EVENT_QUIT:
                cancel();
                return false;
            default:
                if (event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST &&
                    levelFor(event.window.windowID)) {
                    return true;  // the menu windows' own housekeeping
                }
                return false;
        }
    }

    void handleKey(SDL_Keycode key) {
        const size_t depth = levels_.size() - 1;
        Level& level = levels_[depth];
        switch (key) {
            case SDLK_ESCAPE:
                if (depth > 0) closeLevel();
                else cancel();
                break;
            case SDLK_DOWN: moveHover(depth, +1); break;
            case SDLK_UP: moveHover(depth, -1); break;
            case SDLK_RIGHT:
                if (level.hover >= 0 && item(level, level.hover).hasSubmenu()) activate(depth, level.hover);
                break;
            case SDLK_LEFT:
                if (depth > 0) closeLevel();
                break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
            case SDLK_SPACE:
                activate(depth, level.hover);
                break;
            default:
                break;
        }
    }

    void render(Level& level) {
        paintWindow(level.window, level.width, [&](SkCanvas* canvas) { draw(canvas, level); });
    }

    void draw(SkCanvas* canvas, const Level& level) {
        SkPaint paint;
        paint.setAntiAlias(true);
        canvas->clear(kBackground);
        paint.setStyle(SkPaint::kStroke_Style);
        paint.setColor(kBorder);
        paint.setStrokeWidth(1);
        canvas->drawRect(SkRect::MakeXYWH(0.5f, 0.5f, level.width - 1, level.height - 1), paint);
        paint.setStyle(SkPaint::kFill_Style);

        SkFontMetrics metrics;
        font_.getMetrics(&metrics);
        SkFontMetrics titleMetrics;
        titleFont_.getMetrics(&titleMetrics);

        const auto& items = level.menu->items();
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            const MenuItem& it = items[static_cast<size_t>(i)];
            const float top = level.rowTop[static_cast<size_t>(i)];
            const float h = level.rowHeight[static_cast<size_t>(i)];

            if (it.isSeparator()) {
                paint.setColor(kSeparator);
                canvas->drawRect(SkRect::MakeXYWH(kPad + 8, top + std::floor(h / 2), level.width - 2 * kPad - 16, 1), paint);
                continue;
            }

            const std::string label = itemLabel(*level.menu, i);
            if (it.isTitle()) {
                const float baseline = top + (h - (titleMetrics.fDescent - titleMetrics.fAscent)) / 2 - titleMetrics.fAscent;
                paint.setColor(kTitleText);
                canvas->drawSimpleText(label.data(), label.size(), SkTextEncoding::kUTF8,
                                       kPad + 8, baseline, titleFont_, paint);
                continue;
            }

            const bool hovered = i == level.hover;
            if (hovered) {
                paint.setColor(kHighlight);
                canvas->drawRRect(SkRRect::MakeRectXY(SkRect::MakeXYWH(kPad, top, level.width - 2 * kPad, h), 4, 4), paint);
            }
            const SkColor color = it.isDisabled() ? kDisabledText : kText;
            paint.setColor(color);

            if (it.isChecked()) {
                SkPathBuilder check;
                const float cx = kPad + kCheckWidth / 2, cy = top + h / 2;
                check.moveTo(cx - 5, cy);
                check.lineTo(cx - 1.5f, cy + 3.5f);
                check.lineTo(cx + 5, cy - 4);
                SkPaint stroke = paint;
                stroke.setStyle(SkPaint::kStroke_Style);
                stroke.setStrokeWidth(1.8f);
                stroke.setStrokeCap(SkPaint::kRound_Cap);
                stroke.setStrokeJoin(SkPaint::kRound_Join);
                canvas->drawPath(check.detach(), stroke);
            }

            const float baseline = top + (h - (metrics.fDescent - metrics.fAscent)) / 2 - metrics.fAscent;
            canvas->drawSimpleText(label.data(), label.size(), SkTextEncoding::kUTF8,
                                   kPad + kCheckWidth, baseline, font_, paint);

            if (it.hasSubmenu()) {
                SkPathBuilder arrow;
                const float ax = level.width - kPad - 10, ay = top + h / 2;
                arrow.moveTo(ax - 2, ay - 4);
                arrow.lineTo(ax + 2.5f, ay);
                arrow.lineTo(ax - 2, ay + 4);
                arrow.close();
                canvas->drawPath(arrow.detach(), paint);
            }
        }
    }

    SDL_Window* parent_;
    PopupMenu& root_;
    SkFont font_, titleFont_;
    std::vector<Level> levels_;
    MenuSelection result_;
    bool done_ = false;
    bool armed_ = false;
    float startX_ = 0, startY_ = 0;
    Uint64 focusLostAt_ = 0;
};

class MessageBoxRun {
public:
    MessageBoxRun(SDL_Window* parent, std::string title, std::string message,
                  std::vector<MessageBoxButton> buttons, int escapeIndex)
        : parent_(parent), title_(std::move(title)), message_(std::move(message)),
          buttons_(std::move(buttons)), escape_(escapeIndex), font_(uiFont(kFontSize)) {}

    int run() {
        layout();
        window_ = SDL_CreateWindow(title_.c_str(), static_cast<int>(width_), static_cast<int>(height_),
                                   SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
        if (!window_) {
            SDL_Log("MessageBox: %s", SDL_GetError());
            return escape_;
        }
        if (parent_) {
            SDL_SetWindowParent(window_, parent_);
            SDL_SetWindowModal(window_, true);
        }
        SDL_ShowWindow(window_);
        SDL_RaiseWindow(window_);
        id_ = SDL_GetWindowID(window_);
        render();

        DeferredEvents deferred;
        while (chosen_ < 0) {
            SDL_Event event;
            if (SDL_WaitEventTimeout(&event, 100) && !handle(event)) deferred.add(event);
        }
        SDL_DestroyWindow(window_);
        deferred.replay();
        return chosen_;
    }

private:
    static constexpr float kMargin = 20, kButtonHeight = 30, kButtonMinWidth = 84, kButtonGap = 8, kLineGap = 4;

    void layout() {
        const float maxText = 420;
        // Wrap the message at spaces (and keep its own line breaks)
        size_t start = 0;
        while (start <= message_.size()) {
            size_t end = message_.find('\n', start);
            if (end == std::string::npos) end = message_.size();
            std::string paragraph = message_.substr(start, end - start);
            std::string line;
            size_t pos = 0;
            while (pos <= paragraph.size()) {
                size_t space = paragraph.find(' ', pos);
                if (space == std::string::npos) space = paragraph.size();
                std::string word = paragraph.substr(pos, space - pos);
                std::string candidate = line.empty() ? word : line + " " + word;
                if (!line.empty() && measure(candidate) > maxText) {
                    lines_.push_back(line);
                    line = word;
                } else {
                    line = candidate;
                }
                pos = space + 1;
            }
            lines_.push_back(line);
            start = end + 1;
        }
        float textWidth = 0;
        for (const auto& l : lines_) textWidth = std::max(textWidth, measure(l));

        float buttonsWidth = 0;
        for (const auto& b : buttons_) {
            buttonWidths_.push_back(std::max(kButtonMinWidth, std::ceil(measure(b.label) + 28)));
            buttonsWidth += buttonWidths_.back() + kButtonGap;
        }
        buttonsWidth -= kButtonGap;

        SkFontMetrics m;
        font_.getMetrics(&m);
        lineHeight_ = std::ceil(m.fDescent - m.fAscent + kLineGap);
        width_ = std::ceil(std::max({300.0f, textWidth, buttonsWidth}) + 2 * kMargin);
        height_ = std::ceil(kMargin + lineHeight_ * static_cast<float>(lines_.size()) + kMargin + kButtonHeight + kMargin);

        float x = width_ - kMargin;
        buttonX_.resize(buttons_.size());
        for (size_t i = buttons_.size(); i-- > 0;) {
            x -= buttonWidths_[i];
            buttonX_[i] = x;
            x -= kButtonGap;
        }
        buttonY_ = height_ - kMargin - kButtonHeight;
    }

    float measure(const std::string& text) const {
        return font_.measureText(text.data(), text.size(), SkTextEncoding::kUTF8);
    }

    int buttonAt(float x, float y) const {
        for (size_t i = 0; i < buttons_.size(); ++i) {
            if (x >= buttonX_[i] && x < buttonX_[i] + buttonWidths_[i] && y >= buttonY_ && y < buttonY_ + kButtonHeight) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    bool handle(const SDL_Event& event) {
        switch (event.type) {
            case SDL_EVENT_MOUSE_MOTION:
                if (event.motion.windowID == id_) {
                    const int hover = buttonAt(event.motion.x, event.motion.y);
                    if (hover != hover_) { hover_ = hover; render(); }
                }
                return true;  // modal: the parent doesn't see the pointer
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (event.button.windowID == id_) pressed_ = buttonAt(event.button.x, event.button.y);
                return true;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (event.button.windowID == id_ && pressed_ >= 0 && buttonAt(event.button.x, event.button.y) == pressed_) {
                    chosen_ = pressed_;
                }
                pressed_ = -1;
                return true;
            case SDL_EVENT_MOUSE_WHEEL:
            case SDL_EVENT_KEY_UP:
            case SDL_EVENT_TEXT_INPUT:
            case SDL_EVENT_TEXT_EDITING:
                return true;
            case SDL_EVENT_KEY_DOWN:
                switch (event.key.key) {
                    case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: chosen_ = focus_; break;
                    case SDLK_ESCAPE: chosen_ = escape_; break;
                    case SDLK_TAB: case SDLK_RIGHT:
                        focus_ = (focus_ + 1) % static_cast<int>(buttons_.size()); render(); break;
                    case SDLK_LEFT:
                        focus_ = (focus_ + static_cast<int>(buttons_.size()) - 1) % static_cast<int>(buttons_.size()); render(); break;
                    default: break;
                }
                return true;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                if (event.window.windowID == id_) {
                    chosen_ = escape_;
                    return true;
                }
                return false;
            case SDL_EVENT_QUIT:
                chosen_ = escape_;  // and the app gets the quit
                return false;
            case SDL_EVENT_WINDOW_EXPOSED:
            case SDL_EVENT_WINDOW_SHOWN:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            case SDL_EVENT_WINDOW_RESIZED:
                if (event.window.windowID == id_) {
                    render();
                    return true;
                }
                return false;
            default:
                if (event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST &&
                    event.window.windowID == id_) {
                    return true;
                }
                return false;
        }
    }

    void render() {
        paintWindow(window_, width_, [this](SkCanvas* canvas) {
            SkPaint paint;
            paint.setAntiAlias(true);
            canvas->clear(kBackground);
            paint.setColor(kText);
            for (size_t i = 0; i < lines_.size(); ++i) {
                const float top = kMargin + lineHeight_ * static_cast<float>(i);
                canvas->drawSimpleText(lines_[i].data(), lines_[i].size(), SkTextEncoding::kUTF8, kMargin,
                                       baselineFor(font_, top, lineHeight_), font_, paint);
            }
            for (size_t i = 0; i < buttons_.size(); ++i) {
                const SkRect r = SkRect::MakeXYWH(buttonX_[i], buttonY_, buttonWidths_[i], kButtonHeight);
                const bool focused = static_cast<int>(i) == focus_;
                const bool hovered = static_cast<int>(i) == hover_;
                paint.setStyle(SkPaint::kFill_Style);
                paint.setColor(focused ? kHighlight : hovered ? SkColorSetRGB(72, 72, 78) : SkColorSetRGB(60, 60, 66));
                canvas->drawRRect(SkRRect::MakeRectXY(r, 5, 5), paint);
                paint.setColor(kText);
                const std::string& label = buttons_[i].label;
                canvas->drawSimpleText(label.data(), label.size(), SkTextEncoding::kUTF8,
                                       r.centerX() - measure(label) / 2, baselineFor(font_, r.top(), r.height()), font_, paint);
            }
        });
    }

    SDL_Window* parent_;
    std::string title_, message_;
    std::vector<MessageBoxButton> buttons_;
    int escape_;
    SkFont font_;
    SDL_Window* window_ = nullptr;
    SDL_WindowID id_ = 0;
    std::vector<std::string> lines_;
    std::vector<float> buttonWidths_, buttonX_;
    float lineHeight_ = 0, width_ = 0, height_ = 0, buttonY_ = 0;
    int focus_ = 0, hover_ = -1, pressed_ = -1, chosen_ = -1;
};

} // namespace

int runMessageBox(SDL_Window* parent, const std::string& title, const std::string& message,
                  const std::vector<MessageBoxButton>& buttons, int escapeIndex) {
    if (buttons.empty()) return -1;
    MessageBoxRun run(parent, title, message, buttons, escapeIndex);
    return run.run();
}

MenuSelection runPopupMenu(SDL_Window* parent, PopupMenu& menu, const Rect& anchor, bool preferBelow) {
    if (!parent || menu.empty()) return {};
    MenuRun run(parent, menu);
    return run.run(anchor, preferBelow);
}

} // namespace mgfx::dialogs::detail
