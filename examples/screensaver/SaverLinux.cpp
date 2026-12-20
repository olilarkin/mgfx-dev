// Linux screen saver host for mgfx compile --screensaver.
//
// The saver follows the conventions of XScreenSaver hacks, so it can be
// listed in ~/.xscreensaver or run by any locker that supplies a window:
//   -root             draw into $XSCREENSAVER_WINDOW, else the root window
//   -window-id ID     draw into an existing X11 window (decimal or 0x hex)
//   -window           open a regular resizable window
// Without these it opens a full-screen window of its own and exits on input,
// which suits Wayland idle daemons such as hypridle or swayidle.
#include "RasterSketch.h"
#include "X11Window.h"
#include "bundle.h"

#include <SDL3/SDL.h>
#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <thread>

namespace {
volatile std::sig_atomic_t stopRequested = 0;

void requestStop(int) {
    stopRequested = 1;
}

// Input dismisses a full-screen saver. A window that has just appeared or gone
// full screen moves under a still pointer, so motion counts only after a short
// grace period and a few pixels of travel.
struct Dismissal {
    double armed = saverTime() + 1.0;
    bool hasOrigin = false;
    float x = 0, y = 0;

    bool press() const { return saverTime() > armed; }
    bool motion(float px, float py) {
        if (!hasOrigin || saverTime() <= armed) {
            hasOrigin = true;
            x = px;
            y = py;
            return false;
        }
        return std::abs(px - x) > 8 || std::abs(py - y) > 8;
    }
    bool operator()(const mgfx::Event& event) {
        using Type = mgfx::Event::Type;
        switch (event.type) {
            case Type::KeyDown:
            case Type::MouseButtonDown:
            case Type::MouseWheel:
            case Type::FingerDown:
            case Type::PenDown:
                return press();
            case Type::MouseMotion:
                return motion(event.motion.x, event.motion.y);
            default:
                return false;
        }
    }
    bool operator()(const SDL_Event& event) {
        switch (event.type) {
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_WHEEL:
            case SDL_EVENT_FINGER_DOWN:
            case SDL_EVENT_PEN_DOWN:
                return press();
            case SDL_EVENT_MOUSE_MOTION:
                return motion(event.motion.x, event.motion.y);
            default:
                return false;
        }
    }
};

// Shows Skia raster frames through SDL's software framebuffer, which uses
// XPutImage or XShm for an X11 window and shared memory on Wayland.
struct Presenter {
    SDL_Window* window = nullptr;
    int width = 0, height = 0;  // Size of a wrapped X11 window when it was wrapped

    explicit Presenter(const LinuxView& view) {
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
            throw std::runtime_error(std::string("Cannot initialize SDL video: ") + SDL_GetError());
        if (view.window) {
            auto props = SDL_CreateProperties();
            SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X11_WINDOW_NUMBER,
                                  static_cast<Sint64>(view.window));
            window = SDL_CreateWindowWithProperties(props);
            SDL_DestroyProperties(props);
            width = view.width;
            height = view.height;
        } else {
            window = SDL_CreateWindow("MGFX Sketch", 960, 540,
                                      SDL_WINDOW_RESIZABLE | (view.fullscreen ? SDL_WINDOW_FULLSCREEN : 0));
        }
        if (!window) {
            std::string error = SDL_GetError();
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
            throw std::runtime_error("Cannot create saver window: " + error);
        }
    }
    ~Presenter() {
        SDL_DestroyWindow(window);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
    Presenter(const Presenter&) = delete;
    Presenter& operator=(const Presenter&) = delete;

    void present(SkBitmap& pixels) {
        auto* target = SDL_GetWindowSurface(window);
        if (!target)
            throw std::runtime_error(std::string("No saver framebuffer: ") + SDL_GetError());
        // N32 is BGRA in memory on little-endian Linux, which SDL calls ARGB8888.
        auto* source = SDL_CreateSurfaceFrom(pixels.width(), pixels.height(), SDL_PIXELFORMAT_ARGB8888,
                                             pixels.getPixels(), int(pixels.rowBytes()));
        if (!source)
            return;
        SDL_SetSurfaceBlendMode(source, SDL_BLENDMODE_NONE);
        SDL_BlitSurfaceScaled(source, nullptr, target, nullptr, SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(source);
        SDL_UpdateWindowSurface(window);
    }
};

void usage(const char* name) {
    std::printf(R"(Usage: %s [-root | -window-id ID | -window]

An MGFX screen saver in the style of an XScreenSaver hack.
  -root          draw into $XSCREENSAVER_WINDOW, or the X11 root window
  -window-id ID  draw into the X11 window ID (decimal or 0x hexadecimal)
  -window        open a regular resizable window
With no option, it covers the screen and exits on a key press, click or
mouse movement. Double dashes (--root) are accepted too.
)",
                name);
}

unsigned long parseWindow(const char* value) {
    char* end = nullptr;
    errno = 0;
    auto id = std::strtoul(value, &end, 0);
    if (!value[0] || *end || errno || !id)
        throw std::runtime_error(std::string("Invalid window ID: ") + value);
    return id;
}

bool independentFrames(const fs::path& entry) {
    std::ifstream source(entry);
    for (std::string line; std::getline(source, line);)
        if (line == "// MGFXSaver: independent-frames")
            return true;
    return false;
}

int animate(const fs::path& self, LinuxView view) {
    const bool embedded = view.window != 0;
    bundle::TempDirectory assets(fs::temp_directory_path());
    std::string mode;
    auto entry = bundle::extract(self, assets.path, true, &mode);
    if (mode != "auto" && mode != "gpu" && mode != "raster")
        throw std::runtime_error("Invalid screen saver backend");
    const bool independent = independentFrames(entry);
    const bool dismissible = !embedded && view.fullscreen;
    Dismissal dismissal;

    std::unique_ptr<GPU> gpu;
    std::unique_ptr<RasterSketch> raster;
    std::unique_ptr<Presenter> presenter;
    bool useGPU = mode != "raster";
    double next = 0;
    while (!stopRequested) {
        if (embedded && !mgfx_saver::x11::size(view.window, view.width, view.height))
            return 0;  // XScreenSaver closed the preview or unblanked.
        const bool preview = embedded && view.width < 640;
        const double interval = 1.0 / (preview ? 30 : 60);
        double now = saverTime();
        if (now < next) {
            std::this_thread::sleep_for(std::chrono::duration<double>(std::min(next - now, 0.05)));
            continue;
        }
        next = std::max(next + interval, now);
        if (embedded && (view.width <= 0 || view.height <= 0))
            continue;
        if (useGPU) {
            try {
                if (!gpu) {
                    gpu = std::make_unique<GPU>(view, entry, mode);
                    if (dismissible) {
                        gpu->dismiss = std::ref(dismissal);
                        SDL_HideCursor();
                    }
                }
                gpu->tick(view);
                if (gpu->failed)
                    return 1;
                if (gpu->closed)
                    return 0;
                continue;
            } catch (const NoSurface& error) {
                if (mode != "auto")
                    throw;
                logError(std::string(error.what()) + ", switching to raster");
                gpu.reset();
                useGPU = false;
            }
        }
        // XScreenSaver's window is external to SDL. Wrap it again at its new size.
        if (presenter && embedded && (presenter->width != view.width || presenter->height != view.height))
            presenter.reset();
        if (!presenter) {
            presenter = std::make_unique<Presenter>(view);
            if (dismissible)
                SDL_HideCursor();
        }
        for (SDL_Event event; SDL_PollEvent(&event);) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
                (dismissible && dismissal(event)))
                return 0;
        }
        int w = view.width, h = view.height;
        if (!embedded)
            SDL_GetWindowSizeInPixels(presenter->window, &w, &h);
        if (w <= 0 || h <= 0)
            continue;
        double scale = std::min(1., std::sqrt((preview ? 360000. : 2073600.) / (double(w) * h)));
        int rw = std::max(1, int(std::round(w * scale)));
        int rh = std::max(1, int(std::round(h * scale)));
        if (!raster || raster->pixels.width() != rw || raster->pixels.height() != rh)
            raster = std::make_unique<RasterSketch>(rw, rh, entry);
        if (!raster->failed)
            raster->tick(independent);
        if (raster->failed)
            return 1;
        presenter->present(raster->pixels);
    }
    return 0;
}
}  // namespace

