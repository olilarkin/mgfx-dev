#pragma once

#include "mgfx_waveform.h"
#include <string>
#include <memory>

class SkCanvas;

namespace mgfx {
class Context;
class Window;
struct Event;
}

class WaveformDemo {
public:
    WaveformDemo(mgfx::Context& ctx, mgfx::Window* window);
    ~WaveformDemo();

    void loadFile(const std::string& path);
    void render(SkCanvas* canvas);
    void handleEvent(const mgfx::Event& event);

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    mgfx::WaveformEditor editor_;
    std::string currentFilePath_;
    std::string statusMessage_;
};
