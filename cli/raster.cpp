#include "raster.h"
#include "typescript.h"
#include "animation.h"
#include "visual_test.h"
#include <format>
#include "diagnostics.h"
#include "example_app.h"
#include "../examples/js_canvas/widget_input.h"
#include <mgfx/mgfx_js.h>
#include <include/core/SkBitmap.h>
#include <include/core/SkCanvas.h>

#include <charconv>
#include <cmath>
#include <limits>
#include <iostream>
#include <span>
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

// Opt in for render jobs. Ordinary "run --backend raster" retains its
// ambient random stream and wall clock. Date arguments still parse normally.
constexpr auto deterministicGlobals = R"JS(
    const now = () => Math.floor(_performance_now());
    const NativeDate = Date;
    NativeDate.now = now;
    globalThis.Date = new Proxy(NativeDate, {
        apply() { return new NativeDate(now()).toString(); },
        construct(target, args, ctor) {
            return Reflect.construct(target, args.length ? args : [now()], ctor);
        }
    });
    performance.timeOrigin = 0;
    // Mulberry32 uses 32-bit integer operations on every engine.
    Math.random = () => {
        let n = state = (state + 0x6d2b79f5) | 0;
        n = Math.imul(n ^ (n >>> 15), n | 1);
        n ^= n + Math.imul(n ^ (n >>> 7), n | 61);
        return ((n ^ (n >>> 14)) >>> 0) / 4294967296;
    };
}
)JS";

class Session {
public:
    bool load(const std::filesystem::path& script, const RenderOptions& options) {
        if (!bitmap.tryAllocN32Pixels(options.width, options.height)) {
            report("render", "Failed to allocate raster canvas");
            return false;
        }
        bitmap.eraseColor(SK_ColorTRANSPARENT);
        surface = std::make_unique<SkCanvas>(bitmap);
        canvas = std::make_unique<mgfx::Canvas2D>(surface.get());
        const auto path = std::filesystem::absolute(script);
        resources = std::make_unique<mgfx::ResourceManager>(path.parent_path().string());
        widgets.root()->setBounds({0, 0, static_cast<float>(options.width), static_cast<float>(options.height)});
        js.setErrorCallback([this, entry = script.string()](const std::string& message, const std::string& stack) {
            failed = true;
            scriptError(message, stack, entry, frame);
        });
        js.setBasePath(path.parent_path());
        js.setResourceManager(resources.get());
        js.setCurrentCanvas(canvas.get());
        js.setVirtualTime(0);
        mgfx::registerWidgetBindings(js, widgets);
        if (!js.executeScript(rasterGlobals)) return false;
        if (options.seed && !js.executeScript("{ let state = " + std::to_string(*options.seed) + ";" +
                                               deterministicGlobals)) return false;
        return options.preset.prepare(js) && loadSketch(js, path) && options.preset.check(js) && !failed;
    }

    bool step(double time, std::span<const Input> inputs) {
        ++frame;
        js.setVirtualTime(time);
        for (const auto& input : inputs) {
            js_canvas::dispatchWidgetEvent(widgets, input.event);
            js.dispatchEvent(input.event);
            if (failed) return false;
        }
        js.processTimers();
        if (failed) return false;
        js.processAnimationFrame(time);
        if (failed) return false;
        // Keep the sketch's clip and transform off the UI.
        SkCanvas ui(bitmap);
        mgfx::Canvas2D overlay(&ui);
        widgets.drawAll(overlay);
        js.setOverlayCanvas(&overlay);
        js.callOverlayRender();
        js.setOverlayCanvas(nullptr);
        return !failed;
    }

    SkBitmap bitmap;
    int frame = 0;
    bool failed = false;
    std::unique_ptr<SkCanvas> surface;
    std::unique_ptr<mgfx::Canvas2D> canvas;
    std::unique_ptr<mgfx::ResourceManager> resources;
    mgfx::WidgetContext widgets{nullptr};
    mgfx::JsContext js{nullptr};
};

template<typename Consumer>
int drive(const std::filesystem::path& script, const RenderOptions& settings, Consumer consume) {
    std::vector<Input> inputs;
    if (!settings.events.empty() && !readEvents(settings.events, settings.frames, inputs)) return 1;
    Session session;
    if (!session.load(script, settings)) return 1;
    std::span<const Input> pending(inputs);
    for (int i = 0; i < settings.frames; ++i) {
        size_t count = 0;
        while (count < pending.size() && pending[count].frame == i + 1) ++count;
        double time = i * 1000.0 / settings.fps;
        if (settings.seconds && i + 1 == settings.frames) time = *settings.seconds * 1000;
        if (!session.step(time, pending.first(count)) || !consume(session.bitmap.pixmap(), session.frame))
            return 1;
        pending = pending.subspan(count);
    }
    return settings.preset.save(session.js) ? 0 : 1;
}

template<typename T>
T number(const std::string& value, const std::string& flag) {
    T result{};
    const auto end = value.data() + value.size();
    auto [ptr, error] = std::from_chars(value.data(), end, result);
    if (error != std::errc{} || ptr != end || !std::isfinite(result))
        throw std::runtime_error("Invalid value for " + flag);
    return result;
}

} // namespace

