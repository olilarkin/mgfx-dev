// Accessibility Demo Implementation

#include "accessibility_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_ACCESSIBILITY
#include <mgfx_test.h>
#endif

#ifdef MGFX_HAS_GRAPHITE
#include <mgfx_canvas.h>
#endif

#include <include/core/SkCanvas.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMgr.h>
#include <include/core/SkFontStyle.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRRect.h>

#ifdef __APPLE__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wimport-preprocessor-directive-pedantic"
#include "include/ports/SkFontMgr_mac_ct.h"
#pragma clang diagnostic pop
#elif defined(_WIN32)
#include "include/ports/SkFontMgr_directwrite.h"
#elif defined(__linux__)
#include "include/ports/SkFontMgr_fontconfig.h"
#endif

#include <algorithm>
#include <cstdio>

namespace {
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

// Node IDs for accessibility (must be stable across frames)
namespace NodeIds {
    constexpr mgfx::NodeId PlayButton = 1;
    constexpr mgfx::NodeId StopButton = 2;
    constexpr mgfx::NodeId ResetButton = 3;
    constexpr mgfx::NodeId VolumeSlider = 4;
    constexpr mgfx::NodeId PanSlider = 5;
    constexpr mgfx::NodeId MuteCheckbox = 6;
    constexpr mgfx::NodeId LoopCheckbox = 7;
    constexpr mgfx::NodeId StatusLabel = 8;
    [[maybe_unused]] constexpr mgfx::NodeId ControlsGroup = 9;
}

AccessibilityDemo::AccessibilityDemo() {
    // Create buttons
    buttons_.emplace_back(NodeIds::PlayButton, "Play", 50, 50, 100, 40);
    buttons_.emplace_back(NodeIds::StopButton, "Stop", 160, 50, 100, 40);
    buttons_.emplace_back(NodeIds::ResetButton, "Reset", 270, 50, 100, 40);

    // Create sliders
    sliders_.emplace_back(NodeIds::VolumeSlider, "Volume", 50, 120, 320, 30);
    sliders_.emplace_back(NodeIds::PanSlider, "Pan", 50, 170, 320, 30);
    sliders_[0].value = 0.75f;
    sliders_[1].value = 0.5f;
    sliders_[1].min = -1.0f;
    sliders_[1].max = 1.0f;

    // Create checkboxes
    checkboxes_.emplace_back(NodeIds::MuteCheckbox, "Mute", 50, 220, 150, 30);
    checkboxes_.emplace_back(NodeIds::LoopCheckbox, "Loop", 210, 220, 150, 30);

    // Build focus order
    focusOrder_ = {
        NodeIds::PlayButton,
        NodeIds::StopButton,
        NodeIds::ResetButton,
        NodeIds::VolumeSlider,
        NodeIds::PanSlider,
        NodeIds::MuteCheckbox,
        NodeIds::LoopCheckbox
    };

    // Set initial focus
    focusedId_ = NodeIds::PlayButton;
    buttons_[0].focused = true;
}

AccessibilityDemo::~AccessibilityDemo() = default;

int AccessibilityDemo::run(int argc, char* argv[]) {
    // Parse command-line arguments
    mgfx::ArgParser args("accessibility_demo", "Accessibility Demo");

    bool listA11y = false;
    std::string clickTarget;
    std::string toggleTarget;
#ifdef MGFX_HAS_ACCESSIBILITY
    args.addFlag("list-a11y", 'a', "Print accessibility tree and exit", &listA11y);
    args.addString("click", 'c', "Click a button by name and exit", &clickTarget);
    args.addString("toggle", 't', "Toggle a checkbox by name and exit", &toggleTarget);
#endif

    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    // Create context and window
    mgfx::Config config;
    config.title = "Accessibility Demo";
    config.width = 420;
    config.height = 300;
    args.applyToConfig(config);

    ctx_ = std::make_unique<mgfx::Context>(config);
    window_ = ctx_->windows()[0];

    if (!window_) {
        fprintf(stderr, "Failed to create window\n");
        return 1;
    }

    // Set up event handling
    window_->setEventCallback([this](const mgfx::Event& event) {
        handleEvent(event);
    });

    // DISABLED: Any rendering causes VoiceOver hangs
    // TODO: Investigate Dawn/Graphite conflict with AccessKit

#ifdef MGFX_HAS_ACCESSIBILITY
    // Initialize accessibility tree (must be done before window is shown for VoiceOver)
    updateAccessibility();
#endif

    // Run the application
    printf("Accessibility Demo\n");
    printf("==================\n");
    printf("Use Tab/Shift+Tab to navigate between controls.\n");
    printf("Use Enter/Space to activate buttons and toggle checkboxes.\n");
    printf("Use Arrow keys to adjust slider values.\n");
    printf("\n");

#ifdef MGFX_HAS_ACCESSIBILITY
    printf("Accessibility support is ENABLED.\n");
    printf("Screen reader should announce controls as you navigate.\n");

    // If --list-a11y, run a few frames to build the tree then print it
    if (listA11y) {
        mgfx::RunOptions opts;
        opts.maxFrames = 3;  // Run a few frames to build the tree
        ctx_->run(opts);
        mgfx::printAccessibilityTree(window_);
        return 0;
    }

    // If --click, perform a click action
    if (!clickTarget.empty()) {
        mgfx::RunOptions opts;
        opts.maxFrames = 3;
        ctx_->run(opts);

        auto* test = window_->testContext();
        if (test && test->click(clickTarget)) {
            printf("Clicked: %s\n", clickTarget.c_str());
            // Run a few more frames to show the result
            opts.maxFrames = 5;
            ctx_->run(opts);
            mgfx::printAccessibilityTree(window_);
        } else {
            printf("Failed to click: %s\n", clickTarget.c_str());
        }
        return 0;
    }

    // If --toggle, toggle a checkbox
    if (!toggleTarget.empty()) {
        mgfx::RunOptions opts;
        opts.maxFrames = 3;
        ctx_->run(opts);

        auto* test = window_->testContext();
        if (test && test->toggle(toggleTarget)) {
            printf("Toggled: %s\n", toggleTarget.c_str());
            opts.maxFrames = 5;
            ctx_->run(opts);
            mgfx::printAccessibilityTree(window_);
        } else {
            printf("Failed to toggle: %s\n", toggleTarget.c_str());
        }
        return 0;
    }
#else
    printf("Accessibility support is DISABLED.\n");
    printf("Build with -DMGFX_ENABLE_ACCESSIBILITY=ON to enable.\n");
#endif

    ctx_->run(args.toRunOptions());
    return 0;
}

void AccessibilityDemo::handleEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::KeyDown: {
            // Tab navigation
            if (event.key.scancode == 43 /* SDL_SCANCODE_TAB */) {
                fprintf(stderr, "[DEBUG] Tab pressed, current focus=%llu\n", focusedId_);
                // Find current focus index
                auto it = std::find(focusOrder_.begin(), focusOrder_.end(), focusedId_);
                size_t idx = (it != focusOrder_.end()) ? (it - focusOrder_.begin()) : 0;

                // Move focus
                if ((event.key.mod & mgfx::KeyMod::Shift) != mgfx::KeyMod::None) {
                    idx = (idx == 0) ? focusOrder_.size() - 1 : idx - 1;
                } else {
                    idx = (idx + 1) % focusOrder_.size();
                }

                // Update focus state
                for (auto& btn : buttons_) btn.focused = false;
                for (auto& slider : sliders_) slider.focused = false;
                for (auto& cb : checkboxes_) cb.focused = false;

                focusedId_ = focusOrder_[idx];

                for (auto& btn : buttons_) {
                    if (btn.id == focusedId_) btn.focused = true;
                }
                for (auto& slider : sliders_) {
                    if (slider.id == focusedId_) slider.focused = true;
                }
                for (auto& cb : checkboxes_) {
                    if (cb.id == focusedId_) cb.focused = true;
                }

                fprintf(stderr, "[DEBUG] Focus changed to %llu\n", focusedId_);
                updateFocusOnly();  // Use lightweight focus update, not full tree rebuild
            }

            // Enter/Space to activate
            if (event.key.scancode == 40 /* SDL_SCANCODE_RETURN */ ||
                event.key.scancode == 44 /* SDL_SCANCODE_SPACE */) {
                // Activate buttons
                for (auto& btn : buttons_) {
                    if (btn.focused) {
                        btn.pressed = true;
                        if (btn.id == NodeIds::PlayButton) {
                            statusMessage_ = "Playing...";
                            clickCount_++;
                        } else if (btn.id == NodeIds::StopButton) {
                            statusMessage_ = "Stopped";
                        } else if (btn.id == NodeIds::ResetButton) {
                            statusMessage_ = "Reset";
                            clickCount_ = 0;
                            sliders_[0].value = 0.75f;
                            sliders_[1].value = 0.5f;
                            checkboxes_[0].checked = false;
                            checkboxes_[1].checked = false;
                        }
                    }
                }

                // Toggle checkboxes
                for (auto& cb : checkboxes_) {
                    if (cb.focused) {
                        cb.checked = !cb.checked;
                        updateAccessibility();  // Checkbox state changed
                        if (cb.id == NodeIds::MuteCheckbox) {
                            statusMessage_ = cb.checked ? "Muted" : "Unmuted";
                        } else if (cb.id == NodeIds::LoopCheckbox) {
                            statusMessage_ = cb.checked ? "Loop enabled" : "Loop disabled";
                        }
                    }
                }
            }

            // Arrow keys for sliders
            bool isLeft = event.key.scancode == 80;  // SDL_SCANCODE_LEFT
            bool isRight = event.key.scancode == 79; // SDL_SCANCODE_RIGHT

            if (isLeft || isRight) {
                for (auto& slider : sliders_) {
                    if (slider.focused) {
                        float delta = slider.step * (isRight ? 1 : -1);
                        slider.value = std::clamp(slider.value + delta, slider.min, slider.max);
                        updateAccessibility();  // Slider value changed

                        if (slider.id == NodeIds::VolumeSlider) {
                            char buf[64];
                            snprintf(buf, sizeof(buf), "Volume: %.0f%%", slider.value * 100);
                            statusMessage_ = buf;
                        } else if (slider.id == NodeIds::PanSlider) {
                            char buf[64];
                            if (slider.value < -0.1f) {
                                snprintf(buf, sizeof(buf), "Pan: %.0f%% Left", -slider.value * 100);
                            } else if (slider.value > 0.1f) {
                                snprintf(buf, sizeof(buf), "Pan: %.0f%% Right", slider.value * 100);
                            } else {
                                snprintf(buf, sizeof(buf), "Pan: Center");
                            }
                            statusMessage_ = buf;
                        }
                    }
                }
            }
            break;
        }

