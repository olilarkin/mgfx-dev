---
name: mgfx-js
description: Write JavaScript scripts for MGFX using the Canvas 2D API, multi-window support, camera capture, and animation. Scripts run in js_canvas_demo with hot-reload support.
---

# MGFX JavaScript Scripting

Write JavaScript scripts that run in `js_canvas_demo` with HTML5-like Canvas 2D API, multi-window support, and camera capture.

## Running Scripts

```bash
./build/release/js_canvas_demo path/to/script.js
```

Press `Cmd+R` (Mac) or `Ctrl+R` to hot-reload the script during development.

## Global Objects

| Object | Description |
|--------|-------------|
| `ctx` | CanvasRenderingContext2D for the main window |
| `canvas` | Main canvas element with `width` and `height` |
| `overlayCtx` | Overlay CanvasRenderingContext2D (renders after post-processing) |
| `overlay` | Overlay canvas element with `width` and `height` |
| `imgui` | ImGui widget API (begin, end, button, slider, etc.) |
| `postprocess` | Post-processing effect API |
| `mgfx` | MGFX API for windows, utilities |
| `console` | Logging (`log`, `warn`, `error`) |
| `FrameCapture` | Class for capturing screenshots (see Frame Capture section) |
| `CameraCapture` | Class for webcam capture (see Camera Capture section) |

## Canvas 2D API

Standard HTML5 Canvas 2D API is available:

```javascript
// Drawing
ctx.fillStyle = '#FF6B6B';
ctx.fillRect(x, y, width, height);
ctx.strokeRect(x, y, width, height);
ctx.clearRect(x, y, width, height);

// Paths
ctx.beginPath();
ctx.moveTo(x, y);
ctx.lineTo(x, y);
ctx.arc(x, y, radius, startAngle, endAngle);
ctx.quadraticCurveTo(cpx, cpy, x, y);
ctx.bezierCurveTo(cp1x, cp1y, cp2x, cp2y, x, y);
ctx.closePath();
ctx.fill();
ctx.stroke();

// Text
ctx.font = '24px sans-serif';
ctx.fillText('Hello', x, y);
ctx.strokeText('Hello', x, y);
ctx.textAlign = 'center';  // 'left', 'right', 'center'
ctx.textBaseline = 'middle';  // 'top', 'middle', 'bottom'

// Transforms
ctx.save();
ctx.restore();
ctx.translate(x, y);
ctx.rotate(angle);
ctx.scale(sx, sy);

// Styles
ctx.fillStyle = '#RRGGBB' | 'rgba(r,g,b,a)';
ctx.strokeStyle = '#RRGGBB';
ctx.lineWidth = 2;
ctx.lineCap = 'round';  // 'butt', 'round', 'square'
ctx.lineJoin = 'round';  // 'miter', 'round', 'bevel'
ctx.globalAlpha = 0.5;
```

## Animation Loop

```javascript
function draw() {
    const w = ctx.canvas.width;
    const h = ctx.canvas.height;

    // Clear
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(0, 0, w, h);

    // Draw your content
    ctx.fillStyle = '#4ECDC4';
    ctx.beginPath();
    ctx.arc(w/2, h/2, 50, 0, Math.PI * 2);
    ctx.fill();

    requestAnimationFrame(draw);
}

draw();
```

## Event Handling (Main Window)

```javascript
canvas.addEventListener('mousemove', (e) => {
    const x = e.clientX;
    const y = e.clientY;
});

canvas.addEventListener('mousedown', (e) => {
    if (e.button === 0) { /* left click */ }
});

canvas.addEventListener('keydown', (e) => {
    console.log('Key:', e.key);
});
```

## Game Controllers

The browser's Gamepad API, so browser game code runs unchanged (`examples/js_canvas/scripts/gamepad.js`):

```javascript
window.addEventListener('gamepadconnected', (e) => console.log(e.gamepad.id, e.gamepad.index));
window.addEventListener('gamepaddisconnected', (e) => console.log('gone', e.gamepadIndex));

function frame() {
    for (const pad of navigator.getGamepads()) {
        if (!pad) continue;
        const [x, y] = pad.axes;                   // left stick; axes[2], axes[3] right stick
        if (pad.buttons[0].pressed) { /* A / Cross */ }
        const boost = pad.buttons[7].value;        // right trigger, 0..1
        pad.vibrationActuator?.playEffect('dual-rumble', { duration: 100, strongMagnitude: 0.5, weakMagnitude: 0.5 });
    }
    requestAnimationFrame(frame);
}
```

