#pragma once

// Shared Skia utility functions for examples

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkPaint.h"
#include "include/core/SkFont.h"
#include "include/core/SkTypeface.h"

#include <filesystem>
#include <string>

namespace mgfx {

// Draw simple text at the given position
inline void drawText(SkCanvas* canvas, const char* text, float x, float y, float size, SkColor color) {
    SkPaint paint;
    paint.setColor(color);
    paint.setAntiAlias(true);

    SkFont font(SkTypeface::MakeEmpty(), size);
    canvas->drawString(text, x, y, font, paint);
}

// Get the base name (stem) of a file path
inline std::string getBaseName(const std::string& path) {
    std::filesystem::path p(path);
    return p.stem().string();
}

} // namespace mgfx
