#include "raster.h"
#include "diagnostics.h"
#include "example_app.h"
#include "../examples/js_canvas/widget_input.h"
#include <mgfx/mgfx_js.h>
#include <include/core/SkBitmap.h>
#include <include/core/SkCanvas.h>

#include <cmath>
#include <fstream>
#include <sstream>
#include <vector>

namespace mgfx_cli {
namespace {

struct Input {
    int frame = 0;
    mgfx::Event event{};
};

bool readEvent(std::istringstream& line, Input& input) {
    using Type = mgfx::Event::Type;
    auto& e = input.event;
    std::string type;
    if (!(line >> input.frame >> type)) return false;

    auto point = [&](float& x, float& y) {
        return (line >> x >> y) && std::isfinite(x) && std::isfinite(y);
    };
    if (type == "mousemove") {
        e.motion = {};
        e.type = Type::MouseMotion;
        return point(e.motion.x, e.motion.y);
    }
    if (type == "mousedown" || type == "mouseup") {
        e.button = {};
        e.type = type == "mousedown" ? Type::MouseButtonDown : Type::MouseButtonUp;
        int button;
        if (!point(e.button.x, e.button.y) || !(line >> button) || button < 0 || button > 2)
            return false;
        e.button.down = type == "mousedown";
        e.button.button = static_cast<uint8_t>(button + 1); // DOM to SDL
        return true;
    }
    if (type == "wheel") {
        e.wheel = {};
        e.type = Type::MouseWheel;
        return point(e.wheel.mouseX, e.wheel.mouseY) && point(e.wheel.x, e.wheel.y);
    }
    if (type == "keydown" || type == "keyup") {
        e.key = {};
        e.type = type == "keydown" ? Type::KeyDown : Type::KeyUp;
        e.key.down = type == "keydown";
        std::string key;
        if (!(line >> key)) return false;
        if (key == "ArrowLeft") e.key.keycode = SDLK_LEFT;
        else if (key == "ArrowRight") e.key.keycode = SDLK_RIGHT;
        else if (key == "ArrowUp") e.key.keycode = SDLK_UP;
        else if (key == "ArrowDown") e.key.keycode = SDLK_DOWN;
        else if (key == "Space") e.key.keycode = SDLK_SPACE;
        else if (key == "Enter") e.key.keycode = SDLK_RETURN;
        else if (key == "Escape") e.key.keycode = SDLK_ESCAPE;
        else if (key == "Tab") e.key.keycode = SDLK_TAB;
        else if (key == "Backspace") e.key.keycode = SDLK_BACKSPACE;
        else if (key.size() == 1 && key[0] >= '!' && key[0] <= '~') e.key.keycode = key[0];
        else return false;
        return true;
    }
    return false;
}

bool readEvents(const std::string& path, int frames, std::vector<Input>& inputs) {
    std::ifstream file(path);
    int number = 0;
    for (std::string text; std::getline(file, text);) {
        ++number;
        std::istringstream line(text);
        line >> std::ws;
        if (line.eof() || line.peek() == '#') continue;
        Input input;
        std::string extra;
        if (!readEvent(line, input) || (line >> extra) || input.frame < 1 || input.frame > frames ||
            (!inputs.empty() && input.frame < inputs.back().frame)) {
            report("input", path + ":" + std::to_string(number) +
                   ": invalid input or out-of-order frame (1 to " + std::to_string(frames) + ")", path, number);
            return false;
        }
        inputs.push_back(input);
    }
    if (!file.eof() || file.bad()) {
        report("input", "Cannot read events from " + path, path);
        return false;
    }
    return true;
}

// The normal browser shim describes the GPU surface. Use the fixed-size
// Canvas2D backing store for both entry points and the host's virtual clock.
constexpr auto rasterGlobals = R"JS(
{
    delete navigator.gpu;
    Object.defineProperty(window, 'devicePixelRatio', {value: 1});
    canvas.getContext = type => type === '2d' ? ctx : null;
    const surface = document.querySelector('canvas');
    surface.width = canvas.width;
    surface.height = canvas.height;
    surface.getContext = canvas.getContext;
    globalThis.performance = {now: () => _performance_now(), timeOrigin: Date.now()};
}
)JS";

} // namespace

