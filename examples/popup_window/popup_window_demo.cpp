#include "popup_window_demo.h"
#include "mgfx_events.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/effects/SkImageFilters.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRRect.h"

#ifdef __APPLE__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wimport-preprocessor-directive-pedantic"
#include "include/ports/SkFontMgr_mac_ct.h"
#pragma clang diagnostic pop
#elif defined(_WIN32)
#include "include/ports/SkTypeface_win.h"
#elif defined(__linux__)
#include "include/ports/SkFontMgr_fontconfig.h"
#endif

#include <cstdio>

namespace {

const char* kMenuItems[] = {
    "Cut",
    "Copy",
    "Paste",
    "Delete",
    "Select All"
};

// SDL keycodes (from SDL_keycode.h)
constexpr int SDLK_ESCAPE = 27;

sk_sp<SkFontMgr> getFontMgr() {
#ifdef __APPLE__
    return SkFontMgr_New_CoreText(nullptr);
#elif defined(_WIN32)
    return SkFontMgr_New_DirectWrite();
#elif defined(__linux__)
    return SkFontMgr_New_FontConfig(nullptr, nullptr);
#else
    return SkFontMgr::RefEmpty();
#endif
}

} // namespace

PopupWindowDemo::PopupWindowDemo(mgfx::Context& ctx) : ctx_(ctx) {
    mainWindow_ = ctx_.windows()[0];
}

PopupWindowDemo::~PopupWindowDemo() {
    closePopup();
}

void PopupWindowDemo::onMainRender(SkCanvas* canvas) {
    // Dark background
    canvas->clear(SkColorSetRGB(40, 42, 54));

    auto fontMgr = getFontMgr();
    auto typeface = fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal());

    // Scale fonts for HiDPI
    // Use actual pixel/logical ratio to handle Windows DPI virtualization
    float displayScale = mainWindow_->displayScale();
    float actualRatio = static_cast<float>(mainWindow_->pixelWidth()) / mainWindow_->width();
    float scale = (actualRatio > 1.01f) ? displayScale : 1.0f;

    SkPaint paint;
    paint.setAntiAlias(true);

    // Title
    SkFont titleFont(typeface, 24 * scale);
    paint.setColor(SK_ColorWHITE);
    canvas->drawString("Popup Window Demo", 20 * scale, 40 * scale, titleFont, paint);

    // Instructions
    SkFont font(typeface, 16 * scale);
    paint.setColor(SkColorSetRGB(180, 180, 180));
    canvas->drawString("Right-click anywhere to open popup menu", 20 * scale, 80 * scale, font, paint);

    // Stats
    char buf[256];
    float y = 120 * scale;

    snprintf(buf, sizeof(buf), "Popups created: %d", popupCount_);
    canvas->drawString(buf, 20 * scale, y, font, paint);
    y += 24 * scale;

    if (lastCreateTimeMs_ > 0) {
        snprintf(buf, sizeof(buf), "Last create time: %.2f ms", lastCreateTimeMs_);
        canvas->drawString(buf, 20 * scale, y, font, paint);
        y += 24 * scale;
    }

    if (lastDestroyTimeMs_ > 0) {
        snprintf(buf, sizeof(buf), "Last destroy time: %.2f ms", lastDestroyTimeMs_);
        canvas->drawString(buf, 20 * scale, y, font, paint);
        y += 24 * scale;
    }

    // Popup indicator
    if (popupWindow_) {
        paint.setColor(SkColorSetRGB(80, 250, 123));
        canvas->drawString("Popup is open", 20 * scale, y + 20 * scale, font, paint);
    }
}

void PopupWindowDemo::onMainEvent(const mgfx::Event& event) {
    using Type = mgfx::Event::Type;

    if (event.type == Type::MouseButtonDown) {
        // SDL button: 1=Left, 2=Middle, 3=Right
        if (event.button.button == 3) {  // Right click
            // Get screen position for popup
            int winX, winY;
            mainWindow_->getPosition(winX, winY);
            int screenX = winX + static_cast<int>(event.button.x);
            int screenY = winY + static_cast<int>(event.button.y);
            openPopup(screenX, screenY);
        } else if (event.button.button == 1 && popupWindow_) {
            // Left-click on main window closes popup
            closePopup();
        }
    } else if (event.type == Type::KeyDown) {
        if (event.key.keycode == SDLK_ESCAPE && popupWindow_) {
            closePopup();
        }
    }
}

void PopupWindowDemo::openPopup(int x, int y) {
    if (popupWindow_) {
        closePopup();
    }

    popupX_ = x;
    popupY_ = y;
    hoveredItem_ = -1;

    auto start = std::chrono::high_resolution_clock::now();

    mgfx::Config config;
    config.title = "";
    config.width = kPopupWidth;
    config.height = kPopupHeight;
    config.popup = true;  // Borderless, always-on-top, skip taskbar
    config.transparent = true;  // Transparent background for rounded corners
    config.resizable = false;

    popupWindow_ = ctx_.createWindow(config);
    // Offset position to account for shadow padding
    popupWindow_->setPosition(x - kShadowPadding, y - kShadowPadding);

    popupWindow_->setSkiaRenderCallback([this](SkCanvas* canvas) {
        onPopupRender(canvas);
    });

    popupWindow_->setEventCallback([this](const mgfx::Event& event) {
        onPopupEvent(event);
    });

    auto end = std::chrono::high_resolution_clock::now();
    lastCreateTimeMs_ = std::chrono::duration<double, std::milli>(end - start).count();
    popupCount_++;
    popupCreatedAt_ = std::chrono::steady_clock::now();

    printf("Popup created in %.2f ms\n", lastCreateTimeMs_);
}

