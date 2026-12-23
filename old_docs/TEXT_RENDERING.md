# Skia Text Rendering in MGFX

This document explains the different text rendering approaches available in Skia and MGFX, their capabilities, and when to use each one.

## Overview

Skia provides multiple levels of text rendering APIs, each with different capabilities:

| API Level | Use Case | Emoji Support | Font Fallback |
|-----------|----------|---------------|---------------|
| **Basic SkFont** | Simple, single-font text | No | No |
| **Canvas2D fillText** | HTML5-like convenience | Yes* | Yes* |
| **SkParagraph** | Rich text, complex layouts | Yes | Yes |

\* When `MGFX_HAS_SKPARAGRAPH` is enabled (default)

## Basic Text Rendering (SkFont + SkCanvas)

The lowest-level text API uses `SkFont` with `SkCanvas` drawing methods:

```cpp
#include <mgfx/mgfx_fonts.h>
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkPaint.h"
#include "include/core/SkTypeface.h"

void drawGreeting(SkCanvas* canvas) {
    auto manager = mgfx::getFontManager();
    if (!manager) return;
    auto face = manager->matchFamilyStyle("Arial", SkFontStyle::Normal());
    if (!face) return;  // Choose an installed family on this system.
    SkFont font(face, 24.0f);
    font.setSubpixel(true);
    font.setEdging(SkFont::Edging::kSubpixelAntiAlias);
    SkPaint paint;
    paint.setColor(SK_ColorWHITE);
    canvas->drawString("Hello World", 100, 100, font, paint);
}
```

### Characteristics

- **Single typeface**: Uses exactly one font - no fallback to other fonts
- **Direct glyph lookup**: Characters map directly to glyphs in the font's table
- **Fast**: Minimal overhead, direct GPU rendering
- **No shaping**: Does not handle complex scripts (Arabic, Thai, Devanagari)

### When to Use

- Performance-critical rendering with known character sets
- Monospace text displays (terminals, code editors)
- When you control exactly which font contains your glyphs
- Simple Latin/ASCII text where you've verified font coverage

### Limitations

- **No emoji**: Emoji codepoints aren't in standard fonts - renders as boxes
- **No fallback**: Missing glyphs show as `.notdef` (usually a box or blank)
- **No BiDi**: Right-to-left text requires manual handling
- **No ligatures**: Font features like ligatures aren't automatically applied

## Canvas2D fillText

MGFX's `Canvas2D` class provides an HTML5-like text API:

```cpp
#include <mgfx/mgfx_canvas.h>

mgfx::Canvas2D ctx(skCanvas);

// Set font using CSS-like syntax
ctx.setFont("bold 24px sans-serif");

// Set color and alignment
ctx.setFillStyle(0xFFFFFFFF);  // White (ARGB)
ctx.setTextAlign(mgfx::TextAlign::Center);
ctx.setTextBaseline(mgfx::TextBaseline::Middle);

// Draw text
ctx.fillText("Hello World", 100, 100);
ctx.strokeText("Outlined", 100, 150);

// Measure text
float width = ctx.measureText("Hello").width;
```

### Implementation Details

When `MGFX_HAS_SKPARAGRAPH` is enabled, `fillText()` internally uses SkParagraph:

```cpp
// From mgfx_canvas.cpp - simplified
void Canvas2D::fillText(const char* text, float x, float y) {
#ifdef MGFX_HAS_SKPARAGRAPH
    // Uses ParagraphBuilder for proper emoji and fallback
    fillTextWithParagraph(text, x, y, color);
#else
    // Falls back to basic SkFont
    SkFont font = makeFont();
    canvas->drawString(text, x, y, font, paint);
#endif
}
```

### Font String Syntax

```cpp
ctx.setFont("bold italic 16px 'Helvetica Neue', sans-serif");
//          ^^^^ ^^^^^^ ^^^^  ^^^^^^^^^^^^^^^^^  ^^^^^^^^^^
//          weight style size  family (quoted)   fallback
```

Supported weights: `normal`, `bold`, `100`-`900`
Supported styles: `normal`, `italic`, `oblique`

## SkParagraph (Rich Text Engine)

SkParagraph is Skia's full text layout engine, providing browser-grade text rendering:

```cpp
#include <mgfx/mgfx_paragraph.h>

// Configure paragraph style
mgfx::ParagraphStyleConfig paraStyle;
paraStyle.textAlign = mgfx::ParagraphAlign::Left;
paraStyle.textDirection = mgfx::TextDirection::LeftToRight;
paraStyle.maxLines = 3;
paraStyle.ellipsis = "...";

// Build paragraph with styled spans
mgfx::ParagraphBuilder builder(paraStyle);

mgfx::TextStyleSpan style;
style.fontFamily = "sans-serif";
style.fontSize = 18.0f;
style.color = 0xFFFFFFFF;
builder.pushStyle(style);
builder.addText("Hello ");

style.bold = true;
style.color = 0xFF5C9CE6;
builder.pushStyle(style);
builder.addText("World!");
builder.pop();

// Build and layout
auto paragraph = builder.build();
paragraph->layout(400.0f);  // Max width

// Render
paragraph->paint(canvas, x, y);

// Query metrics
float height = paragraph->height();
float width = paragraph->longestLine();
size_t lines = paragraph->lineCount();
```

### Key Features

