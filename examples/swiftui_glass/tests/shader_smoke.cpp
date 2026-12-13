#include "ShaderScene.h"
#include <mgfx/mgfx.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <set>
#include <vector>
#include <algorithm>
#include <iterator>

namespace {
void require(bool valid, const char* message) {
    if (!valid) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
struct Snapshot {
    uint64_t hash = 1469598103934665603ULL;
    int width = 0, height = 0;
    unsigned red = 0, green = 0, blue = 0;
    bool varied = false;
};
Snapshot snapshot(mgfx::Context& context, mgfx::Window* window, bool hostFrame = false) {
    Snapshot result;
    bool captured = false;
    mgfx::FrameCapture capture(context, window);
    capture.capture([&](const mgfx::FrameData& frame, bool success) {
        require(success && frame.pixels, "GPU readback");
        result.width = frame.width;
        result.height = frame.height;
        for (int y = 0; y < frame.height; ++y) {
            for (int x = 0; x < frame.width * 4; ++x) {
                result.hash ^= frame.pixels[y * frame.bytesPerRow + x];
                result.hash *= 1099511628211ULL;
            }
        }
        for (int y = 0; y < frame.height; ++y) {
            for (int x = 0; x < frame.width; ++x) {
                const auto* pixel = frame.pixels + y * frame.bytesPerRow + x * 4;
                if (pixel[0] != frame.pixels[0] || pixel[1] != frame.pixels[1] || pixel[2] != frame.pixels[2]) result.varied = true;
            }
        }
        // Bottom-right content must follow resize, not retain the old cull rect.
        const auto* pixel = frame.pixels + (frame.height - 2) * frame.bytesPerRow + (frame.width - 2) * 4;
        const bool bgra = frame.format == WGPUTextureFormat_BGRA8Unorm || frame.format == WGPUTextureFormat_BGRA8UnormSrgb;
        result.red = pixel[bgra ? 2 : 0];
        result.green = pixel[1];
        result.blue = pixel[bgra ? 0 : 2];
        captured = true;
    });
    context.invalidateAll();
    if (hostFrame) window->renderFrame();
    else context.runFrame();
    require(captured, "capture completes");
    return result;
}
}

int main(int argc, char** argv) {
    require(argc == 2, "pass the bundled shaders directory (or flow.sksl path)");
    const std::filesystem::path input(argv[1]);
    const bool gallery = std::filesystem::is_directory(input);
    const auto directory = gallery ? input : input.parent_path();
    std::ifstream file(gallery ? input / "flow.sksl" : input);
    const std::string source((std::istreambuf_iterator<char>(file)), {});
    require(!source.empty(), "bundled SkSL exists");
    mgfx::Config config;
    config.width = 480;
    config.height = 320;
    config.hidden = true;
    auto context = mgfx::Context::Create(config);
    require(context != nullptr, "GPU context");
    auto* window = context->windows()[0];
    ShaderScene scene;
    float time = 0;
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        scene.render(canvas, window->width(), window->height(),
                     window->pixelWidth(), window->pixelHeight(), time);
    });
    if (gallery) {
        std::vector<std::filesystem::path> presets;
        for (const auto& entry : std::filesystem::directory_iterator(directory)) {
            if (entry.path().extension() == ".sksl") presets.push_back(entry.path());
        }
        std::sort(presets.begin(), presets.end());
        require(presets.size() == 9, "all nine presets are bundled");
        std::set<uint64_t> outputs;
        for (const auto& path : presets) {
            std::ifstream presetFile(path);
            const std::string presetSource((std::istreambuf_iterator<char>(presetFile)), {});
            const auto diagnostic = scene.load(presetSource);
            if (!diagnostic.empty()) std::fprintf(stderr, "%s: %s\n", path.filename().c_str(), diagnostic.c_str());
            require(diagnostic.empty(), "preset compiles and binds");
            time = 0;
            const auto initial = snapshot(*context, window);
            require(initial.varied, "preset renders spatial detail");
            require(outputs.insert(initial.hash).second, "preset output is distinct");
            time = 1;
            const auto animatedPreset = snapshot(*context, window);
            require(animatedPreset.hash != initial.hash, "preset animates");
            require(snapshot(*context, window).hash == animatedPreset.hash, "preset holds at fixed time");
            const auto control = std::find_if(scene.parameters().begin(), scene.parameters().end(), [](const auto& parameter) {
                return !parameter.automatic && parameter.uniform.name != "hue";
            });
            require(control != scene.parameters().end(), "preset has a reflected shape control");
            const auto defaultValues = control->values;
            auto editedValues = defaultValues;
            editedValues[0] = control->minimum + (control->maximum - control->minimum) * .8f;
            require(scene.setUniform(control->uniform.name, editedValues), "reflected shape control");
            const auto shapePreset = snapshot(*context, window);
            require(shapePreset.hash != animatedPreset.hash, "preset shape control changes GPU output");
            require(scene.setUniform("hue", {.2f}), "reflected hue control");
            require(snapshot(*context, window).hash != shapePreset.hash, "preset hue control works");
            require(scene.setUniform(control->uniform.name, defaultValues), "restore shape control");
            require(scene.setUniform("hue", {.55f}), "restore hue");
            std::printf("PASS preset: %s\n", path.filename().c_str());
        }
    }
    time = 0;
    require(scene.load(source).empty(), "sample compiles");
    const auto first = snapshot(*context, window);
    time = 1;
    const auto animated = snapshot(*context, window);
    require(first.hash != animated.hash, "time animates the shader");
    require(snapshot(*context, window).hash == animated.hash, "fixed time holds the frame");
    require(scene.setUniform("frequency", {7}), "frequency control");
    const auto changedFrequency = snapshot(*context, window);
    require(changedFrequency.hash != animated.hash, "frequency binding changes output");
    require(scene.setUniform("hue", {.2f}), "hue control");
    const auto changedHue = snapshot(*context, window);
    require(changedHue.hash != changedFrequency.hash, "hue binding changes output");
    const auto error = scene.load("half4 main(float2 p) {\n return broken;\n}");
    require(error.find("2:") != std::string::npos, "compiler reports the source line");
    std::printf("Expected diagnostic: %s\n", error.c_str());
    require(snapshot(*context, window).hash == changedHue.hash, "bad edit preserves the last good effect");
    require(!scene.load("uniform float2 time; half4 main(float2 p) { return half4(time, 0, 1); }").empty(), "wrong binding type reports an error");
    require(!scene.load("uniform float gain; // @slider(2, 1, 0)\nhalf4 main(float2 p) { return half4(gain); }").empty(), "invalid slider ranges report an error");
    require(!scene.load("uniform shader child; half4 main(float2 p) { return child.eval(p); }").empty(), "unbound child reports an error");
    require(snapshot(*context, window).hash == changedHue.hash, "binding errors preserve the last good effect");
    require(scene.load("half4 main(float2 p) { return half4(1, 0, 1, 1); }").empty(), "valid edit recovers");
    const auto replacement = snapshot(*context, window);
    require(replacement.red > 245 && replacement.blue > 245 && replacement.green < 10, "replacement covers the canvas");
    require(scene.load("uniform float2 resolution; half4 main(float2 p) { return half4(p / resolution, 0, 1); }").empty(), "resolution shader compiles");
    window->setSizePixels(300, 180, 600, 360);
    const auto retina = snapshot(*context, window, true);
    require(retina.width == 600 && retina.height == 360, "host backing-pixel size is honored");
    require(retina.red > 245 && retina.green > 245 && retina.blue < 10, "logical coordinates cover Retina bounds");
    window->setSizePixels(420, 260, 420, 260);
    const auto resized = snapshot(*context, window, true);
    require(resized.width == 420 && resized.height == 260 && resized.red > 245 && resized.green > 245, "resize updates resolution and scale");
    require(scene.load(R"(
        uniform float gain; // @slider(0, 2, 0.5)
        uniform float3 tint; // @slider(0, 1, 0.5)
        uniform int mode; // @slider(0, 3, 1)
        uniform float weights[2]; // @slider(0, 1, 0.5)
        uniform float2x2 transform;
        half4 main(float2 p) {
            float2 v = transform * float2(weights[0], weights[1]);
            return half4(tint * gain + float3(v.x, v.y, float(mode) * 0.1), 1);
        }
    )").empty(), "custom scalar, vector, integer, array and matrix uniforms compile");
    require(scene.parameters().size() == 5, "all numeric uniforms are reflected without host uniforms");
    const auto customDefault = snapshot(*context, window);
    require(customDefault.red > 55 && customDefault.red < 75, "annotated scalar/vector defaults are bound");
    require(customDefault.blue > customDefault.red, "integer default is bound");
    require(scene.setUniform("gain", {1}), "custom scalar binding");
    require(scene.setUniform("tint", {0.6f, 0.1f, 0.1f}), "custom vector binding");
    require(scene.setUniform("mode", {2}), "custom integer binding");
    require(scene.setUniform("weights", {0.2f, 0.1f}), "custom array binding");
    require(scene.setUniform("transform", {1, 0, 0, 1}), "custom matrix binding");
    const auto customChanged = snapshot(*context, window);
    require(customChanged.hash != customDefault.hash && customChanged.red > 190 && customChanged.green > 40,
            "all reflected values reach GPU pixels");
    require(!scene.setUniform("gain", {1, 2}), "wrong component count rejected");
    require(!scene.setUniform("missing", {1}), "unknown uniform rejected");
    require(scene.load("half4 main(float2 p) { return half4(1); }").empty(), "uniform-free shader compiles");
    require(scene.parameters().empty(), "removed uniforms disappear from reflection");
    require(scene.load(source).empty(), "restore sample");
    window->setSkiaRenderCallback({});
    std::puts("PASS: shader reflection, annotated defaults, scalar/vector/integer/array/matrix GPU binding, presets, recovery, and Retina resize");
}
