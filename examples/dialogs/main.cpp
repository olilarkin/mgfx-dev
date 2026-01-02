#include "dialogs_test.h"
#include <iostream>

int main() {
    mgfx::Config config;
    config.title = "MGFX Dialogs Test";
    config.width = 500;
    config.height = 600;
    config.enableImGui = true;

    mgfx::Context ctx(config);

    DialogsTest test;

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
