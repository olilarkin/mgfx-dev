// Two plugin instances in one binary share SDL but poll on independent UI timers.
#include <mgfx/mgfx_context.h>
#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

using Type = mgfx::Event::Type;

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", message);
        std::exit(1);
    }
}

void push(SDL_Event event) {
    check(SDL_PushEvent(&event), "queue test input");
}

void button(mgfx::Window* window, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.windowID = window->id();
    e.button.button = SDL_BUTTON_LEFT;
    e.button.down = down;
    push(e);
}

} // namespace

int main() {
    mgfx::ContextOptions options;
    options.pluginMode = true;
    auto a = mgfx::Context::Create(options);
    auto b = mgfx::Context::Create(options);
    check(a && b, "create two contexts");
    mgfx::Config config;
    config.width = config.height = 96;
    config.hidden = true;
    auto* left = a->createWindow(config);
    auto* right = b->createWindow(config);
    check(left && right, "create both editors");
    a->pollEvents();
    b->pollEvents();

    std::string first, second;
    int themes = 0;
    auto listen = [](mgfx::Window* w, std::string& log) {
        w->setEventCallback([w, &log](const mgfx::Event& e) {
            check(!e.windowID || e.windowID == w->id(), "wrong target");
            switch (e.type) {
            case Type::MouseButtonDown: log += '+'; break;
            case Type::MouseButtonUp: log += '-'; break;
            case Type::KeyDown: log += 'k'; break;
            case Type::SystemThemeChanged: log += '*'; break;
            case Type::TextInput: log += e.text.text; break;
            case Type::TextEditing: log += e.edit.text; break;
            case Type::DropFile:
                log += e.drop.source;
                log += e.drop.data;
                break;
            case Type::ClipboardUpdate:
                if (e.clipboard.numMimeTypes == 1) log += e.clipboard.mimeTypes[0];
                break;
            case Type::WindowCloseRequested: log += '!'; break;
            default: break;
            }
        });
    };
    listen(left, first);
    listen(right, second);
    for (auto* ctx : {a.get(), b.get()}) {
        ctx->setGlobalEventCallback([&](const mgfx::Event& e) {
            if (e.type == Type::SystemThemeChanged) ++themes;
        });
    }

    SDL_Window* foreign = SDL_CreateWindow("Host", 96, 96, SDL_WINDOW_HIDDEN);
    check(foreign != nullptr, "create a non-MGFX window");
    SDL_Event input{};
    input.type = SDL_EVENT_KEY_DOWN;
    push(input);
    input = {};
    input.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    push(input);
    input.button.windowID = SDL_GetWindowID(foreign);
    push(input);
    SDL_Event custom{};
    custom.type = SDL_RegisterEvents(1);
    check(custom.type != 0, "reserve host event");
    push(custom);
    a->pollEvents();
    b->pollEvents();
    check(first.empty() && second.empty(), "do not broadcast untargeted input");
    SDL_Event queued{};
    check(SDL_PeepEvents(&queued, 1, SDL_GETEVENT, input.type, input.type) == 1 &&
          queued.button.windowID == input.button.windowID, "leave foreign input in SDL");
    check(SDL_PeepEvents(&queued, 1, SDL_GETEVENT, custom.type, custom.type) == 1,
          "leave host-defined events in SDL");
    SDL_DestroyWindow(foreign);

    for (bool reverse : {false, true}) {
        auto* early = reverse ? b.get() : a.get();
        auto* late = reverse ? a.get() : b.get();
        first.clear();
        second.clear();
        themes = 0;
        button(right, true);
        button(left, true);
        SDL_Event theme{};
        theme.type = SDL_EVENT_SYSTEM_THEME_CHANGED;
        push(theme);
        early->pollEvents();
        check((reverse ? first : second).empty() && themes == 1, "defer peer callbacks");
        button(left, false);
        button(right, false);
        late->pollEvents();
        early->pollEvents();
        late->pollEvents();
        check(first == "+*-" && second == "+*-" && themes == 2,
              "keep press, broadcast and release ordered and deliver once");
    }

    // Change the source buffers and poll again before B gets a turn.
    first.clear();
    second.clear();
    char text[] = "t", edit[] = "e", source[] = "s", data[] = "d", mime[] = "m";
    const char* types[] = {mime, nullptr};
    SDL_Event e{};
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.windowID = right->id();
    e.text.text = text;
    push(e);
    e = {};
    e.type = SDL_EVENT_TEXT_EDITING;
    e.edit.windowID = right->id();
    e.edit.text = edit;
    push(e);
    e = {};
    e.type = SDL_EVENT_DROP_FILE;
    e.drop.windowID = right->id();
    e.drop.source = source;
    e.drop.data = data;
    push(e);
    e = {};
    e.type = SDL_EVENT_CLIPBOARD_UPDATE;
    e.clipboard.num_mime_types = 1;
    e.clipboard.mime_types = types;
    push(e);
    a->pollEvents();
    text[0] = edit[0] = source[0] = data[0] = mime[0] = 'x';
    types[0] = "other";
    a->pollEvents();
    b->pollEvents();
    check(first == "m" && second == "tesdm", "own deferred strings and lists");

    // A callback may retire a peer before it consumes its snapshot.
    first.clear();
    second.clear();
    left->setEventCallback([&](const mgfx::Event& event) {
        if (event.type != Type::MouseButtonDown) return;
        right->close();
        b->flushPendingWindowDestruction();
        right = b->createWindow(config);
        check(right != nullptr, "replace B in A callback");
        listen(right, second);
        button(left, false);
        a->pollEvents();
        check(first.empty(), "no reentrant callback");
        first += '+';
    });
    button(right, true);
    button(left, true);
    a->pollEvents();
    listen(left, first);
    b->pollEvents();
    a->pollEvents();
    check(first == "+-" && second.empty(), "stale event cannot reach replacement");

    e = {};
    e.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    e.window.windowID = right->id();
    push(e);
    a->pollEvents();
    check(!right->shouldClose(), "peer poll cannot close the editor");
    b->pollEvents();
    check(second == "!" && !b->windowCount(), "owner handles close exactly once");
    b.reset();
    button(left, true);
    a->pollEvents();
    check(first == "+-+", "survivor still polls");
    return 0;
}
