#pragma once
#include "GPU.h"
#include <include/core/SkBitmap.h>
#include <include/core/SkPictureRecorder.h>
#include <include/core/SkPicture.h>
#ifdef _WIN32
#include <array>
#include <execution>
#include <numeric>
#elif !defined(__APPLE__)
#include <atomic>
#include <thread>
#include <vector>
#endif

namespace {
struct RasterSketch {
    SkBitmap pixels;
    std::unique_ptr<SkCanvas> surface;
    std::unique_ptr<mgfx::Canvas2D> canvas;
    mgfx::ResourceManager resources;
    mgfx::WidgetContext widgets{nullptr};
    bool failed = false;
    double start = 0;
    mgfx::JsContext js{nullptr};  // Destroy before the objects referenced by the bindings.

    RasterSketch(int w, int h, std::filesystem::path entry)
        : resources(entry.parent_path().string()) {
        if (!pixels.tryAllocN32Pixels(w, h))
            throw std::bad_alloc();
        pixels.eraseColor(SK_ColorBLACK);
        surface = std::make_unique<SkCanvas>(pixels);
        canvas = std::make_unique<mgfx::Canvas2D>(surface.get());
        js.setErrorCallback([this](auto& message, auto& stack) {
            failed = true;
            logError(message, stack);
        });
        js.setBasePath(entry.parent_path());
        js.setResourceManager(&resources);
        js.setCurrentCanvas(canvas.get());
        js.setVirtualTime(0);
        widgets.root()->setBounds({0, 0, float(w), float(h)});
        mgfx::registerWidgetBindings(js, widgets);
        if (!js.executeScript(R"JS({
            delete navigator.gpu;
            Object.defineProperty(window, 'devicePixelRatio', {value:1});
            canvas.getContext = type => type === '2d' ? ctx : null;
            const element = document.querySelector('canvas');
            element.width = canvas.width;
            element.height = canvas.height;
            element.getContext = canvas.getContext;
            globalThis.performance = {now: () => _performance_now(), timeOrigin: Date.now()};
        })JS") ||
            !loadEntry(js, entry))
            failed = true;
        start = saverTime();
    }
    // Only opt-in sketches that redraw the whole frame without pixel reads.
    // Run JS once, then replay immutable Skia commands into disjoint rows.
    void drawParallel(double ms) {
        const int w = pixels.width(), h = pixels.height();
        SkPictureRecorder recorder;
        {
            mgfx::Canvas2D frame(recorder.beginRecording(w, h));
            js.setCurrentCanvas(&frame);
            js.processAnimationFrame(ms);
            js.setCurrentCanvas(canvas.get());
        }
        auto picture = recorder.finishRecordingAsPicture();
        const int count = std::min(16, h);
        auto drawTile = [&](int i) {
            int top = h * i / count, bottom = h * (i + 1) / count;
            auto info = pixels.info().makeWH(w, bottom - top);
            auto tile = SkCanvas::MakeRasterDirect(info, pixels.getAddr(0, top), pixels.rowBytes());
            if (tile) {
                tile->translate(0, -top);
                picture->playback(tile.get());
            }
        };
#ifdef _WIN32
        std::array<int, 16> rows;
        std::iota(rows.begin(), rows.end(), 0);
        std::for_each(std::execution::par, rows.begin(), rows.begin() + count, drawTile);
#elif defined(__APPLE__)
        dispatch_apply(count, DISPATCH_APPLY_AUTO, ^(size_t i) { drawTile(int(i)); });
#else
        // libstdc++'s parallel algorithms would need TBB.
        std::atomic<int> nextTile{0};
        auto worker = [&] {
            for (int i; (i = nextTile++) < count;)
                drawTile(i);
        };
        const int helpers = std::min<int>(count, std::max(1u, std::thread::hardware_concurrency())) - 1;
        std::vector<std::thread> threads;
        for (int i = 0; i < helpers; ++i)
            threads.emplace_back(worker);
        worker();
        for (auto& thread : threads)
            thread.join();
#endif
    }
    void tick(bool independent) {
        double ms = (saverTime() - start) * 1000;
        js.setVirtualTime(ms);
        js.processTimers();
        if (failed)
            return;
        if (independent && pixels.width() * pixels.height() > 90000)
            drawParallel(ms);
        else
            js.processAnimationFrame(ms);
        if (failed)
            return;
        SkCanvas ui(pixels);
        mgfx::Canvas2D overlay(&ui);
        widgets.drawAll(overlay);
        js.setOverlayCanvas(&overlay);
        js.callOverlayRender();
        js.setOverlayCanvas(nullptr);
    }
};
}  // namespace