- **Font Fallback**: Automatically searches for fonts containing missing glyphs
- **Emoji Support**: Uses system emoji fonts (Apple Color Emoji, Segoe UI Emoji)
- **Complex Scripts**: HarfBuzz shaping for Arabic, Thai, Devanagari, etc.
- **BiDi Support**: ICU for bidirectional text (mixed LTR/RTL)
- **Rich Styling**: Multiple fonts, sizes, colors, decorations per paragraph
- **Line Breaking**: Proper word wrapping with hyphenation support
- **Hit Testing**: `getGlyphPositionAtCoordinate()` for cursor placement
- **Text Selection**: `getRectsForRange()` for selection highlighting

### Font Collection Architecture

[Paragraph initialization](../src/text/mgfx_paragraph.cpp) sets the
collection's default manager to the process-wide `mgfx::getFontManager()`
and uses its default family when available. It installs a separate asset
provider for registered typefaces and calls `enableFontFallback()` so
SkParagraph can search for missing glyphs.

The [shared font manager](../src/text/mgfx_fonts.cpp) uses CoreText on Apple
platforms, DirectWrite on Windows and Fontconfig with FreeType on Linux
(with an empty manager if setup fails). Web builds use embedded fonts.
Fallback depends on the faces available to those managers.

## Why Emojis Fail with Basic SkFont

### The Problem

With the headers from the basic example, try a single typeface for mixed text.

```cpp
auto manager = mgfx::getFontManager();
if (manager) {
    auto face = manager->matchFamilyStyle("Arial", SkFontStyle::Normal());
    if (face) {
        SkFont font(face, 24);
        canvas->drawString("Hello 😀", 100, 100, font, paint);
    }
}
```

### Root Cause

1. **Missing glyphs** occur when the selected face lacks a character such as U+1F600 (😀).
2. **No Fallback**: SkFont doesn't search other fonts - it only uses the specified typeface
3. **Color Font Formats**: Emojis use special color font formats (COLR, CBDT, sbix) that require explicit support

### The Solution

SkParagraph solves this through its font fallback chain:

1. Text is analyzed for missing glyphs
2. FontCollection searches registered fonts for coverage
3. System emoji fonts are discovered via OS font manager
4. Color glyphs are rendered using appropriate format handlers

```cpp
// Emoji rendering with SkParagraph
mgfx::ParagraphBuilder builder;
mgfx::TextStyleSpan style;
style.fontSize = 48.0f;
style.fontFamily = "sans-serif";  // Doesn't need emoji font!
builder.pushStyle(style);
builder.addText("Hello 😀🎉🚀");  // Automatically falls back to emoji font

auto para = builder.build();
para->layout(400);
para->paint(canvas, x, y);  // Emojis render correctly!
```

## Color Emoji Font Formats

Modern emoji fonts use several color glyph formats:

| Format | Platform | Description |
|--------|----------|-------------|
| **COLR/CPAL** | All | Layered colored vectors (compact) |
| **CBDT/CBLC** | Android | Embedded color bitmaps |
| **sbix** | Apple | Embedded PNG/JPEG images |
| **SVG** | Firefox | Embedded SVG documents |
| **COLR v1** | Modern | Gradients, compositing, variables |

SkParagraph + Skia Graphite handles all these formats automatically when rendering to a GPU surface.

## Performance Comparison

| Operation | SkFont | Canvas2D | SkParagraph |
|-----------|--------|----------|-------------|
| Simple ASCII | ~5μs | ~15μs | ~50μs |
| With emoji | N/A | ~60μs | ~60μs |
| Complex script | N/A | ~100μs | ~100μs |
| Rich styled | N/A | N/A | ~150μs |

*Approximate timings - actual performance varies by text length and complexity*

### Recommendations

- **Use SkFont** for: Fixed-width displays, known character sets, maximum performance
- **Use Canvas2D** for: General text, HTML5-like convenience, automatic emoji support
- **Use SkParagraph** for: Rich text, styled spans, text editing, paragraph layout

## MGFX API Summary

### Canvas2D (mgfx_canvas.h)

```cpp
mgfx::Canvas2D ctx(skCanvas);
ctx.setFont("16px sans-serif");
ctx.fillText("Hello 😀", x, y);  // Emoji works!
```

### ParagraphBuilder (mgfx_paragraph.h)

```cpp
mgfx::ParagraphBuilder builder;
builder.pushStyle({.fontSize = 16, .fontFamily = "sans-serif"});
builder.addText("Hello 😀");
auto para = builder.build();
para->layout(width);
para->paint(canvas, x, y);
```

### Compile Flags

- `MGFX_HAS_SKPARAGRAPH` - SkParagraph is available (default: ON)
- `MGFX_HAS_GRAPHITE` - Skia Graphite backend (required for SkParagraph)

### Platform Font Managers

| Platform | Font Manager | Emoji Font |
|----------|-------------|------------|
| macOS | CoreText | Apple Color Emoji |
| Windows | DirectWrite | Segoe UI Emoji |
| Linux | Fontconfig | Noto Color Emoji |
| Android | Android | NotoColorEmoji |

## See Also

- `include/mgfx/mgfx_canvas.h` - Canvas2D API
- `include/mgfx/mgfx_paragraph.h` - ParagraphBuilder API
- `examples/paragraph/` - Rich text examples
- [Skia Text Overview](https://skia.org/docs/user/text/)
- [SkParagraph Documentation](https://skia.org/docs/modules/skparagraph/)
