// Input routing and JS widget lifetime across independent script hosts.
#include "../tools/cli/widget_input.h"

#include <mgfx/mgfx_controls_vector.h>
#ifdef MGFX_HAS_JS
#include <mgfx/mgfx_js.h>
#endif
#include <SDL3/SDL_keycode.h>

#include <cstdio>

using namespace mgfx;

// Keep the header-only translation in sync with SDL, including in hosts
// that consume the binary framework without installing SDL headers.
using js_canvas::sdlToWidgetKey;
static_assert(sdlToWidgetKey(SDLK_TAB) == WidgetKey::Tab);
static_assert(sdlToWidgetKey(SDLK_RETURN) == WidgetKey::Enter);
static_assert(sdlToWidgetKey(SDLK_SPACE) == WidgetKey::Space);
static_assert(sdlToWidgetKey(SDLK_ESCAPE) == WidgetKey::Escape);
static_assert(sdlToWidgetKey(SDLK_UP) == WidgetKey::Up);
static_assert(sdlToWidgetKey(SDLK_DOWN) == WidgetKey::Down);
static_assert(sdlToWidgetKey(SDLK_LEFT) == WidgetKey::Left);
static_assert(sdlToWidgetKey(SDLK_RIGHT) == WidgetKey::Right);
static_assert(sdlToWidgetKey(SDLK_HOME) == WidgetKey::Home);
static_assert(sdlToWidgetKey(SDLK_END) == WidgetKey::End);
static_assert(sdlToWidgetKey(SDLK_PAGEUP) == WidgetKey::PageUp);
static_assert(sdlToWidgetKey(SDLK_PAGEDOWN) == WidgetKey::PageDown);
static_assert(sdlToWidgetKey(SDLK_UNKNOWN) == WidgetKey::Unknown);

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

#ifdef MGFX_HAS_JS
static void checkWidgetBindings() {
    WidgetContext first(nullptr), second(nullptr);
    JsContext a(nullptr);
    registerWidgetBindings(a, first);
    const char* script = R"(
        const knob = mgfx.root.createKnob();
        knob.tag = 7;
        let changes = 0;
        knob.onValueChange = () => ++changes;
    )";
    CHECK(a.executeScript(script));
    {
        JsContext b(nullptr);
        registerWidgetBindings(b, second);
        CHECK(b.executeScript(script));
        CHECK(a.executeScript("mgfx.root.createButton().tag = 8; knob.value = 0.5;"));
        CHECK(first.widgetWithTag(8) != nullptr);
        CHECK(second.widgetWithTag(8) == nullptr);
        CHECK(a.executeScript("if (changes !== 1 || mgfx.getWidgetByTag(7).value !== 0.5) throw Error('first');"));
        CHECK(b.executeScript("if (changes !== 0 || knob.value !== 0) throw Error('second');"));
    }
    // The second tree outlives its engine. Its old callback must be inert,
    // while the first tree must still be usable.
    auto* oldKnob = second.widgetWithTag(7);
    CHECK(oldKnob != nullptr);
    if (oldKnob) oldKnob->setDirty();
    CHECK(a.executeScript("knob.value = 0.75; if (changes !== 2) throw Error('survivor');"));
}
#endif

int main() {
#ifdef MGFX_HAS_JS
    checkWidgetBindings();
#endif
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

    // Pointer events use the last key modifiers until the window loses focus.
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