        case mgfx::Event::Type::KeyUp: {
            // Release pressed state on key up
            for (auto& btn : buttons_) {
                btn.pressed = false;
            }
            break;
        }

        case mgfx::Event::Type::MouseButtonDown: {
            float mx = event.button.x;
            float my = event.button.y;

            // Hit test buttons
            for (auto& btn : buttons_) {
                if (btn.hitTest(mx, my)) {
                    btn.pressed = true;

                    // Update focus
                    for (auto& b : buttons_) b.focused = false;
                    for (auto& s : sliders_) s.focused = false;
                    for (auto& c : checkboxes_) c.focused = false;
                    btn.focused = true;
                    focusedId_ = btn.id;
                    updateAccessibility();  // Focus changed
                }
            }

            // Hit test sliders
            for (auto& slider : sliders_) {
                if (slider.hitTest(mx, my)) {
                    slider.dragging = true;

                    // Update value based on click position
                    float normalized = (mx - slider.bounds.left) / slider.bounds.width();
                    slider.value = slider.min + normalized * (slider.max - slider.min);
                    slider.value = std::clamp(slider.value, slider.min, slider.max);

                    // Update focus
                    for (auto& b : buttons_) b.focused = false;
                    for (auto& s : sliders_) s.focused = false;
                    for (auto& c : checkboxes_) c.focused = false;
                    slider.focused = true;
                    focusedId_ = slider.id;
                    updateAccessibility();  // Focus and value changed
                }
            }

            // Hit test checkboxes
            for (auto& cb : checkboxes_) {
                if (cb.hitTest(mx, my)) {
                    cb.checked = !cb.checked;

                    // Update focus
                    for (auto& b : buttons_) b.focused = false;
                    for (auto& s : sliders_) s.focused = false;
                    for (auto& c : checkboxes_) c.focused = false;
                    cb.focused = true;
                    focusedId_ = cb.id;
                    updateAccessibility();  // Focus and checked state changed
                }
            }
            break;
        }

