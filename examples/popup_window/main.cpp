#include "popup_window_demo.h"
#include "example_app.h"
#include "mgfx_context.h"

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("popup_window_demo", "Popup window demonstration");
    bool autoPopup = false;
    args.addFlag("auto-popup", 'p', "Open popup automatically on start", &autoPopup);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "Popup Window Demo";
    config.width = 600;
    config.height = 400;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* mainWindow = ctx->windows()[0];

    PopupWindowDemo demo(*ctx);

    // Auto-open popup for testing
    if (autoPopup) {
        int winX, winY;
        mainWindow->getPosition(winX, winY);
        demo.openPopup(winX + 100, winY + 100);
    }

    mainWindow->setSkiaRenderCallback([&](SkCanvas* canvas) {
        demo.onMainRender(canvas);
    });

    mainWindow->setEventCallback([&](const mgfx::Event& event) {
        demo.onMainEvent(event);
    });

    ctx->run(args.toRunOptions());
    return 0;
}
