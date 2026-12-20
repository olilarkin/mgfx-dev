# MGFX Theming System

This document describes the current theming infrastructure in MGFX and outlines areas for future improvement to achieve consistent styling across all components.

## Overview

MGFX provides a centralized theming system that allows applications to switch between color schemes. The system is available in both C++ and JavaScript, with a shared color palette.

## Current Implementation

### Theme Definition (`include/mgfx/mgfx_theme.h`)

Themes are defined as `mgfx::theme::Colors` structs containing semantic color values in ARGB format (`0xAARRGGBB`).

```cpp
namespace mgfx::theme {

struct Colors {
    // Core UI
    uint32_t background;      // Main window background
    uint32_t backgroundAlt;   // Secondary/header background
    uint32_t surface;         // Card/panel surface
    uint32_t surfaceAlt;      // Elevated surface

    // Text
    uint32_t text;            // Primary text
    uint32_t textDim;         // Secondary/muted text
    uint32_t textDisabled;    // Disabled text

    // Accents
    uint32_t accent;          // Primary accent color
    uint32_t accentAlt;       // Secondary accent
    uint32_t success;         // Positive/success (green)
    uint32_t warning;         // Warning (amber)
    uint32_t error;           // Error/danger (red)
    uint32_t info;            // Informational (blue)

    // Controls
    uint32_t controlBg;       // Control background
    uint32_t controlFg;       // Control foreground/active
    uint32_t controlFrame;    // Control border
    uint32_t controlHighlight;// Hover highlight

    // Palette (for variety)
    uint32_t red, orange, yellow, green, cyan, blue, purple, pink;
};

}
```

### Predefined Themes

| Theme | Description |
|-------|-------------|
| `themes::Dark` | Neutral dark grays with soft blue accent |
| `themes::Light` | Light gray background with teal accent |

### C++ API

```cpp
#include <mgfx/mgfx_theme.h>

// Get current theme
const auto& colors = mgfx::theme::current();
canvas.setFillStyle(colors.background);

// Convenience accessors
canvas.setFillStyle(mgfx::theme::background());
canvas.setFillStyle(mgfx::theme::accent());

// Switch themes
mgfx::theme::setTheme(mgfx::theme::themes::Light);
mgfx::theme::setTheme("dark");  // By name
```

### JavaScript API

The `Theme` object is globally available in JavaScript contexts:

```javascript
// Direct property access
ctx.fillStyle = Theme.background;
ctx.fillStyle = Theme.accent;

// Get all colors as object
const COLORS = Theme.colors;
ctx.fillStyle = COLORS.background;

// For widget styles (ARGB format)
widget.style = {
    fgColor: Theme.getArgb('green'),
    bgColor: Theme.getArgb('controlBg'),
};

// Switch themes
Theme.set('light');
Theme.set('dark');

// Check current theme
console.log(Theme.current);  // 'dark' or 'light'
```

### CLI Support

The example argument parser recognizes `--theme`. An example must also
call `args.applyTheme()` to use the selected palette. The paragraph and
widget examples do this. The triangle example skips that step.

```bash
./build/release/paragraph_demo --theme=dark
./build/release/widget_demo --theme=light
```

### Integration in Examples

Examples must call `args.applyTheme()` after parsing arguments:

```cpp
int main(int argc, char* argv[]) {
    mgfx::ArgParser args("my_demo", "Description");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    args.applyTheme();  // Apply --theme setting

    // ... rest of setup
}
```

## Current Limitations

### 1. Widget Styling is Independent

The `VectorStyle` used by widgets (knobs, sliders, buttons) is set per-widget and does not automatically follow the theme:

```cpp
// Current: Each widget has hardcoded colors
mgfx::VectorStyle style;
style.fgColor = 0xFF2ECC71;  // Hardcoded green
style.bgColor = 0xFF1A1A1A;  // Hardcoded dark
knob->setStyle(style);
```

**Future improvement:** Widgets should optionally inherit from theme:

```cpp
// Proposed: Widget uses theme colors by default
knob->setStyle(mgfx::VectorStyle::fromTheme());

// Or specific overrides
mgfx::VectorStyle style = mgfx::VectorStyle::fromTheme();
style.fgColor = mgfx::theme::success();  // Override just foreground
knob->setStyle(style);
```

### 2. Following the OS theme

`Context::systemTheme()` reports `Light`, `Dark` or `Unknown`. MGFX
reports changes with `SystemThemeChanged`. The application decides when
to change the palette. For example, in a standalone app with
`<mgfx/mgfx_theme.h>` included, apply the initial preference and handle
changes in the window's event callback.

```cpp
auto followSystem = [&](mgfx::SystemTheme preference) {
    if (preference == mgfx::SystemTheme::Dark)
        ctx->setTheme(mgfx::theme::themes::Dark);
    else if (preference == mgfx::SystemTheme::Light)
        ctx->setTheme(mgfx::theme::themes::Light);
    else
        return;  // Keep the existing palette for Unknown.
    ctx->invalidateAll();
};
followSystem(ctx->systemTheme());
window->setEventCallback([followSystem](const mgfx::Event& event) {
    if (event.type == mgfx::Event::Type::SystemThemeChanged)
        followSystem(event.systemTheme.theme);
});
```

Draw with the current theme and refresh any cached widget styles when
the palette changes.

### 3. Inline Color Values in Examples