Standard layout: buttons 0-3 = south/east/west/north (A/B/X/Y), 4/5 shoulders, 6/7 triggers (analog `.value`), 8 back, 9 start, 10/11 stick clicks, 12-15 d-pad up/down/left/right, 16 guide, 17 touchpad.

MGFX additions (absent in browsers, so feature-test them):

| API | Description |
|-----|-------------|
| `pad.name`, `pad.type` | Controller name; `'xbox360'`, `'xboxone'`, `'ps4'`, `'ps5'`, `'switchpro'`, ... |
| `pad.battery` | `{ state: 'battery'/'charging'/'charged'/'wired'/'unknown', level: 0..1 or null }` |
| `pad.touch`, `pad.extraButtons` | Touchpad finger `{down, x, y, pressure}`; paddles/misc buttons by name |
| `pad.setLED(r, g, b)`, `pad.setPlayerIndex(n)` | Light bar, player LEDs |
| `pad.enableSensor('gyroscope' \| 'accelerometer')`, `pad.sensor(name)` | Motion, `[x, y, z]` |
| `vibrationActuator.playEffect('trigger-rumble', {leftTrigger, rightTrigger, duration})` | Trigger motors |
| `'gamepadbuttondown'` / `'gamepadbuttonup'` events | `{ gamepadIndex, button (standard index), name, gamepad }` |
| `'gamepadaxismove'` event | `{ gamepadIndex, axis (0-3, -1 for triggers), name, value, gamepad }` |
| `navigator.attachVirtualGamepad(name, type)` | Software pad for testing: `setButton('a', true)`, `setAxis('leftx', -1)`, `setTouch(down, x, y)`, `detach()`; null until controller support has started (after the first frame) |
| `navigator.addGamepadMappings(text)` | SDL_GameControllerDB lines |

## Multi-Window API

Create and manage multiple windows:

```javascript
// Create a window with options
const win = mgfx.createWindow({
    title: 'My Window',
    width: 400,
    height: 300,
    x: 100,              // Position (optional)
    y: 100,
    centered: true,      // Center on screen (overrides x/y)
    resizable: true,
    hidden: false,       // Start hidden
    minimized: false,    // Start minimized
    maximized: false,    // Start maximized
    fullscreen: false,   // Start fullscreen
});

// Window properties (read-only)
win.id              // Window ID
win.width           // Current width
win.height          // Current height
win.isValid         // Window still exists
win.isVisible       // Visibility state
win.isMinimized     // Minimized state
win.isMaximized     // Maximized state
win.isFullscreen    // Fullscreen state
win.hasFocus        // Has keyboard focus

// Window control methods
win.show()                    // Show window
win.hide()                    // Hide window
win.minimize()                // Minimize to dock/taskbar
win.maximize()                // Maximize window
win.restore()                 // Restore from minimized/maximized
win.setFullscreen(true/false) // Toggle fullscreen
win.focus()                   // Request keyboard focus
win.invalidate()              // Request redraw
win.destroy()                 // Close and destroy window

// Render callback (called each frame)
win.setRenderCallback((timestamp) => {
    // Use ctx to draw - it's automatically set up for this window
    ctx.fillStyle = '#333';
    ctx.fillRect(0, 0, win.width, win.height);
});

// Event callbacks
win.onClick((x, y) => { });           // Mouse click
win.onMouseMove((x, y) => { });       // Mouse movement
win.onKeyDown((event) => { });        // Key pressed (when focused)
win.onKeyUp((event) => { });          // Key released (when focused)
win.onFocus(() => { });               // Window gained focus
win.onBlur(() => { });                // Window lost focus

// Utility
mgfx.getWindowCount()  // Number of open windows
```

### Per-Window Keyboard Events

