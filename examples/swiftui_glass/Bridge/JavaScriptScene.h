#pragma once
#include <mgfx/mgfx_js.h>
#include "include/core/SkPicture.h"
#include <memory>
#include <string>

namespace mgfx { class Window; }
class SkCanvas;

// Canvas-script host shared by the app and its GPU integration test.
class JavaScriptScene {
public:
    explicit JavaScriptScene(mgfx::Window* window) : window_(window) {}
    bool load(const std::string& code);
    void render(SkCanvas* canvas, double milliseconds, bool paused);
    void resize();
    const std::string& error() const { return error_; }
private:
    mgfx::Window* window_;
    std::unique_ptr<mgfx::JsContext> context_;
    sk_sp<SkPicture> lastFrame_;
    std::string error_;
    bool failed_ = false;
    bool needsFrame_ = true;
};
