#pragma once

#include <mgfx/mgfx_video.h>

class SkCanvas;

class VideoDemo {
public:
    mgfx::VideoPlayer player;
    void render(SkCanvas* canvas);
    void keyDown(unsigned key);
};