Each window receives keyboard events **only when it has focus**:
- Secondary windows get `onKeyDown`/`onKeyUp` only when focused
- Main window's `canvas.addEventListener('keydown', ...)` only fires when main window is focused
- Use `onFocus`/`onBlur` to track focus state

### Multi-Window Example

```javascript
let secondaryWin = null;

// Toggle secondary window with 'W' key
canvas.addEventListener('keydown', (e) => {
    if (e.key.toLowerCase() === 'w') {
        if (secondaryWin && secondaryWin.isValid) {
            secondaryWin.destroy();
            secondaryWin = null;
        } else {
            secondaryWin = mgfx.createWindow({
                title: 'Secondary',
                width: 300,
                height: 200,
                centered: true
            });

            secondaryWin.setRenderCallback(() => {
                ctx.fillStyle = secondaryWin.hasFocus ? '#2d2d44' : '#3d3d54';
                ctx.fillRect(0, 0, secondaryWin.width, secondaryWin.height);

                ctx.fillStyle = '#fff';
                ctx.font = '14px sans-serif';
                ctx.fillText('Secondary Window', 10, 30);
            });

            secondaryWin.onKeyDown((e) => {
                console.log('Secondary key:', e.key);
            });
        }
    }
});
```

## Overlay Canvas (HUD Rendering)

When using post-processing effects (CRT, bloom, etc.), the main canvas is processed through the effect chain. The **overlay canvas** renders *after* post-processing, keeping HUD elements crisp and undistorted.

```javascript
// Main canvas - affected by post-processing
postprocess.addEffect('crt', { scanlineIntensity: 0.4, curvature: 0.06 });

function draw(t) {
    // Game rendering - goes through CRT effect
    ctx.fillStyle = '#000';
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    drawGameScene();
    requestAnimationFrame(draw);
}

// Overlay rendering - NOT affected by post-processing
setOverlayRender(function() {
    // HUD stays crisp even with CRT distortion
    overlayCtx.font = '24px monospace';
    overlayCtx.fillStyle = '#fff';
    overlayCtx.fillText('SCORE: ' + score, 20, 40);
    overlayCtx.fillText('LIVES: ' + lives, 20, 70);
});

requestAnimationFrame(draw);
```

### Overlay Global Objects

| Object | Description |
|--------|-------------|
| `overlayCtx` | CanvasRenderingContext2D for overlay (same API as `ctx`) |
| `overlay` | Overlay canvas element with `width` and `height` |
| `setOverlayRender(fn)` | Register overlay render callback |

The `overlayCtx` object has the **identical API** to `ctx` - all Canvas 2D methods and properties work the same way.

### Render Order

```
Canvas (ctx) → Post-Processing → Overlay (overlayCtx) → ImGui → Screen
```

## ImGui Bindings

Dear ImGui widgets are available for quick UI creation. ImGui renders on top of everything (after overlay canvas).

```javascript
setImGuiRender(function() {
    if (imgui.begin('Settings')) {
        imgui.text('Game Settings');

        // Sliders return new values
        volume = imgui.sliderFloat('Volume', volume, 0, 1);
        difficulty = imgui.sliderInt('Difficulty', difficulty, 1, 10);

        // Buttons return true when clicked
        if (imgui.button('Restart Game')) {
            restartGame();
        }

        // Checkboxes return new boolean value
        musicEnabled = imgui.checkbox('Music', musicEnabled);

        // Combos return new index
        weaponType = imgui.combo('Weapon', weaponType, ['Laser', 'Missile', 'Plasma']);

        // Color pickers return [r,g,b] or [r,g,b,a] arrays (0-1 range)
        bgColor = imgui.colorEdit3('Background', bgColor);
    }
    imgui.end();
});
```

### Window Functions

| Function | Description |
|----------|-------------|
| `imgui.begin(name, flags?)` | Begin window, returns bool (visible) |
| `imgui.end()` | End window (always call after begin) |
| `imgui.setNextWindowPos(x, y, cond?)` | Set next window position |
| `imgui.setNextWindowSize(w, h, cond?)` | Set next window size |

