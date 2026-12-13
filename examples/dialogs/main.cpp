#include "dialogs_test.h"
#include "example_app.h"
#include <SDL3/SDL.h>
#include <iostream>

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("dialogs_test", "Native dialog testing");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "MGFX Dialogs Test";
    config.width = 500;
    config.height = 600;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];

    DialogsTest test;

    // Get native window handle for dialogs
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
#elif defined(__linux__)
        // On Linux, dialogs belong to the SDL window
        test.setNativeWindow(sdlWindow);
#else
        test.setNativeWindow(nullptr);
#endif
    }

    window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
        test.onRender(encoder);
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        test.onEvent(event);
    });

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        test.onImGui();
    });
#endif

    std::cout << "MGFX Dialogs Test\n";
    std::cout << "=================\n";
    std::cout << "Use the ImGui window to test various dialog functions.\n\n";

    ctx->run(args.toRunOptions());

    return 0;
}
