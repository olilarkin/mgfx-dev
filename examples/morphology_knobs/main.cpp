#include "../js_canvas/widget_input.h"
#include "example_app.h"
#include "mgfx.h"
#include "stage.h"

#include <SDL3/SDL.h>

#include <charconv>
#ifdef MGFX_HAS_IMGUI
#include "panel.h"
#endif

namespace studio {
float panelWidth(float width) {
#ifdef MGFX_HAS_IMGUI
    return std::min(354.f, width * .48f);
#else
    (void)width;
    return 0;
#endif
}

class Designer {
    mgfx::Window* window;
    Stage stage;
#ifdef MGFX_HAS_IMGUI
    Panel panel{stage};
#endif
    void layout() {
        float w = float(window->width());
        stage.layout(w - panelWidth(w), float(window->height()));
    }
    void input(const mgfx::Event& e) {
        using Type = mgfx::Event::Type;
        auto& ctx = stage.widgets;
#ifdef MGFX_HAS_IMGUI
        if (stage.view == View::Gallery) {
            if (e.type == Type::MouseButtonDown && e.button.button == 1) {
                int id = stage.hit(e.button.x, e.button.y);
                if (id >= -1)
                    panel.select(id);
            }
            if (e.type == Type::MouseWheel && e.wheel.y != 0)
                stage.page =
                    std::clamp(stage.page + (e.wheel.y > 0 ? -1 : 1), 0, stage.pages() - 1);
            return;
        }
#endif
        auto keys = SDL_GetModState();
        mgfx::Modifiers mods;
        mods.shift = (keys & SDL_KMOD_SHIFT) != 0;
        mods.alt = (keys & SDL_KMOD_ALT) != 0;
        mods.ctrl = (keys & SDL_KMOD_CTRL) != 0;
        mods.gui = (keys & SDL_KMOD_GUI) != 0;
        auto before = stage.knobs[0]->value();
        switch (e.type) {
            case Type::MouseMotion:
                ctx.dispatchMouseMove(e.motion.x, e.motion.y, mods);
                break;
            case Type::MouseButtonDown:
            case Type::MouseButtonUp:
                if (e.button.button == 1) {
                    if (e.type == Type::MouseButtonDown)
                        ctx.dispatchMouseDown(e.button.x, e.button.y, mgfx::MouseButton::Left,
                                              mods);
                    else
                        ctx.dispatchMouseUp(e.button.x, e.button.y, mgfx::MouseButton::Left, mods);
                }
                break;
            case Type::MouseWheel:
                ctx.dispatchMouseWheel(e.wheel.mouseX, e.wheel.mouseY, e.wheel.x, e.wheel.y, mods);
                break;
            case Type::KeyDown:
            case Type::KeyUp:
                js_canvas::dispatchWidgetEvent(ctx, e);
                break;
            default:
                return;
        }
        for (auto* k : stage.knobs) {
            if (k->value() != before) {
                stage.syncValue(k->value());
                break;
            }
        }
    }

public:
    Designer(mgfx::Window* win, const Design& d, float size, uint32_t background, float value)
        : window(win), stage(win, d) {
        stage.size = size;
        stage.background = background;
        stage.syncValue(value);
        layout();
        window->setSkiaRenderCallback([this](SkCanvas* canvas) {
            if (window->width() <= 0 || window->height() <= 0)
                return;
            layout();
            canvas->clear(stage.background);
            canvas->save();
            float scale = float(window->pixelWidth()) / window->width();
            canvas->scale(scale, scale);
            mgfx::Canvas2D c(canvas);
            stage.draw(c);
            canvas->restore();
        });
        window->setEventCallback([this](const mgfx::Event& e) { input(e); });
#ifdef MGFX_HAS_IMGUI
        window->setImGuiCallback(
            [this]() { panel.draw(window, panelWidth(float(window->width()))); });
#endif
    }
    mgfx::WidgetContext* widgetContext() { return &stage.widgets; }
};
}  // namespace studio

