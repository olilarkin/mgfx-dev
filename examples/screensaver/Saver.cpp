#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#include "RasterSketch.h"
#include "bundle.h"

#include <cmath>
#include <optional>
#include <shellapi.h>
#include <sstream>

#ifdef MGFX_CLI_ICU
bool SkLoadICU();
#endif

namespace {
#ifdef MGFX_CLI_SINGLE
fs::path launcher;
#endif
bool preview = false;
bool done = false;
POINT initialCursor{};

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            done = true;
            return 0;
        case WM_ACTIVATEAPP:
            if (!preview && !wp)
                done = true;
            break;
        case WM_SETCURSOR:
            if (!preview) {
                SetCursor(nullptr);
                return TRUE;
            }
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

bool dismiss(const MSG& msg) {
    if (msg.message == WM_QUIT || msg.message == WM_CLOSE)
        return true;
    if (preview)
        return false;
    switch (msg.message) {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_XBUTTONDOWN:
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL:
        case WM_POINTERDOWN:
            return true;
        case WM_MOUSEMOVE:
            // Windows sends synthetic moves when a window appears under the pointer.
            return std::abs(msg.pt.x - initialCursor.x) > 4 ||
                   std::abs(msg.pt.y - initialCursor.y) > 4;
    }
    return false;
}

void present(HWND hwnd, SkBitmap& pixels, int width, int height) {
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = pixels.width();
    info.bmiHeader.biHeight = -pixels.height();  // Top-down BGRA
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    HDC dc = GetDC(hwnd);
    StretchDIBits(dc, 0, 0, width, height, 0, 0, pixels.width(), pixels.height(),
                  pixels.getPixels(), &info, DIB_RGB_COLORS, SRCCOPY);
    ReleaseDC(hwnd, dc);
}

#ifndef MGFX_CLI_SINGLE
// File-backed APIs (fonts, audio, p5 and relative imports) need a real
// directory. A standalone main.js runs directly from its PE resource.
void unpackSketch(const fs::path& root) {
    auto manifest = mgfx_cli::resource(L"SKETCH_FILES");
    std::istringstream names(std::string(manifest.data(), manifest.size()));
    unsigned id = 0;
    for (std::string name; std::getline(names, name);) {
        // Validate the relative name before decoding it, without converting
        // UTF-8 filenames through the Windows ANSI code page.
        fs::path relative(std::u8string(name.begin(), name.end()));
        if (relative.empty() || relative.has_root_path() || name.find_first_of("\\:") != name.npos ||
            name.find('\0') != name.npos || relative.lexically_normal() != relative ||
            *relative.begin() == "..")
            throw std::runtime_error("Invalid embedded sketch path");
        auto path = root / relative;
        auto bytes = mgfx_cli::resource(MAKEINTRESOURCEW(++id));
        fs::create_directories(path.parent_path());
        std::ofstream file(path, std::ios::binary);
        file.exceptions(std::ios::failbit | std::ios::badbit);
        file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        file.close();
    }
}
#endif

int animate(HWND hwnd, HWND parent) {
#ifdef MGFX_CLI_ICU
    if (!SkLoadICU())
        throw std::runtime_error("Cannot initialize embedded ICU data");
#endif
#ifdef MGFX_CLI_SINGLE
    bundle::TempDirectory assets(fs::temp_directory_path());
    std::string mode;
    auto entry = bundle::extract(launcher, assets.path, true, &mode);
    if (mode != "auto" && mode != "gpu" && mode != "raster")
        throw std::runtime_error("Invalid screen saver backend");
    bool independent = false;
    std::ifstream source(entry);
    for (std::string line; std::getline(source, line);) {
        if (line == "// MGFXSaver: independent-frames") {
            independent = true;
            break;
        }
    }
#else
    constexpr std::string_view mode = MGFX_SAVER_MODE;
    std::optional<bundle::TempDirectory> assets;
    fs::path entry = "main.js";
    if (FindResourceW(nullptr, L"SKETCH_FILES", RT_RCDATA)) {
        assets.emplace(fs::temp_directory_path());
        unpackSketch(assets->path);
        entry = assets->path / "sketch" / "main.js";
    }
    const bool independent = FindResourceW(nullptr, L"INDEPENDENT_FRAMES", RT_RCDATA) != nullptr;
#endif
    std::unique_ptr<GPU> gpu;
    std::unique_ptr<RasterSketch> raster;
    bool useGPU = mode != "raster";
    const double interval = 1.0 / (preview ? 30 : 60);
    double next = 0;
    while (!done && IsWindow(hwnd)) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (dismiss(msg))
                return 0;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (done)
                return 0;
        }
        double now = saverTime();
        if (now < next) {
            MsgWaitForMultipleObjectsEx(0, nullptr, DWORD(std::ceil((next - now) * 1000)),
                                        QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            continue;
        }
        next = now + interval;
        RECT rect{};
        if (!GetClientRect(hwnd, &rect))
            break;
        if (preview) {
            RECT bounds{};
            if (!GetClientRect(parent, &bounds))
                break;
            if (rect.right != bounds.right || rect.bottom != bounds.bottom) {
                rect = bounds;
                MoveWindow(hwnd, 0, 0, rect.right, rect.bottom, TRUE);
            }
        }
        int w = rect.right, h = rect.bottom;
        if (w <= 0 || h <= 0)
            continue;
        if (useGPU) {
            try {
                if (!gpu)
                    gpu = std::make_unique<GPU>(hwnd, entry, mode);
                gpu->tick(hwnd);
                if (gpu->failed)
                    return 1;
                continue;
            } catch (const NoSurface& error) {
                if (mode != "auto")
                    throw;
                logError(error.what());
                gpu.reset();
                useGPU = false;
            }
        }
        double scale = std::min(1., std::sqrt((preview ? 360000. : 2073600.) / (double(w) * h)));
        int rw = std::max(1, int(std::round(w * scale)));
        int rh = std::max(1, int(std::round(h * scale)));
        if (!raster || raster->pixels.width() != rw || raster->pixels.height() != rh)
            raster = std::make_unique<RasterSketch>(rw, rh, entry);
        if (!raster->failed)
            raster->tick(independent);
        if (raster->failed)
            return 1;
        present(hwnd, raster->pixels, w, h);
    }
    return 0;
}

