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
| `mgfx` | MGFX API for windows, utilities |
| `console` | Logging (`log`, `warn`, `error`) |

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
| `multiwindow_demo.js` | Multi-window with per-window keyboard events |
| `camera_demo.js` | Webcam capture and display |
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
