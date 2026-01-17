/**
 * Cross-Platform MGFX UI
 *
 * This file demonstrates a plugin UI that runs identically on:
 * 1. Native MGFX (via QuickJS in C++ host)
 * 2. Web browsers (via mgfx-runtime.js)
 *
 * The code uses only the common Canvas 2D API subset.
 */

// Detect platform
const isNative = typeof _canvas_fillRect === 'function';
const isBrowser = typeof window !== 'undefined' && typeof mgfx !== 'undefined';

console.log(`Running on: ${isNative ? 'Native MGFX' : 'Browser'}`);

// ============================================================================
// Platform Abstraction Layer
// ============================================================================

const Platform = {
    /**
     * Load an image resource
     * Works with res:// paths on native, converts to HTTP on browser
     */
    async loadImage(path) {
        if (isNative) {
            // Native MGFX - use built-in Image class
            return new Promise((resolve, reject) => {
                const img = new Image();
                img.onload = () => resolve(img);
                img.onerror = (e) => reject(new Error(e));
                img.src = path;
            });
        } else {
            // Browser - use mgfx.Resources
            return mgfx.Resources.loadImage(path);
        }
    },

    /**
     * Get current timestamp in milliseconds
     */
    now() {
        return performance.now();
    }
};

// ============================================================================
// Shared UI Components (Pure Canvas 2D)
// ============================================================================

/**
 * Draw a rounded rectangle
 */
function roundRect(ctx, x, y, w, h, r) {
    r = Math.min(r, w / 2, h / 2);
    ctx.beginPath();
    ctx.moveTo(x + r, y);
    ctx.lineTo(x + w - r, y);
    ctx.quadraticCurveTo(x + w, y, x + w, y + r);
    ctx.lineTo(x + w, y + h - r);
    ctx.quadraticCurveTo(x + w, y + h, x + w - r, y + h);
    ctx.lineTo(x + r, y + h);
    ctx.quadraticCurveTo(x, y + h, x, y + h - r);
    ctx.lineTo(x, y + r);
    ctx.quadraticCurveTo(x, y, x + r, y);
    ctx.closePath();
}

/**
 * Simple Knob class using pure Canvas 2D
 * Works on both native MGFX and browser
 */
class SimpleKnob {
    constructor(x, y, size, options = {}) {
        this.x = x;
        this.y = y;
        this.size = size;
        this.value = options.value !== undefined ? options.value : 0.5;
        this.label = options.label || '';
        this.color = options.color || '#5c9ce6';
        this.bgColor = options.bgColor || '#2d2d2d';
        this.trackColor = options.trackColor || '#1a1a1a';
        this.bipolar = options.bipolar || false;
        this.onChange = options.onChange || null;

        this.startAngle = -135;
        this.endAngle = 135;
        this._dragging = false;
        this._lastY = 0;
    }

    draw(ctx) {
        const cx = this.x + this.size / 2;
        const cy = this.y + this.size / 2;
        const radius = this.size / 2 - 4;

        // Background
        ctx.beginPath();
        ctx.arc(cx, cy, radius, 0, Math.PI * 2);
        ctx.fillStyle = this.bgColor;
        ctx.fill();

        // Track
        const trackRadius = radius - 4;
        const startRad = (this.startAngle - 90) * Math.PI / 180;
        const endRad = (this.endAngle - 90) * Math.PI / 180;

        ctx.beginPath();
        ctx.arc(cx, cy, trackRadius, startRad, endRad);
        ctx.strokeStyle = this.trackColor;
        ctx.lineWidth = 3;
        ctx.lineCap = 'round';
        ctx.stroke();

        // Value arc
        const valueAngle = this.startAngle + this.value * (this.endAngle - this.startAngle);
        const valueRad = (valueAngle - 90) * Math.PI / 180;

        let arcStart = startRad;
        if (this.bipolar) {
            const centerRad = ((this.startAngle + this.endAngle) / 2 - 90) * Math.PI / 180;
            arcStart = this.value >= 0.5 ? centerRad : valueRad;
            const arcEnd = this.value >= 0.5 ? valueRad : centerRad;
            ctx.beginPath();
            ctx.arc(cx, cy, trackRadius, arcStart, arcEnd);
        } else {
            ctx.beginPath();
            ctx.arc(cx, cy, trackRadius, startRad, valueRad);
        }
        ctx.strokeStyle = this.color;
        ctx.lineWidth = 3;
        ctx.lineCap = 'round';
        ctx.stroke();

        // Indicator
        const indRadius = radius - 10;
        const indX = cx + Math.cos(valueRad) * indRadius;
        const indY = cy + Math.sin(valueRad) * indRadius;

        ctx.beginPath();
        ctx.moveTo(cx, cy);
        ctx.lineTo(indX, indY);
        ctx.strokeStyle = this.color;
        ctx.lineWidth = 2;
        ctx.stroke();

        // Center dot
        ctx.beginPath();
        ctx.arc(cx, cy, 3, 0, Math.PI * 2);
        ctx.fillStyle = this.color;
        ctx.fill();

        // Label
        if (this.label) {
            ctx.fillStyle = '#9e9e9e';
            ctx.font = '11px sans-serif';
            ctx.textAlign = 'center';
            ctx.textBaseline = 'top';
            ctx.fillText(this.label, cx, this.y + this.size + 4);
        }
    }

