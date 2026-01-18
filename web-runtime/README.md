# MGFX Web Runtime

Two options for running MGFX JavaScript UIs in web browsers:

| Runtime | Size | SkSL Shaders | Use Case |
|---------|------|--------------|----------|
| `mgfx-runtime.js` | ~15KB | No | Simple UIs, minimal footprint |
| `mgfx-canvaskit.js` | ~3MB | **Yes** | Full Skia parity, shader effects |

## Overview

This runtime enables the same JavaScript UI code to run on:

1. **Native MGFX** - Via QuickJS in C++ host applications (desktop plugins)
2. **Web Browsers** - Via this runtime using native HTML5 Canvas

This is ideal for **WClap** (Web CLAP) plugins where UIs need to work both in native DAW hosts and web-based hosts.

## Architecture

```
┌─────────────────────────────────────────────────────────────┐
│                   Your JavaScript UI Code                    │
│              (Uses standard Canvas 2D API)                   │
└─────────────────────────────┬───────────────────────────────┘
                              │
            ┌─────────────────┴─────────────────┐
            │                                   │
┌───────────▼───────────┐         ┌─────────────▼─────────────┐
│   Native MGFX Host    │         │     Web Browser Host      │
│   - QuickJS engine    │         │   - mgfx-runtime.js       │
│   - Skia rendering    │         │   - Native Canvas 2D      │
│   - C++ widgets       │         │   - JS widget impls       │
└───────────────────────┘         └───────────────────────────┘
```

## Quick Start

### Browser Usage

```html
<!DOCTYPE html>
<html>
<head>
    <title>My Plugin UI</title>
</head>
<body>
    <canvas id="pluginCanvas" width="400" height="300"></canvas>

    <script src="mgfx-runtime.js"></script>
    <script>
        const app = new mgfx.MgfxApp('pluginCanvas', {
            onInit: async (app) => {
                // Create widgets
                app.createKnob({
                    x: 50, y: 50,
                    width: 80, height: 80,
                    value: 0.5,
                    label: 'Gain',
                    onValueChange: (v) => console.log('Gain:', v)
                });

                app.createSlider({
                    x: 150, y: 50,
                    width: 30, height: 100,
                    value: 0.7,
                    orientation: 'vertical'
                });
            }
        });

        app.start();
    </script>
</body>
</html>
```

### Cross-Platform Code

Write UI code that works on both platforms:

```javascript
// Detect platform
const isNative = typeof _canvas_fillRect === 'function';
const isBrowser = typeof mgfx !== 'undefined';

// Use standard Canvas 2D API (works everywhere)
function drawKnob(ctx, x, y, radius, value) {
    ctx.beginPath();
    ctx.arc(x, y, radius, 0, Math.PI * 2);
    ctx.fillStyle = '#2d2d2d';
    ctx.fill();

    // Value arc
    const angle = -135 + value * 270;
    const rad = (angle - 90) * Math.PI / 180;
    ctx.beginPath();
    ctx.arc(x, y, radius - 4, -225 * Math.PI / 180, rad);
    ctx.strokeStyle = '#5c9ce6';
    ctx.lineWidth = 3;
    ctx.stroke();
}

// Resource loading abstraction
async function loadImage(path) {
    if (isBrowser) {
        return mgfx.Resources.loadImage(path);
    } else {
        // Native MGFX Image class
        return new Promise((resolve, reject) => {
            const img = new Image();
            img.onload = () => resolve(img);
            img.onerror = reject;
            img.src = path;
        });
    }
}
```

## API Reference

### Core Classes

#### `mgfx.MgfxApp`

Main application class that manages the canvas and widget tree.

```javascript
const app = new mgfx.MgfxApp(canvasOrId, {
    onInit: async (app) => { /* setup */ },
    onRender: (ctx, timestamp, dt) => { /* custom drawing */ },
    autoResize: true  // Handle window resize
});

app.start();   // Begin render loop
app.stop();    // Stop render loop
```

#### `mgfx.Resources`

Resource loading with `res://` path support.

```javascript
mgfx.Resources.setBasePath('./assets/');

const img = await mgfx.Resources.loadImage('res://images/knob.png');
const text = await mgfx.Resources.loadText('res://shaders/effect.txt');
const json = await mgfx.Resources.loadJSON('res://config.json');
```

### Widget Classes

#### `mgfx.VectorKnob`

Rotary knob control with arc indicator.

```javascript
const knob = new mgfx.VectorKnob({
    x: 50, y: 50,
    width: 80, height: 80,
    value: 0.5,              // 0.0 - 1.0
    defaultValue: 0.5,       // Double-click reset
    label: 'Gain',
    bipolar: false,          // Center at 0.5
    showValue: false,        // Show percentage
    mode: 'vertical',        // 'vertical', 'horizontal', 'rotary'
    sensitivity: 200,        // Pixels for full range
    style: new mgfx.VectorStyle({ fgColor: '#5c9ce6' }),
    onValueChange: (value, knob) => { }
});
```

#### `mgfx.VectorSlider`

Linear slider control.

```javascript
const slider = new mgfx.VectorSlider({
    x: 150, y: 50,
    width: 30, height: 100,
    value: 0.5,
    orientation: 'vertical',  // or 'horizontal'
    bipolar: false,
    handleSize: 20,
    style: new mgfx.VectorStyle(),
    onValueChange: (value) => { }
});
```

#### `mgfx.VectorButton`

Momentary push button.

