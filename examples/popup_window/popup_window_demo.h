#pragma once

#include <mgfx/mgfx_context.h>
#include <mgfx/mgfx_window.h>
#include <memory>
#include <chrono>

class PopupWindowDemo {
public:
    explicit PopupWindowDemo(mgfx::Context& ctx);
    ~PopupWindowDemo();

    void onMainRender(class SkCanvas* canvas);
    void onMainEvent(const mgfx::Event& event);

    void openPopup(int x, int y);
    void closePopup();

    // Timing stats
    double lastCreateTimeMs() const { return lastCreateTimeMs_; }
    double lastDestroyTimeMs() const { return lastDestroyTimeMs_; }
    int popupCount() const { return popupCount_; }

private:
    void onPopupRender(class SkCanvas* canvas);
    void onPopupEvent(const mgfx::Event& event);

    mgfx::Context& ctx_;
    mgfx::WindowRef mainWindow_ = nullptr;
    mgfx::WindowRef popupWindow_ = nullptr;

    // Popup state
    int popupX_ = 0;
    int popupY_ = 0;
    int hoveredItem_ = -1;

    // Timing
    double lastCreateTimeMs_ = 0.0;
    double lastDestroyTimeMs_ = 0.0;
    int popupCount_ = 0;
    std::chrono::steady_clock::time_point popupCreatedAt_;

    // Menu items
    static constexpr int kItemCount = 5;
    static constexpr int kItemHeight = 32;
    static constexpr int kMenuWidth = 180;
    static constexpr int kMenuHeight = kItemCount * kItemHeight + 16;

    // Shadow
    static constexpr int kShadowPadding = 20;  // Extra space for shadow
    static constexpr int kShadowOffsetX = 4;
    static constexpr int kShadowOffsetY = 6;
    static constexpr int kPopupWidth = kMenuWidth + kShadowPadding * 2;
    static constexpr int kPopupHeight = kMenuHeight + kShadowPadding * 2;
};