int runRaster(const std::filesystem::path& script, const mgfx::ArgParser& args,
              const mgfx::RunOptions& options, const std::string& events) {
    for (const char* flag : {"watch", "video", "fullscreen", "benchmark", "trace", "p5", "p5-sound"}) {
        if (args.wasProvided(flag)) {
            report("usage", std::string("--") + flag + " is unavailable with --backend raster");
            return 1;
        }
    }

    const int width = args.wasProvided("width") ? args.width() : 800;
    const int height = args.wasProvided("height") ? args.height() : 600;
    // The raster loop has no swapchain warmup. Capture the last frame unless
    // the caller explicitly selected a different one.
    const int frames = args.wasProvided("frames") ? args.frames() : args.screenshotFrame();
    const int capture = args.wasProvided("screenshot-frame") ? args.screenshotFrame() : frames;
    if (width <= 0 || height <= 0 || int64_t(width) * height > 64 * 1024 * 1024) {
        report("usage", "Raster dimensions must be positive and fit within 64 megapixels");
        return 1;
    }
    if (frames < 1 || capture < 1 || capture > frames || options.videoFPS < 1) {
        report("usage", "Expected positive --fps and 1 <= --screenshot-frame <= --frames");
        return 1;
    }
    if ((args.wasProvided("screenshot") && options.screenshotPath.empty()) ||
        options.jpegQuality < 1 || options.jpegQuality > 100) {
        report("usage", "Expected a screenshot path and --quality between 1 and 100");
        return 1;
    }
    std::vector<Input> inputs;
    if (args.wasProvided("events") && !readEvents(events, frames, inputs)) return 1;

    SkBitmap bitmap;
    if (!bitmap.tryAllocN32Pixels(width, height)) {
        report("render", "Failed to allocate raster canvas");
        return 1;
    }
    bitmap.eraseColor(SK_ColorTRANSPARENT);
    SkCanvas surface(bitmap);
    mgfx::Canvas2D canvas(&surface);
    const auto path = std::filesystem::absolute(script);
    mgfx::ResourceManager resources(path.parent_path().string());
    mgfx::WidgetContext widgets(nullptr);
    widgets.root()->setBounds({0, 0, static_cast<float>(width), static_cast<float>(height)});
    bool failed = false;
    int frame = 0;
    mgfx::JsContext js(nullptr);
    js.setErrorCallback([&](const std::string& message, const std::string& stack) {
        failed = true;
        scriptError(message, stack, script.string(), frame);
    });
    js.setBasePath(path.parent_path());
    js.setResourceManager(&resources);
    js.setCurrentCanvas(&canvas);
    js.setVirtualTime(0);
    mgfx::registerWidgetBindings(js, widgets);
    if (!js.executeScript(rasterGlobals) || !js.loadModule(path) || failed) return 1;

    auto next = inputs.begin();
    for (int i = 0; i < frames; ++i) {
        frame = i + 1;
        const double time = i * 1000.0 / options.videoFPS;
        js.setVirtualTime(time);
        while (next != inputs.end() && next->frame == frame) {
            js_canvas::dispatchWidgetEvent(widgets, next->event);
            js.dispatchEvent(next->event);
            ++next;
            if (failed) return 1;
        }
        js.processTimers();
        if (failed) return 1;
        js.processAnimationFrame(time);
        if (failed) return 1;
        {
            // Share the pixels, but keep the sketch's clip and transform off the UI.
            SkCanvas ui(bitmap);
            mgfx::Canvas2D overlay(&ui);
            widgets.drawAll(overlay);
            js.setOverlayCanvas(&overlay);
            js.callOverlayRender();
            js.setOverlayCanvas(nullptr);
        }
        if (failed) return 1;
        if (frame == capture && !options.screenshotPath.empty() &&
            !mgfx::Screenshot::save(bitmap.pixmap(), options.screenshotPath,
                                    options.jpegQuality, options.screenshotRegion))
            return 1;
    }
    return 0;
}

} // namespace mgfx_cli