```javascript
const button = new mgfx.VectorButton({
    x: 50, y: 150,
    width: 80, height: 30,
    label: 'Bypass',
    style: new mgfx.VectorStyle(),
    onClick: (button) => { }
});
```

#### `mgfx.VectorSwitch`

Toggle switch control.

```javascript
const sw = new mgfx.VectorSwitch({
    x: 150, y: 150,
    width: 50, height: 24,
    value: 0,           // 0 = off, 1 = on
    numStates: 2,       // Can have more states
    style: new mgfx.VectorStyle(),
    onValueChange: (value) => { }
});
```

#### `mgfx.BitmapKnob`

Sprite-sheet based knob (filmstrip).

```javascript
const bitmapKnob = new mgfx.BitmapKnob({
    x: 50, y: 50,
    frameCount: 127,          // Frames in sprite sheet
    orientation: 'vertical',   // Sprite layout
    onValueChange: (value) => { }
});

await bitmapKnob.loadImage('res://knobs/metal-knob.png');
```

### Styling

```javascript
const style = new mgfx.VectorStyle({
    bgColor: '#2d2d2d',
    fgColor: '#5c9ce6',
    frameColor: '#404040',
    textColor: '#e8e8e8',
    trackColor: '#1a1a1a',
    roundness: 6,
    frameThickness: 1,
    indicatorThickness: 2
});
```

### Theme System

```javascript
// Built-in themes
mgfx.Theme.setTheme('dark');  // or 'light'

// Access current theme colors
const bg = mgfx.Theme.current.background;
const accent = mgfx.Theme.current.accent;

// Color conversion utilities
const argb = mgfx.Theme.hexToArgb('#5c9ce6');
const rgba = mgfx.Theme.argbToRgba(0xFF5C9CE6);
```

## What's NOT Supported (vs Native MGFX)

The browser runtime focuses on Canvas 2D compatibility. These MGFX features require native:

| Feature | Status | Alternative |
|---------|--------|-------------|
| RuntimeShader (SkSL) | Not supported | WebGL shaders |
| Camera capture | Not supported | getUserMedia |
| Native popup menus | Not supported | Custom dropdowns |
| SVGImage | Partial | Use `<img>` with SVG |
| Multi-window | Not applicable | N/A |
| Extended Path2D ops | Partial | Standard Path2D |

## File Structure

```
web-runtime/
├── mgfx-runtime.js          # Lightweight Canvas 2D runtime (~15KB)
├── mgfx-canvaskit.js        # CanvasKit/Skia runtime (full SkSL)
├── README.md
└── examples/
    ├── demo.html                  # Widget showcase
    ├── cross-platform-ui.js       # Cross-platform UI code
    ├── cross-platform-demo.html   # Cross-platform demo
    └── canvaskit-shaders.html     # SkSL shader demo
```

## CanvasKit Runtime (Full Skia)

For UIs that need SkSL shaders, use the CanvasKit-based runtime:

```html
<script src="mgfx-canvaskit.js"></script>
<script>
    // Initialize (downloads ~3MB WASM)
    await mgfxCK.init();

    const app = new mgfxCK.MgfxCKApp('myCanvas', {
        onInit: async (app, ctx) => {
            // Load SkSL shader
            const shader = new mgfxCK.RuntimeShader(`
                uniform float2 iResolution;
                uniform float iTime;

                float4 main(float2 fragCoord) {
                    float2 uv = fragCoord / iResolution;
                    float3 col = 0.5 + 0.5 * cos(iTime + uv.xyx + float3(0,2,4));
                    return float4(col, 1.0);
                }
            `);
        },

        onRender: (ctx, timestamp) => {
            shader.setUniform('iResolution', ctx.width, ctx.height);
            shader.setUniform('iTime', timestamp / 1000);
            ctx.fillWithShader(shader);
        }
    });

    app.start();
</script>
```

### CanvasKit API

```javascript
// RuntimeShader - SkSL support
const shader = new mgfxCK.RuntimeShader(skslSource);
shader.setUniform('iTime', 1.5);
shader.setUniform('color', 1.0, 0.5, 0.2, 1.0);
shader.getUniforms();  // [{name, offset, columns, rows}, ...]

// Load from file
const shader = await mgfxCK.RuntimeShader.fromFile('res://shaders/glow.sksl');

// Draw with shader
ctx.fillWithShader(shader);
ctx.fillRectWithShader(x, y, w, h, shader);
```

### When to Use CanvasKit

| Use CanvasKit | Use Pure Canvas 2D |
|---------------|-------------------|
| Plugin has custom SkSL shaders | Simple controls only |
| Need identical Skia rendering | Minimal download size critical |
| Complex path operations | Basic widgets sufficient |
| Advanced text (SkParagraph) | Standard text rendering OK |

## WClap Integration

For WClap plugins, bundle your UI like this:

```
my-plugin.wclap/
├── manifest.json
├── processor.js         # Audio processing (AudioWorklet)
├── ui/
│   ├── main.js          # Your cross-platform UI code
│   └── resources/
│       ├── images/
│       │   └── knob.png
│       └── fonts/
└── web/
    └── mgfx-runtime.js  # Include for web hosts
```

The native host (DAW) loads `ui/main.js` with MGFX/QuickJS.
The web host loads it with `mgfx-runtime.js` in a browser context.

## Building

The runtime is a single JavaScript file with no dependencies. For production:

```bash
# Minify (optional)
npx terser mgfx-runtime.js -o mgfx-runtime.min.js -c -m
```

## License

Same license as MGFX.