void PopupWindowDemo::closePopup() {
    if (!popupWindow_) return;

    auto start = std::chrono::high_resolution_clock::now();

    ctx_.destroyWindow(popupWindow_);
    popupWindow_ = nullptr;

    auto end = std::chrono::high_resolution_clock::now();
    lastDestroyTimeMs_ = std::chrono::duration<double, std::milli>(end - start).count();

    printf("Popup destroyed in %.2f ms\n", lastDestroyTimeMs_);
}

void PopupWindowDemo::onPopupRender(SkCanvas* canvas) {
    if (!popupWindow_) return;

    // Use actual pixel/logical ratio to handle Windows DPI virtualization
    float displayScale = popupWindow_->displayScale();
    float actualRatio = static_cast<float>(popupWindow_->pixelWidth()) / popupWindow_->width();
    float scale = (actualRatio > 1.01f) ? displayScale : 1.0f;
    float padding = kShadowPadding * scale;
    float menuW = kMenuWidth * scale;
    float menuH = kMenuHeight * scale;
    float cornerRadius = 8 * scale;

    // Clear to transparent for proper rounded corners and shadow
    canvas->clear(SK_ColorTRANSPARENT);

    // Menu rect (offset by padding to leave room for shadow)
    SkRect menuRect = SkRect::MakeXYWH(padding, padding, menuW, menuH);
    SkRRect menuRRect = SkRRect::MakeRectXY(menuRect, cornerRadius, cornerRadius);

    // Draw drop shadow (blurred dark shape, offset)
    SkPaint shadowPaint;
    shadowPaint.setAntiAlias(true);
    shadowPaint.setColor(SkColorSetARGB(100, 0, 0, 0));
    shadowPaint.setImageFilter(SkImageFilters::Blur(8 * scale, 8 * scale, nullptr));

    SkRRect shadowRRect = SkRRect::MakeRectXY(
        menuRect.makeOffset(kShadowOffsetX * scale, kShadowOffsetY * scale),
        cornerRadius, cornerRadius);
    canvas->drawRRect(shadowRRect, shadowPaint);

    // Draw popup menu background (translucent)
    SkPaint bgPaint;
    bgPaint.setAntiAlias(true);
    bgPaint.setColor(SkColorSetARGB(220, 50, 52, 64));
    canvas->drawRRect(menuRRect, bgPaint);

    // Draw border
    SkPaint borderPaint;
    borderPaint.setAntiAlias(true);
    borderPaint.setStyle(SkPaint::kStroke_Style);
    borderPaint.setStrokeWidth(scale);
    borderPaint.setColor(SkColorSetARGB(180, 80, 82, 94));
    canvas->drawRRect(menuRRect, borderPaint);

    // Draw menu items
    auto fontMgr = getFontMgr();
    auto typeface = fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal());
    SkFont font(typeface, 14 * scale);
    SkPaint textPaint;
    textPaint.setAntiAlias(true);

    for (int i = 0; i < kItemCount; i++) {
        float itemY = padding + (8 + i * kItemHeight) * scale;

        // Highlight hovered item
        if (i == hoveredItem_) {
            SkPaint highlightPaint;
            highlightPaint.setColor(SkColorSetARGB(180, 68, 71, 90));
            canvas->drawRect(SkRect::MakeXYWH(padding + 4 * scale, itemY, menuW - 8 * scale, kItemHeight * scale), highlightPaint);
        }

        // Draw item text
        textPaint.setColor(SK_ColorWHITE);
        canvas->drawString(kMenuItems[i], padding + 16 * scale, itemY + 22 * scale, font, textPaint);
    }
}

void PopupWindowDemo::onPopupEvent(const mgfx::Event& event) {
    if (!popupWindow_) return;  // Guard against callbacks after close

    using Type = mgfx::Event::Type;

    if (event.type == Type::MouseMotion) {
        // Update hovered item (account for shadow padding)
        int padding = kShadowPadding;
        int y = static_cast<int>(event.motion.y) - padding - 8;
        int x = static_cast<int>(event.motion.x) - padding;
        int item = y / kItemHeight;
        if (item >= 0 && item < kItemCount && x >= 4 && x < kMenuWidth - 4) {
            hoveredItem_ = item;
        } else {
            hoveredItem_ = -1;
        }
        popupWindow_->invalidate();
    } else if (event.type == Type::MouseButtonDown) {
        if (hoveredItem_ >= 0) {
            printf("Selected: %s\n", kMenuItems[hoveredItem_]);
            closePopup();
        }
    } else if (event.type == Type::WindowMouseLeave) {
        hoveredItem_ = -1;
        popupWindow_->invalidate();
    } else if (event.type == Type::KeyDown) {
        if (event.key.keycode == SDLK_ESCAPE) {
            closePopup();
        }
    } else if (event.type == Type::WindowFocusLost) {
        // Close popup when it loses focus (clicked elsewhere)
        // Only close if popup has been shown for at least 100ms
        auto elapsed = std::chrono::steady_clock::now() - popupCreatedAt_;
        if (std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count() > 100) {
            closePopup();
        }
    }
}
