#include "ParagraphScene.h"
#include <mgfx/mgfx_theme.h>
#include "include/core/SkCanvas.h"
#include "include/core/SkPictureRecorder.h"
#include <algorithm>

ParagraphScene::ParagraphScene(mgfx::Context& context, const std::string& fontDirectory)
    : window_(context.windows()[0]), resources_(fontDirectory), demo_(context, resources_, false) {}

void ParagraphScene::settings(int page, float scroll) {
    page = std::clamp(page, 0, 5);
    if (page != page_) { page_ = page; picture_.reset(); }
    scroll_ = std::clamp(scroll, 0.f, 1.f);
}

void ParagraphScene::render(SkCanvas* canvas) {
    const float width = std::max(1, window_->width());
    const float height = std::max(1, window_->height());
    const float pageWidth = std::min(720.f, std::max(1.f, width - 80));
    if (!picture_ || width_ != pageWidth) {
        width_ = pageWidth;
        SkPictureRecorder recorder;
        auto* recording = recorder.beginRecording(pageWidth, 100000);
        contentHeight_ = demo_.renderPage(recording, page_, 0, 0, pageWidth);
        picture_ = recorder.finishRecordingAsPicture();
    }
    // Keep headings clear of the overlay toolbar, center short pages vertically,
    // and let long pages scroll within the same balanced margins.
    const float inset = std::min(80.f, height * .2f);
    scrollRange_ = std::max(0.f, contentHeight_ + 2 * inset - height);
    canvas->clear(mgfx::theme::current().background);
    canvas->save();
    // SDL's cached scale can lag behind a native host's backing-pixel resize.
    canvas->scale(float(window_->pixelWidth()) / width, float(window_->pixelHeight()) / height);
    canvas->clipRect(SkRect::MakeLTRB(0, inset, width, height - inset));
    canvas->translate((width - std::min(pageWidth, demo_.contentWidth())) * .5f,
                      std::max(inset, (height - contentHeight_) * .5f) - scroll_ * scrollRange_);
    canvas->drawPicture(picture_);
    canvas->restore();
}
