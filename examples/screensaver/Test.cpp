#include "../../cli/bundle.h"
#define WIN32_LEAN_AND_MEAN
#include <cstdio>
#include <string>
#include <vector>
#include <windows.h>

// The preview child belongs to another process. Keep its parent responsive while
// waiting for startup, resize and shutdown across the two message queues.
static void pump() {
    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    Sleep(20);
}

static bool moving(HWND parent, HANDLE process, int width, int height) {
    std::vector<COLORREF> previous;
    const auto deadline = GetTickCount64() + 7000;
    while (GetTickCount64() < deadline && WaitForSingleObject(process, 0) == WAIT_TIMEOUT) {
        pump();
        HWND child = FindWindowExW(parent, nullptr, L"MGFXSketchSaver", nullptr);
        RECT rect{};
        if (!child || !GetClientRect(child, &rect) || rect.right != width || rect.bottom != height)
            continue;
        // A flip-model swapchain bypasses the child window's GDI bitmap.
        POINT origin{};
        ClientToScreen(child, &origin);
        HDC screen = GetDC(nullptr);
        HDC dc = CreateCompatibleDC(screen);
        HBITMAP bitmap = CreateCompatibleBitmap(screen, width, height);
        auto old = SelectObject(dc, bitmap);
        BitBlt(dc, 0, 0, width, height, screen, origin.x, origin.y, SRCCOPY);
        std::vector<COLORREF> pixels;
        for (int i = 1; i < 10; ++i)
            for (int j = 1; j < 10; ++j)
                pixels.push_back(GetPixel(dc, width * i / 10, height * j / 10));
        SelectObject(dc, old);
        DeleteObject(bitmap);
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
        bool varied = false;
        for (auto color : pixels)
            varied |= color != CLR_INVALID && color != pixels.front();
        if (varied && !previous.empty() && previous != pixels)
            return true;
        if (varied)
            previous = pixels;
    }
    std::fprintf(stderr, "Expected %dx%d, varied frames %zu\n", width, height, previous.size());
    return false;
}

static bool preview(const wchar_t* file, bool colon) {
    HWND parent = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"STATIC", L"",
                                  WS_POPUP | WS_CLIPCHILDREN, 50, 50, 320, 180, nullptr, nullptr,
                                  GetModuleHandleW(nullptr), nullptr);
    if (!parent)
        return false;
    ShowWindow(parent, SW_SHOWNOACTIVATE);
    std::wstring command = L"\"" + std::wstring(file) + (colon ? L"\" /P:" : L"\" /p ");
    command += std::to_wstring(reinterpret_cast<UINT_PTR>(parent));
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    auto directory = fs::path(file).parent_path();
    if (!CreateProcessW(file, command.data(), nullptr, nullptr, FALSE, 0, nullptr, directory.c_str(),
                        &startup, &process)) {
        DestroyWindow(parent);
        return false;
    }
    bool ok = moving(parent, process.hProcess, 320, 180);
    if (ok) {
        MoveWindow(parent, 50, 50, 420, 240, TRUE);
        ok = moving(parent, process.hProcess, 420, 240);
    }
    if (!ok)
        std::fprintf(stderr, "No moving preview at expected size\n");
    DestroyWindow(parent);
    const auto deadline = GetTickCount64() + 3000;
    while (GetTickCount64() < deadline && WaitForSingleObject(process.hProcess, 0) == WAIT_TIMEOUT)
        pump();
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    if (code == STILL_ACTIVE)
        TerminateProcess(process.hProcess, 1);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (code)
        std::fprintf(stderr, "Saver exit status %lu\n", code);
    return ok && code == 0;
}

int wmain(int argc, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (argc != 2)
        return 1;
    // Neither the executable directory nor the working directory should
    // provide the sketch or Skia's ICU data.
    bundle::TempDirectory isolated(fs::temp_directory_path());
    auto file = isolated.path / "Standalone Sketch.scr";
    fs::copy_file(argv[1], file);
    if (!preview(file.c_str(), false) || !preview(file.c_str(), true))
        return 1;
    if (fs::exists(isolated.path / "imgui.ini")) {
        std::fprintf(stderr, "Screen saver wrote imgui.ini\n");
        return 1;
    }
    return 0;
}