Some examples still have hardcoded color values that don't use the theme system:

```cpp
// Found in various demos
ctx.setFillStyle("#1a1a2e");  // Should use Theme
ctx.setFillStyle(0xFF2C3E50); // Should use Theme
```

**Future improvement:** Audit and migrate all examples to use theme colors.

### 4. No Theme Persistence

Theme selection is not persisted between sessions.

**Future improvement:** Save/load theme preference:

```cpp
// Proposed
mgfx::theme::savePreference();  // Save to user settings
mgfx::theme::loadPreference();  // Load on startup
```

### 5. Limited Theme Customization

Users cannot easily create custom themes without modifying source code.

**Future improvement:** Runtime theme creation:

```cpp
// Proposed: Create custom theme
mgfx::theme::Colors custom = mgfx::theme::themes::Dark;
custom.accent = 0xFFFF6B6B;  // Custom red accent
custom.success = 0xFF4CAF50;
mgfx::theme::registerTheme("custom", custom);
mgfx::theme::setTheme("custom");

// Or load from file
mgfx::theme::loadFromFile("mytheme.json");
```

### 6. No Transition Animation

Theme switches are instant with no transition.

**Future improvement:** Animated theme transitions:

```cpp
// Proposed
mgfx::theme::setTheme("light", {
    .animated = true,
    .durationMs = 300,
    .easing = mgfx::Easing::EaseInOut
});
```

## Component Theme Coverage

Current state of theme integration across components:

| Component | Uses Theme | Notes |
|-----------|------------|-------|
| `Canvas2D` background | Yes | Via `setFillStyle(theme::background())` |
| `Canvas2D` text | Yes | Via `setFillStyle(theme::text())` |
| `Paragraph` text colors | Partial | Demo uses theme, but ParagraphStyle needs manual setup |
| `VectorStyle` widgets | No | Each widget has independent colors |
| `ImGui` | No | Has its own styling system |
| Shader demos | No | Shaders define their own colors |
| Screenshot overlay | No | Uses hardcoded red/white |

## JavaScript Theme Object Reference

```javascript
Theme = {
    // Current theme name
    current: 'dark',

    // Available themes
    themes: {
        dark: { /* CSS hex colors */ },
        light: { /* CSS hex colors */ }
    },

    // ARGB colors for widget styles
    argb: {
        dark: { /* 0xAARRGGBB values */ },
        light: { /* 0xAARRGGBB values */ }
    },

    // Get current theme colors (CSS hex)
    colors: { background, text, accent, ... },

    // Direct accessors (CSS hex)
    background, backgroundAlt, surface, surfaceAlt,
    text, textDim, textDisabled,
    accent, accentAlt, success, warning, error, info,
    controlBg, controlFg,
    red, orange, yellow, green, cyan, blue, purple, pink,

    // Methods
    set(themeName),           // Switch theme
    getArgb(colorName),       // Get ARGB for current theme
}
```

## Recommended Migration Path

### Phase 1: Consistency (Current)
- [x] Create centralized theme header
- [x] Add Theme to JavaScript preamble
- [x] Add `--theme` CLI argument
- [x] Migrate paragraph_demo to theme
- [x] Migrate widget_demo background/text to theme
- [ ] Audit remaining examples for hardcoded colors

### Phase 2: Widget Integration
- [ ] Add `VectorStyle::fromTheme()` factory
- [ ] Update widget demos to use theme-derived styles
- [ ] Consider theme-aware default styles for widgets

### Phase 3: OS Integration
- [x] Query the OS preference using `Context::systemTheme()`
- [x] Report changes through `SystemThemeChanged`
- [ ] Add an opt-in mode to apply the OS palette automatically

### Phase 4: Advanced Features
- [ ] Theme persistence (save/load preference)
- [ ] Custom theme registration
- [ ] JSON theme file loading
- [ ] Animated theme transitions
- [ ] ImGui theme synchronization

## Color Palette Reference

### Dark Theme
```
Background:     #1a1a1a (neutral dark gray)
Background Alt: #242424 (slightly lighter)
Surface:        #2d2d2d
Surface Alt:    #383838

Text:           #E8E8E8 (warm white)
Text Dim:       #9E9E9E
Text Disabled:  #5C5C5C

Accent:         #5C9CE6 (soft blue)
Accent Alt:     #9575CD (muted purple)
Success:        #66BB6A (green)
Warning:        #FFB74D (amber)
Error:          #EF5350 (red)
Info:           #42A5F5 (blue)
```

### Light Theme
```
Background:     #F5F5F5 (light gray)
Background Alt: #E8E8E8
Surface:        #FFFFFF
Surface Alt:    #FAFAFA

Text:           #1a1a1a (near black)
Text Dim:       #666666
Text Disabled:  #AAAAAA

Accent:         #00897B (teal)
Accent Alt:     #7B1FA2 (purple)
Success:        #388E3C (green)
Warning:        #F57C00 (orange)
Error:          #D32F2F (red)
Info:           #1976D2 (blue)
```

## See Also

- `include/mgfx/mgfx_theme.h` - Theme definitions
- `src/js/mgfx_js_runtime.cpp` - JavaScript Theme object (search for "const Theme")
- `examples/common/example_app.h` - ArgParser with `--theme` support
- `include/mgfx/mgfx_controls_vector.h` - VectorStyle for widgets
