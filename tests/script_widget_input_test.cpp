// Mouse events have no modifier field: widgets in scripts get the modifiers of
// the last key event, until the window loses the focus.
#include "../tools/cli/widget_input.h"

#include <mgfx/mgfx_controls_vector.h>

#include <cstdio>

using namespace mgfx;

struct Probe : Widget {
    using Widget::Widget;
    void draw(Canvas2D&) override {}
    Modifiers down, drag, up, wheel;
    bool onMouseDown(float, float, MouseButton, Modifiers mods) override {
        down = mods;
        return true;
    }
    void onMouseDrag(float, float, float, float, Modifiers mods) override { drag = mods; }
    bool onMouseUp(float, float, MouseButton, Modifiers mods) override {
        up = mods;
        return true;
    }
    bool onMouseWheel(float, float, float, float, Modifiers mods) override {
        wheel = mods;
        return true;
    }
};

static int failures = 0;
#define CHECK(condition) \
    if (!(condition)) { \
        std::fprintf(stderr, "line %d: %s\n", __LINE__, #condition); \
        ++failures; \
    }

int main() {
    WidgetContext ctx(nullptr);
    ctx.root()->setBounds({0, 0, 200, 100});
    auto* probe = ctx.root()->createChild<Probe>(Rect(0, 0, 80, 80));
    auto* knob = ctx.root()->createChild<VectorKnob>(Rect(100, 0, 180, 80));

    js_canvas::WidgetInput input;
    auto key = [&](Event::Type type, KeyMod mod, WidgetContext* widgets) {
        Event e{};
        e.type = type;
        e.key = {};
        e.key.mod = mod;
        input.dispatch(widgets, e);
    };
    auto button = [&](Event::Type type, float x, float y) {
        Event e{};
        e.type = type;
        e.button = {};
        e.button.x = x;
        e.button.y = y;
        e.button.button = 1;
        input.dispatch(&ctx, e);
    };
    auto move = [&](float x, float y) {
        Event e{};
        e.type = Event::Type::MouseMotion;
        e.motion = {};
        e.motion.x = x;
        e.motion.y = y;
        input.dispatch(&ctx, e);
    };
    auto wheel = [&](float x, float y) {
        Event e{};
        e.type = Event::Type::MouseWheel;
        e.wheel = {};
        e.wheel.mouseX = x;
        e.wheel.mouseY = y;
        e.wheel.y = 1;
        input.dispatch(&ctx, e);
    };
    using Type = Event::Type;

    key(Type::KeyDown, KeyMod::LAlt | KeyMod::RShift, &ctx);
    button(Type::MouseButtonDown, 10, 10);
    move(20, 20);
    wheel(20, 20);
    CHECK(probe->down.alt && probe->down.shift);
    CHECK(probe->drag.alt && probe->drag.shift);
    CHECK(probe->wheel.alt && probe->wheel.shift);

    // Releasing one key keeps the other
    key(Type::KeyUp, KeyMod::LAlt, &ctx);
    button(Type::MouseButtonUp, 20, 20);
    CHECK(probe->up.alt && !probe->up.shift);

    // The release may go to another window
    Event lost{};
    lost.type = Type::WindowFocusLost;
    input.dispatch(&ctx, lost);
    button(Type::MouseButtonDown, 10, 10);
    CHECK(!probe->down.any());
    button(Type::MouseButtonUp, 10, 10);

    // Fine control. The key goes down while no script is loaded.
    auto drag = [&] {
        knob->setValue(0.5);
        button(Type::MouseButtonDown, 140, 40);
        move(140, 30);
        button(Type::MouseButtonUp, 140, 30);
        return knob->value() - 0.5;
    };
    const double coarse = drag();
    key(Type::KeyDown, KeyMod::LShift, nullptr);
    const double fine = drag();
    CHECK(coarse > 0);
    CHECK(fine > 0 && fine < coarse / 2);
    return failures ? 1 : 0;
}
