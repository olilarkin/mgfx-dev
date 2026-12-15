#include "video_demo.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkImage.h"
#include <mgfx/mgfx_canvas.h>
#include <algorithm>

void VideoDemo::render(SkCanvas* canvas) {
    player.update();
    canvas->clear(SK_ColorBLACK);
    auto* image = player.frame();
    if (!image) return;

    auto bounds = SkRect::Make(canvas->getBaseLayerSize());
    const float w = static_cast<float>(image->width());
    const float h = static_cast<float>(image->height());
    const float scale = std::min(bounds.width() / w, bounds.height() / h);
    mgfx::Canvas2D draw(canvas);
    draw.drawImage(image, (bounds.width() - w * scale) / 2,
                          (bounds.height() - h * scale) / 2, w * scale, h * scale);
}

void VideoDemo::keyDown(unsigned key) {
    if (key == ' ') {
        if (player.isPaused()) player.play();
        else player.pause();
    } else if (key == 'j') {
        player.seek(player.position() - 5);
    } else if (key == 'l') {
        player.seek(player.position() + 5);
    } else if (key == '0') {
        player.seek(0);
    }
}
