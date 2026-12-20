#include "../examples/widgets/widget_input.h"

using namespace mgfx;

struct Probe : Widget {
    using Widget::Widget;
    void draw(Canvas2D&) override {}
    Modifiers down, drag, up;
    bool onMouseDown(float, float, MouseButton, Modifiers mods) override {
        down = mods;
        return true;
    }
    void onMouseDrag(float, float, float, float, Modifiers mods) override { drag = mods; }
    bool onMouseUp(float, float, MouseButton, Modifiers mods) override {
        up = mods;
        return true;
    }
};

int main() {
    WidgetContext ctx(nullptr);
    ctx.root()->setBounds({0, 0, 100, 100});
    auto* probe = ctx.root()->createChild<Probe>(Rect(0, 0, 80, 80));
    Modifiers mods;
    Event e{};
    auto send = [&](Event::Type type) {
        e.type = type;
        widget_demo::dispatchInput(ctx, e, mods);
    };
    e.key.mod = KeyMod::LAlt | KeyMod::RShift;
    send(Event::Type::KeyDown);
    e.button = {};
    e.button.x = e.button.y = 10;
    e.button.button = 1;
    send(Event::Type::MouseButtonDown);
    e.motion = {};
    e.motion.x = e.motion.y = 20;
    send(Event::Type::MouseMotion);
    if (!probe->down.alt || !probe->down.shift || !probe->drag.alt || !probe->drag.shift) return 1;
    e.key = {};
    e.key.mod = KeyMod::LAlt;
    send(Event::Type::KeyUp);
    e.button = {};
    e.button.button = 1;
    send(Event::Type::MouseButtonUp);
    if (!probe->up.alt || probe->up.shift) return 2;
    send(Event::Type::WindowFocusLost);
    send(Event::Type::MouseButtonDown);
    return probe->down.any() ? 3 : 0;
}
