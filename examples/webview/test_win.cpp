#include "mgfx_webview.h"
#include <windows.h>
#include <iostream>

// Exercise the real WebView2 runtime without an adapter or a visible window.
int main() {
    HWND parent = CreateWindowW(L"STATIC", L"MGFX test", WS_OVERLAPPEDWINDOW,
                                0, 0, 640, 480, nullptr, nullptr, nullptr, nullptr);
    if (!parent) return 1;
    mgfx::WebView view({.customUrlScheme = "test", .webRoot = "webview_web"});
    int ready = 0, loaded = 0;
    bool local = false, blocked = false, reply = false, key = false;
    view.setReadyCallback([&] { if (view.nativeHandle()) ++ready; });
    view.setNavigationCallback([&](const std::string& url) {
        if (url == "test://index.html") local = true;
        if (url.starts_with("https://blocked.invalid/")) blocked = true;
        return url.starts_with("test://") || url.starts_with("data:text/html;charset=utf-8;base64,");
    });
    view.registerHandler("echo", [](const std::string& args) { return args; });
    view.setKeyCallback([&](const mgfx::WebViewKeyEvent& e) { key = e.isDown && e.shift; });
    view.setMessageCallback([&](const std::string& json) {
        reply = json == R"({"value":42})";
        view.loadURL("https://blocked.invalid/");
    });
    view.setContentLoadedCallback([&] {
        if (++loaded == 1) {
            view.evaluateJS("document.title", [&](const std::string& title) {
                if (title == "MGFX WebView Demo")
                    view.loadHTML(R"(<script>
                        document.dispatchEvent(new KeyboardEvent('keydown', {shiftKey:true}));
                        mgfx.invoke('echo', {value:42}).then(async value => {
                            try { await mgfx.invoke('missing'); }
                            catch { mgfx.send(value); }
                        });
                    </script>)");
            });
        }
    });
    if (!view.open(parent, 0, 0, 100, 100)) return 1;
    view.close();
    if (!view.open(parent, 0, 0, 100, 100)) return 1;
    view.hide(true);
    view.setBounds(10, 10, 200, 200, 1.5f);
    view.hide(false);
    view.loadFile("index.html");

    const auto deadline = GetTickCount64() + 15000;
    while (!blocked && GetTickCount64() < deadline) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
    }
    view.close();
    DestroyWindow(parent);
    std::cout << "ready=" << ready << " loaded=" << loaded << " local=" << local
              << " blocked=" << blocked << " reply=" << reply << " key=" << key << '\n';
    return ready == 1 && loaded == 2 && local && blocked && reply && key ? 0 : 1;
}