int main(int argc, char* argv[]) {
    using namespace studio;
    mgfx::ArgParser args("morphology_knob_demo", "Design, compare and export MGFX knobs");
    int material = 1, shape = -1, size = 340, tag = -1, frames = 101, seed = 0;
    float value = .65f;
    std::string bg, widgetName, jsonIn, jsonOut, svgOut, cppOut, pngOut;
    bool list = false;
    args.addInt("material", 'm', "Body finish (0 flat, 1-11 shaded)", &material);
    args.addInt("morphology", 'p', "Shape index (-1 procedural)", &shape);
    args.addInt("knob-size", 'k', "Preview or PNG frame size", &size);
    args.addFloat("value", 0, "Normalized value (0-1)", &value);
    args.addString("bg-color", 'b', "Faceplate colour (RRGGBB)", &bg);
    args.addString("load", 0, "Read a knob JSON file", &jsonIn);
    args.addInt("seed", 0, "Generate a deterministic variation", &seed);
    args.addString("save", 0, "Write JSON and exit", &jsonOut);
    args.addString("svg", 0, "Write SVG geometry and exit", &svgOut);
    args.addString("cpp", 0, "Write C++ factory and exit", &cppOut);
    args.addString("filmstrip", 0, "Write transparent vertical PNG and exit", &pngOut);
    args.addInt("steps", 0, "Filmstrip frames (1 for the given value)", &frames);
    args.addWidgetArgs(&tag, &widgetName, nullptr, &list);
    if (!args.parse(argc, argv))
        return args.help() ? 0 : 1;

    auto fail = [](const char* reason) {
        std::fprintf(stderr, "%s\n", reason);
        return 1;
    };
    if (shape < -1 || shape >= Morph::numPresets() || material < 0 ||
        material >= Design::materialCount || size < 8 || size > 2048 || !(value >= 0 && value <= 1))
        return fail("Invalid shape, finish, size or value");
    uint32_t background = 0xffe6e5e1;
    if (!bg.empty()) {
        auto end = bg.data() + bg.size();
        auto parsed = std::from_chars(bg.data(), end, background, 16);
        if (bg.size() != 6 || parsed.ec != std::errc{} || parsed.ptr != end)
            return fail("Expected RRGGBB");
        background |= 0xff000000;
    }
    Design d = initialDesign();
    if (!jsonIn.empty()) {
        auto loaded = load(jsonIn);
        if (!loaded)
            return fail(loaded.error.c_str());
        d = *loaded;
    }
    if (args.wasProvided("seed"))
        d.randomize(uint32_t(seed));
    if (args.wasProvided("morphology")) {
        d.morphology = shape;
        d.blend = 0;
    }
    if (args.wasProvided("material"))
        d.setPreset(Role::Body, material);

    if (!jsonOut.empty() && !save(jsonOut, d.toJSON()))
        return fail("Could not save JSON");
    if (!svgOut.empty() && !save(svgOut, svg(d)))
        return fail("Could not save SVG");
    if (!cppOut.empty() && !save(cppOut, cpp(d)))
        return fail("Could not save C++");
    if (!pngOut.empty() &&
        !filmstrip(pngOut, d, args.wasProvided("knob-size") ? size : 128, frames, value))
        return fail("Cannot export PNG (1-512 steps, up to 32 megapixels)");
    if (!jsonOut.empty() || !svgOut.empty() || !cppOut.empty() || !pngOut.empty())
        return 0;

    mgfx::Config config;
    config.title = "Knob designer";
    config.width = 1120;
    config.height = 800;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);
    args.startTracing();
    auto ctx = mgfx::Context::Create(config);
    if (!ctx)
        return 1;
    auto* window = ctx->windows()[0];
    Designer demo(window, d, float(size), background, value);
    if (list)
        mgfx::listWidgets(demo.widgetContext());
    else if (!args.screenshot().empty() && (tag >= 0 || !widgetName.empty())) {
        auto region = mgfx::getWidgetRegion(demo.widgetContext(), tag, widgetName);
        if (!region.valid)
            return fail("Unknown widget");
        mgfx::Screenshot screenshot(*ctx, window);
        screenshot.setCompletionCallback([window]() { window->close(); });
        screenshot.captureToFile(args.screenshot(), args.quality(), region);
        auto opts = args.toRunOptions();
        opts.screenshotPath.clear();
        opts.maxFrames = 0;
        ctx->run(opts);
    } else
        ctx->run(args.toRunOptions());
    args.stopTracing();
    return 0;
}