int mgfxLinuxScreenSaver(const fs::path& self, int argc, char** argv) {
    LinuxView view;
    bool root = false, windowed = false;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg.starts_with("--"))
            arg.remove_prefix(1);
        if (arg == "-root") {
            root = true;
        } else if (arg == "-window") {
            windowed = true;
        } else if (arg == "-window-id" || arg.starts_with("-window-id=")) {
            if (arg.size() > 10)
                view.window = parseWindow(argv[i] + (argv[i][1] == '-' ? 12 : 11));
            else if (++i < argc)
                view.window = parseWindow(argv[i]);
            else
                throw std::runtime_error("-window-id needs a window ID");
        } else if (arg == "-h" || arg == "-help") {
            usage(argv[0]);
            return 0;
        } else {
            // XScreenSaver command lines often carry options for other hacks.
            std::fprintf(stderr, "MGFXSaver: ignoring %s\n", argv[i]);
        }
    }
    if ((root || windowed) + (view.window != 0) > 1 || (root && windowed))
        throw std::runtime_error("Use only one of -root, -window-id and -window");
    // Lockers such as XScreenSaver and xsecurelock name the window to draw in.
    const char* supplied = std::getenv("XSCREENSAVER_WINDOW");
    if (!view.window && !windowed && supplied && *supplied)
        view.window = parseWindow(supplied);
    view.fullscreen = !windowed;

    if (root || view.window) {
        if (!mgfx_saver::x11::open())
            throw std::runtime_error("Cannot open the X11 display (DISPLAY, libX11.so.6)");
        if (!view.window)
            view.window = mgfx_saver::x11::rootWindow();
        if (!mgfx_saver::x11::size(view.window, view.width, view.height))
            throw std::runtime_error("No X11 window " + std::to_string(view.window));
        // Only SDL's X11 driver can draw into another client's window. Leave
        // input to the locker, which may already have selected it.
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11");
        SDL_SetHint(SDL_HINT_VIDEO_X11_EXTERNAL_WINDOW_INPUT, "0");
    }

    // XScreenSaver ends a hack with SIGTERM. Return normally so the extracted
    // project files are removed. SDL would otherwise replace these handlers.
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    struct sigaction action {};
    action.sa_handler = requestStop;
    sigemptyset(&action.sa_mask);
    for (int signal : {SIGTERM, SIGINT, SIGHUP})
        sigaction(signal, &action, nullptr);

    int result = 1;
    try {
        result = animate(self, view);
    } catch (const std::exception& error) {
        logError(error.what());
    }
    mgfx_saver::x11::close();
    return result;
}
