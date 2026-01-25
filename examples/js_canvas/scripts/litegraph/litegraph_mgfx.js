// litegraph_mgfx.js - Entry point for litegraph in MGFX
// Loads shims and configures litegraph for MGFX environment

// Import shims - these set up the global environment
import './shims/document.js';
import './shims/storage.js';
import './shims/events.js';

// Import context menu adapter (uses MGFX native PopupMenu)
import './menus/context_menu.js';

// Import litegraph - it will attach to globalThis via its IIFE
import './litegraph.js';

// Initialize the main canvas reference for the shims
// Call this before creating any LGraphCanvas
export function initCanvas(width, height) {
    if (typeof __setMainCanvas === 'function') {
        __setMainCanvas(canvas, width || ctx.canvas.width, height || ctx.canvas.height);
    }
}

// Auto-initialize with default canvas dimensions if available
if (typeof canvas !== 'undefined' && typeof ctx !== 'undefined') {
    initCanvas(ctx.canvas.width, ctx.canvas.height);
}

// Log version
if (typeof LiteGraph !== 'undefined') {
    console.log('LiteGraph ' + LiteGraph.VERSION + ' loaded for MGFX');
}
