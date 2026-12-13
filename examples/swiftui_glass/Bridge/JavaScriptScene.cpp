#include "JavaScriptScene.h"
#include <mgfx/mgfx_canvas.h>
#include <mgfx/mgfx_window.h>
#include "include/core/SkCanvas.h"
#include "include/core/SkPictureRecorder.h"

bool JavaScriptScene::load(const std::string& code) {
    error_.clear();
    failed_ = false;
    auto candidate = std::make_unique<mgfx::JsContext>(window_);
    candidate->setErrorCallback([this](const std::string& message, const std::string& stack) {
        error_ = message;
        if (!stack.empty() && stack != message) error_ += "\n" + stack;
        failed_ = true;
    });
    if (!candidate->executeScript(code, "bouncing_square.js")) return false;
    context_ = std::move(candidate);
    needsFrame_ = true;
    return true;
}

void JavaScriptScene::resize() {
    needsFrame_ = true;
    if (context_ && !failed_) {
        mgfx::Event event;
        event.type = mgfx::Event::Type::WindowResized;
        event.windowID = window_->id();
        event.window.data1 = window_->width();
        event.window.data2 = window_->height();
        context_->dispatchEvent(event);
    }
}

void JavaScriptScene::render(SkCanvas* canvas, double milliseconds, bool paused) {
    if (context_ && !failed_ && (!paused || needsFrame_)) {
        SkPictureRecorder recorder;
        SkCanvas* recording = recorder.beginRecording(float(window_->width()), float(window_->height()));
        mgfx::Canvas2D scriptCanvas(recording);
        context_->setCurrentCanvas(&scriptCanvas);
        context_->processTimers();
        context_->processAnimationFrame(milliseconds);
        context_->setCurrentCanvas(nullptr);
        auto picture = recorder.finishRecordingAsPicture();
        // Keep the last complete frame on a syntax/runtime error or pause.
        if (!failed_) lastFrame_ = std::move(picture);
        needsFrame_ = false;
    }
    canvas->clear(SkColorSetRGB(16, 25, 45));
    if (lastFrame_) {
        canvas->save();
        // The native host supplies exact drawable pixels. SDL's display scale
        // can remain frozen at the creation size for an embedded child view.
        const float scaleX = float(window_->pixelWidth()) / float(window_->width());
        const float scaleY = float(window_->pixelHeight()) / float(window_->height());
        canvas->scale(scaleX, scaleY);
        canvas->drawPicture(lastFrame_);
        canvas->restore();
    }
}
