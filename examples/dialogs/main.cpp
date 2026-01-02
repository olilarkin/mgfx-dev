#include "dialogs_test.h"
#include <SDL3/SDL.h>
#include <iostream>

int main() {
    mgfx::Config config;
    config.title = "MGFX Dialogs Test";
    config.width = 500;
    config.height = 600;
    config.enableImGui = true;

    mgfx::Context ctx(config);

    DialogsTest test;

    // Get native window handle for dialogs
    if (auto* window = ctx.primaryWindow()) {
        SDL_Window* sdlWindow = window->sdlWindow();
        if (sdlWindow) {
#ifdef __APPLE__
            // On macOS, get the NSView from SDL window properties
            void* nsView = SDL_GetPointerProperty(
                SDL_GetWindowProperties(sdlWindow),
                SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,
                nullptr
            );
            test.setNativeWindow(nsView);
#elif defined(_WIN32)
            // On Windows, get the HWND
            void* hwnd = SDL_GetPointerProperty(
                SDL_GetWindowProperties(sdlWindow),
                SDL_PROP_WINDOW_WIN32_HWND_POINTER,
                nullptr
            );
            test.setNativeWindow(hwnd);
#else
            test.setNativeWindow(nullptr);
#endif
        }
    }

    ctx.setRenderCallback([&](WGPURenderPassEncoder encoder) {
        test.onRender(encoder);
    });

    ctx.setEventCallback([&](const mgfx::Event& event) {
        test.onEvent(event);
    });

#ifdef MGFX_HAS_IMGUI
    ctx.setImGuiCallback([&]() {
        test.onImGui();
    });
#endif

    std::cout << "MGFX Dialogs Test\n";
    std::cout << "=================\n";
    std::cout << "Use the ImGui window to test various dialog functions.\n\n";

    ctx.run();

    return 0;
}
