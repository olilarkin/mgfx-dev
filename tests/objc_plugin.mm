// Each module links its own copy of the same static MGFX and SDL archives.
#include <mgfx/mgfx_context.h>
#include <mgfx/mgfx_webview.h>
#include <SDL3/SDL.h>

namespace {
std::unique_ptr<mgfx::Context> context;
int keyDowns = 0;
#ifdef MGFX_HAS_WEBVIEW
std::unique_ptr<mgfx::WebView> web;
bool received = false;
bool navigated = false;
#endif
}

extern "C" bool openEditor(void* parent) {
    mgfx::Config config;
    config.width = 240;
    config.height = 160;
    config.nativeView = parent;
    context = mgfx::Context::Create(config);
    if (!context || !context->isValid() || context->windowCount() != 1) return false;
    keyDowns = 0;
    context->windows().front()->setEventCallback([](const mgfx::Event& e) {
        if (e.type == mgfx::Event::Type::KeyDown) ++keyDowns;
    });
#ifdef MGFX_HAS_WEBVIEW
    web = std::make_unique<mgfx::WebView>();
    if (!web->open(parent, 0, 0, 120, 80)) return false;
    web->setInteractionEnabled(false);
    if (web->isInteractionEnabled()) return false;
    received = navigated = false;
    web->setMessageCallback([](const std::string& json) { received = json == "42"; });
    web->setContentLoadedCallback([] { navigated = true; });
    web->loadHTML("<script>window.mgfx.send(42)</script>");
#endif
    return true;
}

extern "C" bool editorReady() {
#ifdef MGFX_HAS_WEBVIEW
    return navigated && received;
#else
    return true;
#endif
}

extern "C" void closeEditor() {
#ifdef MGFX_HAS_WEBVIEW
    web.reset();
#endif
    context.reset();
}

extern "C" bool hasFocus() {
    return SDL_GetKeyboardFocus() == context->windows()[0]->sdlWindow();
}

extern "C" int pollEditor() {
    context->pollEvents();
    return keyDowns;
}
