// The little Xlib a Linux saver needs to follow a window it doesn't own.
// libX11 is loaded at run time, like SDL does, so the CLI still starts on
// systems without it and savers can run in a Wayland window of their own.
#include "X11Window.h"

#include <X11/Xlib.h>
#include <dlfcn.h>

namespace {
struct Xlib {
    void* library = nullptr;
    Display* display = nullptr;
    decltype(&XOpenDisplay) openDisplay = nullptr;
    decltype(&XCloseDisplay) closeDisplay = nullptr;
    decltype(&XGetWindowAttributes) getWindowAttributes = nullptr;
    decltype(&XDefaultRootWindow) defaultRootWindow = nullptr;
    decltype(&XSetErrorHandler) setErrorHandler = nullptr;
} x;

int ignoreErrors(Display*, XErrorEvent*) {
    // A preview window can disappear before XScreenSaver stops the saver.
    // GetWindowAttributes then fails and the saver exits normally.
    return 0;
}

template <typename T>
bool load(T& function, const char* name) {
    function = reinterpret_cast<T>(dlsym(x.library, name));
    return function != nullptr;
}
}  // namespace

namespace mgfx_saver::x11 {
bool open() {
    if (x.display)
        return true;
    if (!x.library)
        x.library = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
    if (!x.library || !load(x.openDisplay, "XOpenDisplay") || !load(x.closeDisplay, "XCloseDisplay") ||
        !load(x.getWindowAttributes, "XGetWindowAttributes") ||
        !load(x.defaultRootWindow, "XDefaultRootWindow") || !load(x.setErrorHandler, "XSetErrorHandler"))
        return false;
    // Process-wide. SDL swaps in its own handlers only temporarily and restores this one.
    x.setErrorHandler(ignoreErrors);
    x.display = x.openDisplay(nullptr);
    return x.display != nullptr;
}

void close() {
    if (x.display)
        x.closeDisplay(x.display);
    x.display = nullptr;
}

unsigned long rootWindow() {
    return x.display ? x.defaultRootWindow(x.display) : 0;
}

bool size(unsigned long window, int& width, int& height) {
    XWindowAttributes attributes{};
    if (!x.display || !x.getWindowAttributes(x.display, window, &attributes))
        return false;
    width = attributes.width;
    height = attributes.height;
    return true;
}
}  // namespace mgfx_saver::x11
