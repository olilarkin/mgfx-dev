# LiteGraph.js Port for MGFX

This is a port of [litegraph.js](https://github.com/jagenjo/litegraph.js) (~14,400 lines) to run in MGFX's QuickJS JavaScript environment using a shim layer approach.

## Architecture

```
litegraph/
├── litegraph_mgfx.js       # Entry point - loads shims then litegraph
├── litegraph.js            # Original with ~6 lines patched
├── demo.js                 # Example usage
├── shims/
│   ├── document.js         # Fake DOM (document, window, elements)
│   ├── storage.js          # In-memory localStorage
│   └── events.js           # Event property translation
└── menus/
    └── context_menu.js     # MGFX native PopupMenu adapter
```

## What's Missing in MGFX (vs Browser)

| Browser Feature | MGFX Solution |
|-----------------|---------------|
| `document.createElement()` | Fake DOM elements that do nothing |
| `document.body` | Stub with no-op appendChild/removeChild |
| `window.requestAnimationFrame` | Copy from globalThis to window |
| `localStorage` | In-memory object storage |
| `e.which` (mouse button) | Translate from `e.button` (0/1/2 → 1/2/3) |
| `e.wheelDeltaY` | Convert from `e.deltaY` |
| `e.target.localName` | Add to fake elements and event targets |
| Wheel event coordinates | Track last mouse position, inject into wheel events |
| DOM context menus | MGFX native `PopupMenu` with submenu support |
| OffscreenCanvas | Share main canvas (redraws background each frame) |

## Patches to litegraph.js

Only 6 lines modified from the original:

1. **Line 14431** - Use `globalThis` instead of `this` for ES module compatibility:
   ```javascript
   })(typeof globalThis !== 'undefined' ? globalThis : ...
   ```

2. **Line 5653** - Share canvas as bgcanvas (no OffscreenCanvas):
   ```javascript
   if (typeof __MGFX__ === 'undefined') {
       this.bgcanvas = document.createElement("canvas");
   } else {
       this.bgcanvas = this.canvas;
   }
   ```

3. **Line 5753** - Canvas-based keyup listener instead of document:
   ```javascript
   (typeof __MGFX__ !== 'undefined' ? canvas : document)
       .addEventListener("keyup", this._key_callback, true);
   ```

4. **Line 5876** - Return global window from getCanvasWindow():
   ```javascript
   if (typeof __MGFX__ !== 'undefined') { return window; }
   ```

5. **Line 14055** - Use MGFXContextMenu for native popup menus:
   ```javascript
   LiteGraph.ContextMenu = (typeof MGFXContextMenu !== 'undefined')
       ? MGFXContextMenu : ContextMenu;
   ```

6. **Line 14060** - Skip DOM menu cleanup in MGFX mode

## Event Translation

MGFX events use different conventions than browser events:

```javascript
// Mouse buttons: MGFX uses 0/1/2, litegraph expects 1/2/3
wrapped.which = e.button + 1;

// Wheel: MGFX uses deltaY, litegraph expects wheelDeltaY (inverted, scaled)
wrapped.wheelDeltaY = -e.deltaY * 40;

// Wheel events lack coordinates - track from mousemove
if (wrapped.clientX === undefined) {
    wrapped.clientX = lastMouseX;
    wrapped.clientY = lastMouseY;
}
```

## Context Menu Integration

Litegraph's DOM-based `ContextMenu` is replaced with MGFX's native `PopupMenu`:

- Supports nested submenus via capture mechanism
- Intercepts litegraph's callback-based submenu creation
- Pre-builds native submenu hierarchy before showing

## Usage

```javascript
import './litegraph_mgfx.js';

const graph = new LGraph();
const graphCanvas = new LGraphCanvas(canvasWrapper, graph);

// Register custom nodes
LiteGraph.registerNodeType("my/node", MyNodeClass);

// Run
graph.start();
function draw() {
    graph.runStep();
    graphCanvas.draw(true, true);
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
```

## Running the Demo

```bash
./build/release/js_canvas_demo examples/js_canvas/scripts/litegraph/demo.js
```

Controls:
- **Scroll** - Zoom in/out
- **Drag canvas** - Pan view
- **Drag node** - Move node
- **Right-click** - Context menu (add nodes)
- **Click output → drag to input** - Connect nodes

## Limitations

- No clipboard integration (copy/paste works within session only)
- No file save/load dialogs
- Background redraws every frame (no caching without OffscreenCanvas)
- Some node types unavailable (WebGL, Audio nodes that need browser APIs)