    containsPoint(px, py) {
        const cx = this.x + this.size / 2;
        const cy = this.y + this.size / 2;
        const dx = px - cx;
        const dy = py - cy;
        return Math.sqrt(dx * dx + dy * dy) <= this.size / 2;
    }

    onMouseDown(x, y) {
        if (!this.containsPoint(x, y)) return false;
        this._dragging = true;
        this._lastY = y;
        return true;
    }

    onMouseDrag(x, y, modifiers) {
        if (!this._dragging) return false;

        let delta = -(y - this._lastY) / 200;
        if (modifiers && modifiers.shift) {
            delta *= 0.1;
        }

        this.setValue(this.value + delta);
        this._lastY = y;
        return true;
    }

    onMouseUp() {
        this._dragging = false;
    }

    setValue(v) {
        const old = this.value;
        this.value = Math.max(0, Math.min(1, v));
        if (this.value !== old && this.onChange) {
            this.onChange(this.value);
        }
    }

    resetToDefault() {
        this.setValue(0.5);
    }
}

/**
 * Simple Button class
 */
class SimpleButton {
    constructor(x, y, width, height, label, options = {}) {
        this.x = x;
        this.y = y;
        this.width = width;
        this.height = height;
        this.label = label;
        this.color = options.color || '#5c9ce6';
        this.bgColor = options.bgColor || '#2d2d2d';
        this.textColor = options.textColor || '#e8e8e8';
        this.onClick = options.onClick || null;
        this.pressed = false;
    }

    draw(ctx) {
        // Background
        ctx.fillStyle = this.pressed ? this.color : this.bgColor;
        roundRect(ctx, this.x, this.y, this.width, this.height, 4);
        ctx.fill();

        // Border
        ctx.strokeStyle = '#404040';
        ctx.lineWidth = 1;
        roundRect(ctx, this.x, this.y, this.width, this.height, 4);
        ctx.stroke();

        // Label
        ctx.fillStyle = this.pressed ? this.bgColor : this.textColor;
        ctx.font = '12px sans-serif';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText(this.label, this.x + this.width / 2, this.y + this.height / 2);
    }

    containsPoint(px, py) {
        return px >= this.x && px < this.x + this.width &&
               py >= this.y && py < this.y + this.height;
    }

    onMouseDown(x, y) {
        if (!this.containsPoint(x, y)) return false;
        this.pressed = true;
        return true;
    }

    onMouseUp(x, y) {
        if (this.pressed) {
            this.pressed = false;
            if (this.containsPoint(x, y) && this.onClick) {
                this.onClick();
            }
        }
    }
}

// ============================================================================
// Plugin UI Definition
// ============================================================================

/**
 * Create the plugin UI
 * This function works identically on native MGFX and browser
 */
