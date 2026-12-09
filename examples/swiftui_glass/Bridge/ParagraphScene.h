#pragma once
#include "paragraph_demo.h"
#include "include/core/SkPicture.h"

// Reuses the standalone demo's pages; the native host owns input and callbacks.
class ParagraphScene {
public:
    ParagraphScene(mgfx::Context& context, const std::string& fontDirectory);
    void settings(int page, float scroll);
    void render(SkCanvas* canvas);
    float scrollRange() const { return scrollRange_; }
private:
    mgfx::Window* window_;
    mgfx::ResourceManager resources_;
    ParagraphDemo demo_;
    sk_sp<SkPicture> picture_;
    int page_ = 0;
    float scroll_ = 0;
    float width_ = 0, contentHeight_ = 0, scrollRange_ = 0;
};