Window flags (combine with `|`):
- `imgui.WindowFlags.NoTitleBar`
- `imgui.WindowFlags.NoResize`
- `imgui.WindowFlags.NoMove`
- `imgui.WindowFlags.NoBackground`
- `imgui.WindowFlags.AlwaysAutoResize`

Condition flags for position/size:
- `imgui.Cond.Always` - Set every frame
- `imgui.Cond.Once` - Set once per session
- `imgui.Cond.FirstUseEver` - Set only if never used before

### Widget Functions

| Function | Returns | Description |
|----------|---------|-------------|
| `imgui.text(str)` | void | Static text |
| `imgui.textColored([r,g,b,a], str)` | void | Colored text (0-1 range) |
| `imgui.button(label, w?, h?)` | bool | Button, true when clicked |
| `imgui.checkbox(label, value)` | bool | Checkbox, returns new value |
| `imgui.sliderFloat(label, value, min, max)` | number | Float slider |
| `imgui.sliderInt(label, value, min, max)` | number | Integer slider |
| `imgui.inputText(label, value, maxLen?)` | string | Text input |
| `imgui.combo(label, index, items[])` | number | Dropdown, returns index |
| `imgui.colorEdit3(label, [r,g,b])` | array | RGB picker (0-1 range) |
| `imgui.colorEdit4(label, [r,g,b,a])` | array | RGBA picker (0-1 range) |
| `imgui.progressBar(fraction, w?, h?)` | void | Progress bar (0-1) |

### Layout Functions

| Function | Description |
|----------|-------------|
| `imgui.separator()` | Horizontal line |
| `imgui.sameLine(offset?, spacing?)` | Next widget on same line |
| `imgui.spacing()` | Vertical spacing |
| `imgui.collapsingHeader(label)` | Collapsible section, returns bool |
| `imgui.treeNode(label)` | Tree node, returns bool (call treePop if true) |
| `imgui.treePop()` | End tree node |

### ImGui Example

```javascript
let showSettings = true;
let volume = 0.8;
let difficulty = 5;
let bgColor = [0.1, 0.1, 0.2];

setImGuiRender(function() {
    // Info overlay (no title bar, auto-size)
    imgui.setNextWindowPos(10, 10, imgui.Cond.Always);
    if (imgui.begin('##info', imgui.WindowFlags.NoTitleBar |
                              imgui.WindowFlags.AlwaysAutoResize |
                              imgui.WindowFlags.NoBackground)) {
        imgui.textColored([1, 1, 1, 0.7], 'FPS: 60');
        showSettings = imgui.checkbox('Settings', showSettings);
    }
    imgui.end();

    // Settings window
    if (showSettings) {
        imgui.setNextWindowPos(20, 100, imgui.Cond.FirstUseEver);
        imgui.setNextWindowSize(300, 200, imgui.Cond.FirstUseEver);

        if (imgui.begin('Game Settings')) {
            if (imgui.collapsingHeader('Audio')) {
                volume = imgui.sliderFloat('Volume', volume, 0, 1);
            }
            if (imgui.collapsingHeader('Gameplay')) {
                difficulty = imgui.sliderInt('Difficulty', difficulty, 1, 10);
            }
            if (imgui.collapsingHeader('Visual')) {
                bgColor = imgui.colorEdit3('Background', bgColor);
            }
        }
        imgui.end();
    }
});
```

## Camera Capture

Access webcam and draw frames to canvas:

```javascript
// Enumerate cameras
const cameras = CameraCapture.enumerate();
cameras.forEach(cam => console.log(`${cam.name} (id: ${cam.id})`));

// Create and open camera
const camera = new CameraCapture();
camera.open();  // Opens first camera
// Or: camera.open(cameras[0].id);  // Specific camera

// Check permission state
camera.permissionState  // 'pending', 'approved', 'denied'
camera.isApproved       // boolean

// In animation loop
function draw() {
    if (camera.updateFrame()) {
        // Draw camera to canvas
        camera.draw(0, 0);  // At position
        camera.draw(0, 0, canvas.width, canvas.height);  // Scaled
        camera.draw(sx, sy, sw, sh, dx, dy, dw, dh);  // Region
    }
    requestAnimationFrame(draw);
}

// Cleanup
camera.close();
camera.destroy();
```