        case mgfx::Event::Type::MouseButtonUp: {
            for (auto& btn : buttons_) {
                if (btn.pressed) {
                    // Handle button click
                    if (btn.id == NodeIds::PlayButton) {
                        statusMessage_ = "Playing...";
                        clickCount_++;
                    } else if (btn.id == NodeIds::StopButton) {
                        statusMessage_ = "Stopped";
                    } else if (btn.id == NodeIds::ResetButton) {
                        statusMessage_ = "Reset";
                        clickCount_ = 0;
                    }
                    btn.pressed = false;
                }
            }
            for (auto& slider : sliders_) {
                slider.dragging = false;
            }
            break;
        }

        case mgfx::Event::Type::MouseMotion: {
            float mx = static_cast<float>(event.motion.x);
            float my = static_cast<float>(event.motion.y);

            // Update hover state
            for (auto& btn : buttons_) {
                btn.hovered = btn.hitTest(mx, my);
            }
            for (auto& slider : sliders_) {
                slider.hovered = slider.hitTest(mx, my);

                // Update value while dragging
                if (slider.dragging) {
                    float normalized = (mx - slider.bounds.left) / slider.bounds.width();
                    float newValue = slider.min + normalized * (slider.max - slider.min);
                    newValue = std::clamp(newValue, slider.min, slider.max);
                    if (newValue != slider.value) {
                        slider.value = newValue;
                        updateAccessibility();  // Slider value changed
                    }
                }
            }
            for (auto& cb : checkboxes_) {
                cb.hovered = cb.hitTest(mx, my);
            }
            break;
        }

#ifdef MGFX_HAS_ACCESSIBILITY
        case mgfx::Event::Type::WindowFocusGained: {
            if (auto* a11y = window_->accessibilityContext()) {
                a11y->setWindowFocused(true);
            }
            break;
        }