function createPluginUI(width, height) {
    const controls = [];
    const params = { gain: 0.75, pan: 0.5, delay: 0.3, feedback: 0.4 };

    // Title will be drawn in render
    const title = 'Cross-Platform Plugin';

    // Create knobs
    const knobSize = 60;
    const knobY = 50;
    const knobSpacing = 80;
    let knobX = 30;

    controls.push(new SimpleKnob(knobX, knobY, knobSize, {
        value: params.gain,
        label: 'Gain',
        color: '#5c9ce6',
        onChange: (v) => { params.gain = v; console.log('Gain:', v); }
    }));
    knobX += knobSpacing;

    controls.push(new SimpleKnob(knobX, knobY, knobSize, {
        value: params.pan,
        label: 'Pan',
        color: '#66bb6a',
        bipolar: true,
        onChange: (v) => { params.pan = v; console.log('Pan:', v); }
    }));
    knobX += knobSpacing;

    controls.push(new SimpleKnob(knobX, knobY, knobSize, {
        value: params.delay,
        label: 'Delay',
        color: '#ffb74d',
        onChange: (v) => { params.delay = v; console.log('Delay:', v); }
    }));
    knobX += knobSpacing;

    controls.push(new SimpleKnob(knobX, knobY, knobSize, {
        value: params.feedback,
        label: 'Feedback',
        color: '#ef5350',
        onChange: (v) => { params.feedback = v; console.log('Feedback:', v); }
    }));

    // Create buttons
    controls.push(new SimpleButton(30, 150, 70, 28, 'Bypass', {
        onClick: () => console.log('Bypass toggled')
    }));

    controls.push(new SimpleButton(110, 150, 70, 28, 'Reset', {
        color: '#ef5350',
        onClick: () => {
            controls.forEach(c => {
                if (c instanceof SimpleKnob) c.resetToDefault();
            });
        }
    }));

    return {
        title,
        controls,
        params,

        draw(ctx) {
            // Background
            ctx.fillStyle = '#1a1a1a';
            ctx.fillRect(0, 0, width, height);

            // Title
            ctx.fillStyle = '#5c9ce6';
            ctx.font = 'bold 16px sans-serif';
            ctx.textAlign = 'left';
            ctx.textBaseline = 'top';
            ctx.fillText(this.title, 20, 15);

            // Platform indicator
            ctx.fillStyle = '#666';
            ctx.font = '10px monospace';
            ctx.textAlign = 'right';
            ctx.fillText(isNative ? 'Native MGFX' : 'Browser', width - 10, 10);

            // Draw all controls
            for (const control of this.controls) {
                control.draw(ctx);
            }

            // Parameter values
            ctx.fillStyle = '#666';
            ctx.font = '10px monospace';
            ctx.textAlign = 'left';
            ctx.textBaseline = 'bottom';
            const paramStr = Object.entries(this.params)
                .map(([k, v]) => `${k}:${(v * 100).toFixed(0)}%`)
                .join('  ');
            ctx.fillText(paramStr, 10, height - 5);
        },

        handleMouseDown(x, y) {
            for (const control of this.controls) {
                if (control.onMouseDown && control.onMouseDown(x, y)) {
                    return control;
                }
            }
            return null;
        },

        handleMouseDrag(control, x, y, modifiers) {
            if (control && control.onMouseDrag) {
                control.onMouseDrag(x, y, modifiers);
            }
        },

        handleMouseUp(control, x, y) {
            if (control && control.onMouseUp) {
                control.onMouseUp(x, y);
            }
        },

        handleDoubleClick(x, y) {
            for (const control of this.controls) {
                if (control.containsPoint && control.containsPoint(x, y)) {
                    if (control.resetToDefault) {
                        control.resetToDefault();
                    }
                    return true;
                }
            }
            return false;
        }
    };
}

// ============================================================================
// Platform-Specific Bootstrap
// ============================================================================

if (isBrowser) {
    // Browser bootstrap - export for use in HTML
    window.createPluginUI = createPluginUI;
    window.SimpleKnob = SimpleKnob;
    window.SimpleButton = SimpleButton;
    window.Platform = Platform;

    console.log('Cross-platform UI module loaded (browser mode)');
} else if (isNative) {
    // Native MGFX bootstrap
    const width = ctx.canvas.width;
    const height = ctx.canvas.height;
    const ui = createPluginUI(width, height);

    let capturedControl = null;

    canvas.addEventListener('mousedown', (e) => {
        capturedControl = ui.handleMouseDown(e.clientX, e.clientY);
    });

    canvas.addEventListener('mousemove', (e) => {
        if (capturedControl) {
            ui.handleMouseDrag(capturedControl, e.clientX, e.clientY, {
                shift: e.shiftKey,
                ctrl: e.ctrlKey
            });
        }
    });

    canvas.addEventListener('mouseup', (e) => {
        if (capturedControl) {
            ui.handleMouseUp(capturedControl, e.clientX, e.clientY);
            capturedControl = null;
        }
    });

    canvas.addEventListener('dblclick', (e) => {
        ui.handleDoubleClick(e.clientX, e.clientY);
    });

    function render(timestamp) {
        ui.draw(ctx);
        requestAnimationFrame(render);
    }

    requestAnimationFrame(render);
    console.log('Cross-platform UI running (native mode)');
}