RenderOptions parseRender(const std::vector<std::string>& args, bool testing) {
    RenderOptions result;
    result.seed = 0;
    bool frames = false;
    std::optional<double> duration;
    for (size_t i = 0; i < args.size(); ++i) {
        const auto& flag = args[i];
        if (testing && flag == "--json") { result.json = true; continue; }
        if (++i == args.size() || args[i].empty()) throw std::runtime_error("Missing value for " + flag);
        const auto& value = args[i];
        if (testing && flag == "--reference") result.reference = value;
        else if (testing && flag == "--diff") result.diff = value;
        else if (testing && flag == "--tolerance") result.tolerance = number<int>(value, flag);
        else if (testing && flag == "--max-different-pixels") result.allowed = number<int>(value, flag);
        else if (!testing && (flag == "-o" || flag == "--output")) result.output = value;
        else if (flag == "--params") result.preset.input = value;
        else if (flag == "--save-params") result.preset.output = value;
        else if (flag == "--events") result.events = value;
        else if (flag == "--seed") result.seed = number<uint32_t>(value, flag);
        else if (flag == "--width") result.width = number<int>(value, flag);
        else if (flag == "--height") result.height = number<int>(value, flag);
        else if (flag == "--fps") result.fps = number<int>(value, flag);
        else if (flag == "--duration") duration = number<double>(value, flag);
        else if (flag == "--time") result.seconds = number<double>(value, flag);
        else if (flag == "--frames") {
            frames = true;
            result.frames = number<int>(value, flag);
        } else throw std::runtime_error("Unknown render option " + flag);
    }
    if (result.width <= 0 || result.height <= 0 || int64_t(result.width) * result.height > 64 * 1024 * 1024)
        throw std::runtime_error("Expected positive dimensions up to 64 megapixels");
    if (result.fps < 1 || result.frames < 1) throw std::runtime_error("Expected positive --fps and --frames");
    if (testing) {
        if (result.reference.empty()) throw std::runtime_error("Expected --reference");
        if (result.allowed < 0 || result.tolerance < 0 || result.tolerance > 255)
            throw std::runtime_error("Expected tolerance 0..255 and nonnegative pixel allowance");
        if (!result.diff.empty() && (!result.diff.ends_with(".png") ||
            (fs::exists(result.diff) && fs::equivalent(result.diff, result.reference))))
            throw std::runtime_error("Choose a separate PNG diff path");
    } else if (result.output.empty()) throw std::runtime_error("Expected -o output path");
    result.movie = result.output.ends_with(".mp4") || result.output.ends_with(".gif");
    result.sequence = result.output.find("{frame}");
    if (result.sequence != std::string::npos && !result.output.ends_with(".png"))
        throw std::runtime_error("Use {frame} with a PNG sequence");
    const bool animated = result.movie || result.sequence != std::string::npos;
    if (animated && result.seconds) throw std::runtime_error("Use --duration or --frames for animation");
    if (duration) {
        const double count = *duration * result.fps;
        if (!animated || frames || count <= 0 || count > std::numeric_limits<int>::max())
            throw std::runtime_error("Expected positive --duration for animation without --frames");
        result.frames = std::max(1, static_cast<int>(std::ceil(std::nextafter(count, 0.0))));
    }
    if (result.seconds) {
        const double steps = *result.seconds * result.fps;
        if (frames || steps < 0 || steps > std::numeric_limits<int>::max() - 1)
            throw std::runtime_error("Use non-negative --time without --frames");
        result.frames = static_cast<int>(std::ceil(std::nextafter(steps, 0.0))) + 1;
    }
    return result;
}

int render(const std::filesystem::path& script, const RenderOptions& options) {
    if (std::filesystem::exists(options.output) && std::filesystem::equivalent(script, options.output))
        throw std::runtime_error("Output overlaps the sketch");
    if (jsonDiagnostics() && mgfx::JsContext::defaultEngineType() == mgfx::JsEngineType::JavaScriptCore)
        std::cerr.setstate(std::ios_base::failbit);
    std::optional<ProtocolOutput> replies;
    if (options.json) replies.emplace();
    std::optional<Animation> encoder;
    if (options.movie) encoder.emplace(options.output, options.width, options.height, options.fps);
    int status = drive(script, options, [&](const SkPixmap& image, int frame) {
        if (!options.reference.empty())
            return frame != options.frames || compare(image, options, replies ? &*replies : nullptr);
        if (encoder) {
            encoder->append(image);
            return true;
        }
        if (options.sequence != std::string::npos) {
            auto path = options.output;
            path.replace(options.sequence, 7, std::format("{:06}", frame));
            return mgfx::Screenshot::save(image, path, 90);
        }
        return frame != options.frames || mgfx::Screenshot::save(image, options.output, 90);
    });
    if (!status && encoder) encoder->finish();
    return status;
}

int runRaster(const std::filesystem::path& script, const mgfx::ArgParser& args,
              const mgfx::RunOptions& options, const std::string& events, const Preset& preset) {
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
    RenderOptions settings;
    settings.width = width;
    settings.height = height;
    settings.frames = frames;
    settings.fps = options.videoFPS;
    settings.preset = preset;
    settings.events = events;
    if (args.wasProvided("events") && events.empty()) {
        report("input", "Expected an events path");
        return 1;
    }
    return drive(script, settings, [&](const SkPixmap& image, int frame) {
        return frame != capture || options.screenshotPath.empty() ||
               mgfx::Screenshot::save(image, options.screenshotPath, options.jpegQuality, options.screenshotRegion);
    });
}

} // namespace mgfx_cli