        case mgfx::Event::Type::WindowFocusLost: {
            if (auto* a11y = window_->accessibilityContext()) {
                a11y->setWindowFocused(false);
            }
            break;
        }
#endif

        default:
            break;
    }
}

void AccessibilityDemo::render(SkCanvas* canvas) {
    // Apply HiDPI scale transform for Retina displays
    float displayScale = window_->displayScale();
    canvas->save();
    canvas->scale(displayScale, displayScale);

    // Clear background
    canvas->clear(SK_ColorWHITE);

    // NOTE: Accessibility updates are done in event handlers, NOT here
    // Calling AccessKit from render callback can cause deadlocks with VoiceOver

    // Render UI controls
    for (const auto& btn : buttons_) {
        renderButton(canvas, btn);
    }
    for (const auto& slider : sliders_) {
        renderSlider(canvas, slider);
    }
    for (const auto& cb : checkboxes_) {
        renderCheckBox(canvas, cb);
    }

    // Render status message
    SkPaint textPaint;
    textPaint.setColor(SK_ColorBLACK);
    textPaint.setAntiAlias(true);

    auto fontMgr = getFontMgr();
    auto typeface = fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal());
    SkFont font(typeface, 14);

    canvas->drawString(statusMessage_.c_str(), 50, 280, font, textPaint);

    // Render click count
    char countStr[64];
    snprintf(countStr, sizeof(countStr), "Clicks: %d", clickCount_);
    canvas->drawString(countStr, 300, 280, font, textPaint);

    // Restore HiDPI scale
    canvas->restore();
}

