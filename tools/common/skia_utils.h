#pragma once

// Shared Skia utility functions for examples

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkPaint.h"
#include "include/core/SkFont.h"

#ifdef MGFX_HAS_SKPARAGRAPH
#include <mgfx/mgfx_paragraph.h>
#endif

#include <filesystem>
#include <string>

namespace mgfx {

// Draw simple text at the given position
// Uses ParagraphBuilder for proper font support when available
inline void drawText(SkCanvas* canvas, const char* text, float x, float y, float size, SkColor color) {
#ifdef MGFX_HAS_SKPARAGRAPH
    TextStyleSpan style;
    style.fontSize = size;
    style.color = color;

    ParagraphBuilder builder;
    builder.pushStyle(style);
    builder.addText(text);
    auto para = builder.build();
    para->layout(10000.0f);  // Large width to avoid wrapping
    para->paint(canvas, x, y);
#else
    // Fallback for builds without SkParagraph (text may not render)
    SkPaint paint;
    paint.setColor(color);
    paint.setAntiAlias(true);
    SkFont font;
    font.setSize(size);
    canvas->drawString(text, x, y, font, paint);
#endif
}

// Get the base name (stem) of a file path
inline std::string getBaseName(const std::string& path) {
    std::filesystem::path p(path);
    return p.stem().string();
}

} // namespace mgfx
