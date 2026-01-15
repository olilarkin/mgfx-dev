#pragma once

#include <mgfx.h>

#ifdef MGFX_HAS_ACCESSIBILITY
#include <mgfx_accessibility.h>
#endif

#include <memory>
#include <string>
#include <vector>

// Simple accessible button control
struct AccessibleButton {
    mgfx::NodeId id;
    std::string label;
    mgfx::Rect bounds;
    bool pressed = false;
    bool hovered = false;
    bool focused = false;

    AccessibleButton(mgfx::NodeId id, const std::string& label, float x, float y, float w, float h)
        : id(id), label(label), bounds(mgfx::Rect::xywh(x, y, w, h)) {}

    bool hitTest(float x, float y) const {
        return bounds.contains(x, y);
    }
};

// Simple accessible slider control
struct AccessibleSlider {
    mgfx::NodeId id;
    std::string label;
    mgfx::Rect bounds;
    float value = 0.5f;
    float min = 0.0f;
    float max = 1.0f;
    float step = 0.01f;
    bool dragging = false;
    bool hovered = false;
    bool focused = false;

    AccessibleSlider(mgfx::NodeId id, const std::string& label, float x, float y, float w, float h)
        : id(id), label(label), bounds(mgfx::Rect::xywh(x, y, w, h)) {}

    bool hitTest(float x, float y) const {
        return bounds.contains(x, y);
    }

    float handleX() const {
        float normalized = (value - min) / (max - min);
        return bounds.left + normalized * (bounds.width() - 20);
    }
};

// Simple accessible checkbox control
struct AccessibleCheckBox {
    mgfx::NodeId id;
    std::string label;
    mgfx::Rect bounds;
    bool checked = false;
    bool hovered = false;
    bool focused = false;

    AccessibleCheckBox(mgfx::NodeId id, const std::string& label, float x, float y, float w, float h)
        : id(id), label(label), bounds(mgfx::Rect::xywh(x, y, w, h)) {}

    bool hitTest(float x, float y) const {
        return bounds.contains(x, y);
    }
};

class AccessibilityDemo {
public:
    AccessibilityDemo();
    ~AccessibilityDemo();

    int run(int argc, char* argv[]);

private:
    void handleEvent(const mgfx::Event& event);
    void render(SkCanvas* canvas);
    void renderButton(SkCanvas* canvas, const AccessibleButton& button);
    void renderSlider(SkCanvas* canvas, const AccessibleSlider& slider);
    void renderCheckBox(SkCanvas* canvas, const AccessibleCheckBox& checkbox);
    void renderFocusRing(SkCanvas* canvas, const mgfx::Rect& bounds);

#ifdef MGFX_HAS_ACCESSIBILITY
    void declareAccessibility(mgfx::AccessibilityContext* a11y);
    void updateAccessibility();  // Full tree update
    void updateFocusOnly();      // Lightweight focus-only update
#endif

    std::unique_ptr<mgfx::Context> ctx_;
    mgfx::Window* window_ = nullptr;

    // UI Controls
    std::vector<AccessibleButton> buttons_;
    std::vector<AccessibleSlider> sliders_;
    std::vector<AccessibleCheckBox> checkboxes_;

    // Focus management
    mgfx::NodeId focusedId_ = 0;
    std::vector<mgfx::NodeId> focusOrder_;

    // State
    int clickCount_ = 0;
    std::string statusMessage_ = "Ready";
};
