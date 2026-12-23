// Hosts a Linux saver the way XScreenSaver's preview does: an X11 window of
// ours, handed over with -window-id or $XSCREENSAVER_WINDOW, and SIGTERM to end it.
// Checks for changing pixels before and after a resize and for a clean exit.
#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

static int ignoreErrors(Display*, XErrorEvent*) {
    return 0;
}

static void pump(Display* display) {
    while (XPending(display)) {
        XEvent event;
        XNextEvent(display, &event);
    }
}

static bool exited(pid_t pid, int& status) {
    return waitpid(pid, &status, WNOHANG) == pid;
}

static bool moving(Display* display, Window window, pid_t pid, int width, int height) {
    std::vector<unsigned long> previous;
    int status = 0;
    const auto deadline = Clock::now() + std::chrono::seconds(15);
    while (Clock::now() < deadline) {
        pump(display);
        if (exited(pid, status)) {
            std::fprintf(stderr, "Saver exited early with status %d\n", status);
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        XImage* image = XGetImage(display, window, 0, 0, width, height, AllPlanes, ZPixmap);
        if (!image)
            continue;
        std::vector<unsigned long> pixels;
        for (int i = 1; i < 10; ++i)
            for (int j = 1; j < 10; ++j)
                pixels.push_back(XGetPixel(image, width * i / 10, height * j / 10) & 0xffffff);
        XDestroyImage(image);
        bool varied = false;
        for (auto pixel : pixels)
            varied |= pixel != pixels.front();
        if (varied && !previous.empty() && previous != pixels)
            return true;
        if (varied)
            previous = pixels;
    }
    std::fprintf(stderr, "No moving %dx%d frames (varied frames: %s)\n", width, height,
                 previous.empty() ? "none" : "static");
    return false;
}

static bool preview(Display* display, const fs::path& saver, bool environment, const fs::path& temp) {
    Window window = XCreateSimpleWindow(display, DefaultRootWindow(display), 50, 50, 320, 180, 0, 0, 0);
    XStoreName(display, window, "MGFX saver preview");
    XMapWindow(display, window);
    XSync(display, False);
    auto id = std::to_string(window);
    char hex[32];
    std::snprintf(hex, sizeof hex, "0x%lx", window);

    pid_t pid = fork();
    if (pid == 0) {
        setenv("TMPDIR", temp.c_str(), 1);
        if (environment) {
            setenv("XSCREENSAVER_WINDOW", hex, 1);
            execl(saver.c_str(), saver.c_str(), "-root", nullptr);
        } else {
            unsetenv("XSCREENSAVER_WINDOW");
            execl(saver.c_str(), saver.c_str(), "--window-id", id.c_str(), nullptr);
        }
        _exit(127);
    }
    bool ok = pid > 0 && moving(display, window, pid, 320, 180);
    if (ok) {
        XResizeWindow(display, window, 420, 240);
        XSync(display, False);
        ok = moving(display, window, pid, 420, 240);
    }
    int status = -1;
    if (pid > 0) {
        if (!exited(pid, status)) {
            kill(pid, SIGTERM);
            const auto deadline = Clock::now() + std::chrono::seconds(5);
            while (!exited(pid, status) && Clock::now() < deadline)
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            if (!WIFEXITED(status) && !WIFSIGNALED(status)) {
                std::fprintf(stderr, "Saver ignored SIGTERM\n");
                kill(pid, SIGKILL);
                waitpid(pid, &status, 0);
                ok = false;
            }
        }
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            std::fprintf(stderr, "Saver exit status %d\n", status);
            ok = false;
        }
    }
    XDestroyWindow(display, window);
    XSync(display, False);
    if (!fs::is_empty(temp)) {
        std::fprintf(stderr, "Saver left files in %s\n", temp.c_str());
        ok = false;
    }
    return ok;
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "Usage: %s <saver>\n", argv[0]);
        return 1;
    }
    Display* display = XOpenDisplay(nullptr);
    if (!display) {
        std::fprintf(stderr, "No X11 display\n");
        return 1;
    }
    XSetErrorHandler(ignoreErrors);
    // Neither the source tree nor the working directory should supply the sketch.
    auto temp = fs::temp_directory_path() / ("mgfx saver test " + std::to_string(getpid()));
    fs::create_directories(temp);
    auto saver = fs::absolute(argv[1]);
    bool ok = preview(display, saver, false, temp) && preview(display, saver, true, temp);
    fs::remove_all(temp);
    XCloseDisplay(display);
    return ok ? 0 : 1;
}
