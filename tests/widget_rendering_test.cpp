#include <atomic>
#include <thread>
#include <mgfx/mgfx_controls_meters.h>
#include <mgfx/mgfx_widget_context.h>
#include <mgfx/mgfx_canvas.h>
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"

namespace {
struct Tile final : mgfx::Widget {
    using Widget::Widget;
    int calls = 0;
    void draw(mgfx::Canvas2D& canvas) override {
        canvas.setFillStyle(0xffff0000u);
        canvas.fillRect(bounds().x(), bounds().y(), bounds().width(), bounds().height());
        if (++calls == 1) setDirty(false);
    }
};
} // namespace

int main() {
    SkBitmap image;
    image.allocN32Pixels(64, 64);
    SkCanvas surface(image);
    mgfx::Canvas2D canvas(&surface);
    mgfx::WidgetContext ctx(nullptr);
    ctx.root()->setBounds({0, 0, 64, 64});
    auto* group = ctx.root()->createChild<mgfx::Container>(mgfx::Rect(10, 10, 60, 60));
    auto* tile = group->createChild<Tile>(mgfx::Rect(2, 2, 10, 10));
    ctx.draw(canvas);
    if (!ctx.hasDirtyAreas() || image.getColor(15, 15) != SK_ColorRED) return 1;
    ctx.draw(canvas);
    ctx.draw(canvas);
    if (tile->calls != 2) return 2;
    *image.getAddr32(0, 0) = SK_ColorWHITE;
    tile->setBounds({20, 20, 28, 28});
    ctx.draw(canvas);
    if (image.getColor(15, 15) != SK_ColorTRANSPARENT ||
        image.getColor(32, 32) != SK_ColorRED || image.getColor(0, 0) != SK_ColorWHITE) return 3;
    tile->setHidden(true);
    ctx.draw(canvas);
    if (image.getColor(32, 32) != SK_ColorTRANSPARENT) return 4;

    mgfx::VectorMeter meter({0, 0, 16, 64});
    std::atomic<bool> running{true};
    std::thread audio([&] {
        do {
            meter.setValueFromAudio(1.0);
            meter.setValueFromAudio(-12.0);
        } while (running.load());
    });
    for (int i = 0; i < 500; ++i) {
        meter.setClipThreshold(i % 2 ? 0.0 : -1.0);
        meter.draw(canvas);
        meter.clearClip();
    }
    running.store(false);
    audio.join();
    // A clip stays latched through quieter samples until explicitly reset.
    meter.setValueFromAudio(1.0);
    meter.setValueFromAudio(-12.0);
    if (!meter.isClipping()) return 5;
    meter.clearClip();
    return meter.isClipping() ? 6 : 0;
}