void AccessibilityDemo::renderButton(SkCanvas* canvas, const AccessibleButton& button) {
    SkPaint paint;
    paint.setAntiAlias(true);

    // Button background
    if (button.pressed) {
        paint.setColor(SkColorSetRGB(64, 128, 255));
    } else if (button.hovered) {
        paint.setColor(SkColorSetRGB(80, 140, 255));
    } else {
        paint.setColor(SkColorSetRGB(32, 96, 208));
    }

    SkRRect rrect;
    SkRect rect = SkRect::MakeXYWH(button.bounds.left, button.bounds.top,
                                    button.bounds.width(), button.bounds.height());
    rrect.setRectXY(rect, 6, 6);
    canvas->drawRRect(rrect, paint);

    // Button label
    SkPaint textPaint;
    textPaint.setColor(SK_ColorWHITE);
    textPaint.setAntiAlias(true);

    auto fontMgr = getFontMgr();
    auto typeface = fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal());
    SkFont font(typeface, 14);

    // Measure text width for centering
    SkRect textBounds;
    font.measureText(button.label.c_str(), button.label.length(), SkTextEncoding::kUTF8, &textBounds);
    float textX = button.bounds.left + (button.bounds.width() - textBounds.width()) / 2;
    float textY = button.bounds.top + button.bounds.height() / 2 + textBounds.height() / 2 - 2;
    canvas->drawString(button.label.c_str(), textX, textY, font, textPaint);

    // Focus ring
    if (button.focused) {
        renderFocusRing(canvas, button.bounds);
    }
}

void AccessibilityDemo::renderSlider(SkCanvas* canvas, const AccessibleSlider& slider) {
    SkPaint paint;
    paint.setAntiAlias(true);

    // Slider track
    paint.setColor(SkColorSetRGB(200, 200, 200));
    float trackY = slider.bounds.top + slider.bounds.height() / 2 - 3;
    SkRRect trackRRect;
    trackRRect.setRectXY(SkRect::MakeXYWH(slider.bounds.left, trackY,
                                           slider.bounds.width(), 6), 3, 3);
    canvas->drawRRect(trackRRect, paint);

    // Filled portion
    float normalized = (slider.value - slider.min) / (slider.max - slider.min);
    paint.setColor(SkColorSetRGB(32, 96, 208));
    SkRRect filledRRect;
    filledRRect.setRectXY(SkRect::MakeXYWH(slider.bounds.left, trackY,
                                            slider.bounds.width() * normalized, 6), 3, 3);
    canvas->drawRRect(filledRRect, paint);

    // Handle
    float handleX = slider.bounds.left + normalized * (slider.bounds.width() - 16);
    float handleY = slider.bounds.top + slider.bounds.height() / 2 - 8;

    if (slider.dragging) {
        paint.setColor(SkColorSetRGB(64, 128, 255));
    } else if (slider.hovered) {
        paint.setColor(SkColorSetRGB(48, 112, 224));
    } else {
        paint.setColor(SkColorSetRGB(32, 96, 208));
    }

    canvas->drawCircle(handleX + 8, handleY + 8, 8, paint);

    // Label
    SkPaint textPaint;
    textPaint.setColor(SK_ColorBLACK);
    textPaint.setAntiAlias(true);

    auto fontMgr = getFontMgr();
    auto typeface = fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal());
    SkFont font(typeface, 12);

    char labelStr[64];
    if (slider.id == NodeIds::PanSlider) {
        snprintf(labelStr, sizeof(labelStr), "%s: %.0f", slider.label.c_str(), slider.value * 100);
    } else {
        snprintf(labelStr, sizeof(labelStr), "%s: %.0f%%", slider.label.c_str(), slider.value * 100);
    }
    canvas->drawString(labelStr, slider.bounds.left, slider.bounds.top - 5, font, textPaint);

    // Focus ring
    if (slider.focused) {
        renderFocusRing(canvas, slider.bounds);
    }
}

void AccessibilityDemo::renderCheckBox(SkCanvas* canvas, const AccessibleCheckBox& checkbox) {
    SkPaint paint;
    paint.setAntiAlias(true);

    // Checkbox box
    float boxSize = 20;
    float boxX = checkbox.bounds.left;
    float boxY = checkbox.bounds.top + (checkbox.bounds.height() - boxSize) / 2;

    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(2);
    paint.setColor(checkbox.hovered ? SkColorSetRGB(48, 112, 224) : SkColorSetRGB(100, 100, 100));

    SkRRect boxRRect;
    boxRRect.setRectXY(SkRect::MakeXYWH(boxX, boxY, boxSize, boxSize), 3, 3);
    canvas->drawRRect(boxRRect, paint);

    // Checkmark
    if (checkbox.checked) {
        paint.setStyle(SkPaint::kFill_Style);
        paint.setColor(SkColorSetRGB(32, 96, 208));

        SkRRect innerRRect;
        innerRRect.setRectXY(SkRect::MakeXYWH(boxX + 3, boxY + 3, boxSize - 6, boxSize - 6), 2, 2);
        canvas->drawRRect(innerRRect, paint);
    }

    // Label
    SkPaint textPaint;
    textPaint.setColor(SK_ColorBLACK);
    textPaint.setAntiAlias(true);

    auto fontMgr = getFontMgr();
    auto typeface = fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal());
    SkFont font(typeface, 14);

    canvas->drawString(checkbox.label.c_str(), boxX + boxSize + 8,
                       boxY + boxSize / 2 + 5, font, textPaint);

    // Focus ring
    if (checkbox.focused) {
        renderFocusRing(canvas, checkbox.bounds);
    }
}

