#pragma once

#include "protocol_output.h"
#include "raster.h"
#include "example_app.h"
#include <include/core/SkBitmap.h>
#include <include/core/SkData.h>
#include <include/core/SkImage.h>
#include <format>
#include <iostream>

namespace mgfx_cli {

inline bool compare(const SkPixmap& image, const RenderOptions& options, ProtocolOutput* replies) {
    auto data = SkData::MakeFromFileName(options.reference.c_str());
    auto reference = data ? SkImages::DeferredFromEncodedData(data) : nullptr;
    if (!reference) throw std::runtime_error("Cannot decode reference " + options.reference);
    const int w = image.width(), h = image.height();
    const bool sameSize = reference->width() == w && reference->height() == h;
    int changed = 0, maximum = 0;
    if (sameSize) {
        auto info = SkImageInfo::Make(w, h, kRGBA_8888_SkColorType, kUnpremul_SkAlphaType);
        SkBitmap expected, actual;
        if (!actual.tryAllocPixels(info) || !expected.tryAllocPixels(info) ||
            !image.readPixels(actual.pixmap()) ||
            !reference->readPixels(nullptr, expected.pixmap(), 0, 0))
            throw std::runtime_error("Cannot read comparison pixels");
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                auto a = static_cast<uint8_t*>(actual.getAddr(x, y));
                auto b = static_cast<uint8_t*>(expected.getAddr(x, y));
                int delta = 0;
                for (int c = 0; c < 4; ++c) delta = std::max(delta, std::abs(a[c] - b[c]));
                maximum = std::max(maximum, delta);
                changed += delta > options.tolerance;
                a[0] = delta > options.tolerance ? 255 : 0;
                a[1] = a[2] = 0;
                a[3] = 255;
            }
        }
        if (!options.diff.empty() && !mgfx::Screenshot::save(actual.pixmap(), options.diff, 90, {}, false))
            return false;
    }
    const bool pass = sameSize && changed <= options.allowed;
    if (replies) {
        replies->send(std::format(
            R"({{"schemaVersion":1,"passed":{},"width":{},"height":{},"referenceWidth":{},"referenceHeight":{},"differentPixels":{},"maxDelta":{}}})",
            pass, w, h, reference->width(), reference->height(), sameSize ? std::to_string(changed) : "null",
            sameSize ? std::to_string(maximum) : "null"));
    } else {
        std::cout << (pass ? "PASS " : "FAIL ") << options.reference << " ";
        if (!sameSize) std::cout << "size mismatch\n";
        else std::cout << changed << " different pixels, max delta " << maximum << '\n';
    }
    return pass;
}
}
