#include "animation.h"
#include "visual_test.h"
#include "session.h"
#include <format>

namespace mgfx_cli {
namespace {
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
    for (const char* flag : {"watch", "live", "video", "fullscreen", "benchmark", "trace", "p5", "p5-sound"}) {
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