void AccessibilityDemo::renderFocusRing(SkCanvas* canvas, const mgfx::Rect& bounds) {
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(2);
    paint.setColor(SkColorSetRGB(0, 122, 255));  // macOS focus ring blue

    SkRRect rrect;
    SkRect rect = SkRect::MakeXYWH(bounds.left - 3, bounds.top - 3,
                                    bounds.width() + 6, bounds.height() + 6);
    rrect.setRectXY(rect, 6, 6);
    canvas->drawRRect(rrect, paint);
}

#ifdef MGFX_HAS_ACCESSIBILITY
void AccessibilityDemo::declareAccessibility(mgfx::AccessibilityContext* a11y) {
    a11y->beginUpdate();

    // Declare buttons
    for (const auto& btn : buttons_) {
        a11y->addButton(btn.id, btn.label, btn.bounds, [this, id = btn.id]() {
            // Handle activation from accessibility
            if (id == NodeIds::PlayButton) {
                statusMessage_ = "Playing...";
                clickCount_++;
            } else if (id == NodeIds::StopButton) {
                statusMessage_ = "Stopped";
            } else if (id == NodeIds::ResetButton) {
                statusMessage_ = "Reset";
                clickCount_ = 0;
            }
            updateAccessibility();  // Rebuild tree to reflect state change
        });
    }

    // Declare sliders
    for (const auto& slider : sliders_) {
        a11y->addSlider(slider.id, slider.label, slider.bounds,
                        slider.value, slider.min, slider.max, slider.step,
                        [this, id = slider.id](float newValue) {
                            // Handle value change from accessibility
                            for (auto& s : sliders_) {
                                if (s.id == id) {
                                    s.value = newValue;
                                    updateAccessibility();
                                    break;
                                }
                            }
                        });
    }

    // Declare checkboxes
    for (const auto& cb : checkboxes_) {
        a11y->addCheckBox(cb.id, cb.label, cb.bounds, cb.checked,
                          [this, id = cb.id](bool newValue) {
                              // Handle toggle from accessibility
                              for (auto& c : checkboxes_) {
                                  if (c.id == id) {
                                      c.checked = newValue;
                                      updateAccessibility();
                                      break;
                                  }
                              }
                          });
    }

    // Declare status label (read-only)
    a11y->addLabel(NodeIds::StatusLabel, statusMessage_,
                   mgfx::Rect::xywh(50, 260, 320, 30));

    // Set current focus
    a11y->setFocus(focusedId_);

    a11y->endUpdate();
}

void AccessibilityDemo::updateAccessibility() {
    // Defer accessibility update to avoid calling AccessKit from within event dispatch
    // postUpdate queues work to be processed at a safe point in the run loop
    ctx_->postUpdate([this]() {
        if (auto* a11y = window_->accessibilityContext()) {
            declareAccessibility(a11y);
        }
    });
}

void AccessibilityDemo::updateFocusOnly() {
    // Defer to avoid crash when called from event handler
    ctx_->postUpdate([this]() {
        fprintf(stderr, "[DEBUG] updateFocusOnly deferred callback executing\n");
        auto* a11y = window_->accessibilityContext();
        if (a11y) {
            fprintf(stderr, "[DEBUG] accessibilityContext exists, setting focus to %llu\n", focusedId_);
            a11y->setFocus(focusedId_);
            fprintf(stderr, "[DEBUG] calling notifyFocusChange\n");
            a11y->notifyFocusChange();
            fprintf(stderr, "[DEBUG] notifyFocusChange returned\n");
        } else {
            fprintf(stderr, "[DEBUG] ERROR: accessibilityContext is NULL!\n");
        }
    });
}
#endif