int run(HINSTANCE instance, int argc, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    std::wstring_view arg = argc > 1 ? argv[1] : L"/c";
    if (arg.size() < 2 || (arg[0] != '/' && arg[0] != '-'))
        return 1;
    auto action = towlower(arg[1]);
    HWND parent = nullptr;
    if (arg.size() > 2 || argc > 2) {
        if (argc > 3 || (arg.size() > 2 && (arg[2] != ':' || argc > 2)))
            return 1;
        const wchar_t* value = argc > 2 ? argv[2] : argv[1] + 3;
        wchar_t* end = nullptr;
        auto handle = std::wcstoull(value, &end, 10);
        if (end == value || *end || handle > UINTPTR_MAX || action == 's')
            return 1;
        parent = reinterpret_cast<HWND>(static_cast<uintptr_t>(handle));
        if (parent && !IsWindow(parent))
            return 1;
    }
    if (action == 'c') {
        MessageBoxW(parent, L"This screen saver has no adjustable settings.", L"MGFX Sketch",
                    MB_OK | MB_ICONINFORMATION);
        return 0;
    }
    preview = action == 'p';
    if (preview ? !parent : action != 's')
        return 1;

    WNDCLASSW wc{};
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = L"MGFXSketchSaver";
    if (!RegisterClassW(&wc))
        return 1;
    int x = 0, y = 0, width, height;
    if (preview) {
        RECT bounds{};
        if (!GetClientRect(parent, &bounds))
            return 1;
        width = bounds.right;
        height = bounds.bottom;
    } else {
        x = GetSystemMetrics(SM_XVIRTUALSCREEN);
        y = GetSystemMetrics(SM_YVIRTUALSCREEN);
        width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        GetCursorPos(&initialCursor);
    }
    HWND hwnd = CreateWindowExW(preview ? WS_EX_NOACTIVATE : WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                                wc.lpszClassName, L"MGFX Sketch", preview ? WS_CHILD : WS_POPUP, x,
                                y, width, height, parent, nullptr, instance, nullptr);
    if (!hwnd)
        return 1;
    ShowWindow(hwnd, preview ? SW_SHOWNOACTIVATE : SW_SHOW);
    if (!preview) {
        SetForegroundWindow(hwnd);
        ShowCursor(FALSE);
    }
    int result = 1;
    try {
        result = animate(hwnd, parent);
    } catch (const std::exception& error) {
        logError(error.what());
    }
    if (!preview)
        ShowCursor(TRUE);
    if (IsWindow(hwnd))
        DestroyWindow(hwnd);
    return result;
}
}  // namespace

#ifdef MGFX_CLI_SINGLE
int mgfxScreenSaver(const fs::path& self, int skip) {
    launcher = self;
    auto instance = GetModuleHandleW(nullptr);
#else
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    constexpr int skip = 0;
#endif
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return 1;
    int result = run(instance, argc - skip, argv + skip);
    LocalFree(argv);
    return result;
}