**Note:** Camera requires macOS app bundle with `NSCameraUsageDescription` in Info.plist.

## Frame Capture (Screenshots)

Capture the rendered frame programmatically:

```javascript
// Create capture object
const capture = new FrameCapture();

// Save to file (async - happens next frame)
capture.saveToFile('/tmp/screenshot.png');
capture.saveToFile('/tmp/screenshot.jpg', 90);  // JPEG with quality

// Check capture state
capture.isPending;   // true while waiting for frame
capture.isReady;     // true when data available
capture.width;       // captured frame width
capture.height;      // captured frame height

// Get as data URL (when isReady)
const dataUrl = capture.getDataURL('image/png');
const jpegUrl = capture.getDataURL('image/jpeg', 0.9);  // quality 0-1

// Clear state after reading
capture.clearReady();

// Cleanup
capture.destroy();
```

### Promise-based API

```javascript
const capture = new FrameCapture();

// Capture and get data URL
const frame = await capture.captureFrame({
    mimeType: 'image/png',  // or 'image/jpeg'
    quality: 0.92,          // for JPEG
    region: { x: 0, y: 0, w: 100, h: 100 }  // optional
});
console.log(`Captured ${frame.width}x${frame.height}`);
console.log(frame.dataURL);  // data:image/png;base64,...

// Save to file and wait for completion
await capture.saveToFileAsync('/tmp/screenshot.png');
```

### Capture with Region

```javascript
// Capture specific region
capture.request({ x: 100, y: 100, w: 200, h: 150 });
capture.saveToFile('/tmp/region.png', 90, { x: 100, y: 100, w: 200, h: 150 });
```

### Important Timing Note

**Always use `requestAnimationFrame` when drawing content to capture.** Drawing in script load happens before the canvas is connected to the rendering surface.

```javascript
// CORRECT - draw in animation frame
function draw() {
    ctx.fillStyle = '#2288CC';
    ctx.fillRect(0, 0, canvas.width, canvas.height);

    // Now capture
    const capture = new FrameCapture();
    capture.saveToFile('/tmp/screenshot.png');
}
requestAnimationFrame(draw);

// WRONG - drawing at script load time won't be captured
ctx.fillRect(0, 0, 100, 100);  // This happens before render
capture.saveToFile('/tmp/screenshot.png');  // Captures empty frame
```

## Math Utilities

```javascript
Math.PI
Math.sin(angle)
Math.cos(angle)
Math.random()        // 0 to 1
Math.floor(n)
Math.ceil(n)
Math.abs(n)
Math.min(a, b)
Math.max(a, b)
```

## Example Scripts

Located in `examples/js_canvas/scripts/`:

| Script | Description |
|--------|-------------|
| `alpaca_tunnel.js` | Psychedelic tunnel shooter: bloom/chromatic effects, trails, overlay HUD, sound |
| `crt_space_invaders.js` | Space Invaders with CRT effects and overlay HUD |
| `imgui_demo.js` | ImGui widgets controlling canvas rendering |
| `multiwindow_demo.js` | Multi-window with per-window keyboard events |
| `camera_demo.js` | Webcam capture and display |
| `gamepad.js` | Game controllers via `navigator.getGamepads()`, rumble, light bar |
| `particles.js` | Particle system animation |
| `clock.js` | Analog clock |

## Quick Start Template

```javascript
// State
let time = 0;

// Animation loop
function draw() {
    const w = ctx.canvas.width;
    const h = ctx.canvas.height;

    // Clear background
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(0, 0, w, h);

    // Draw animated circle
    const x = w/2 + Math.cos(time) * 100;
    const y = h/2 + Math.sin(time) * 100;

    ctx.fillStyle = '#4ECDC4';
    ctx.beginPath();
    ctx.arc(x, y, 30, 0, Math.PI * 2);
    ctx.fill();

    time += 0.02;
    requestAnimationFrame(draw);
}

// Event handling
canvas.addEventListener('mousedown', (e) => {
    console.log('Click at', e.clientX, e.clientY);
});

canvas.addEventListener('keydown', (e) => {
    console.log('Key:', e.key);
});

// Start
console.log('Script loaded');
draw();
```
