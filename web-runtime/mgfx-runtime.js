/**
 * MGFX Browser Runtime
 *
 * A pure JavaScript implementation of the MGFX Canvas 2D API and widget system.
 * Allows MGFX JavaScript UIs to run in web browsers without WebAssembly.
 *
 * Compatible with WClap web plugin format.
 */

(function(global) {
    'use strict';

    // ============================================================================
    // Resource Manager
    // ============================================================================

    const Resources = {
        basePath: './resources/',
        cache: new Map(),

        /**
         * Set the base path for resource loading
         * @param {string} path - Base URL or path (e.g., './resources/', 'https://cdn.example.com/assets/')
         */
        setBasePath(path) {
            this.basePath = path.endsWith('/') ? path : path + '/';
        },

        /**
         * Load an image, converting res:// paths to HTTP
         * @param {string} path - Resource path (res://images/knob.png or HTTP URL)
         * @returns {Promise<HTMLImageElement>}
         */
        async loadImage(path) {
            const url = this._resolveUrl(path);

            if (this.cache.has(url)) {
                return this.cache.get(url);
            }

            return new Promise((resolve, reject) => {
                const img = new Image();
                img.onload = () => {
                    this.cache.set(url, img);
                    resolve(img);
                };
                img.onerror = () => reject(new Error(`Failed to load image: ${url}`));
                img.src = url;
            });
        },

        /**
         * Load a text resource (shader, JSON, etc.)
         * @param {string} path - Resource path
         * @returns {Promise<string>}
         */
        async loadText(path) {
            const url = this._resolveUrl(path);
            const response = await fetch(url);
            if (!response.ok) {
                throw new Error(`Failed to load: ${url}`);
            }
            return response.text();
        },

        /**
         * Load JSON resource
         * @param {string} path - Resource path
         * @returns {Promise<object>}
         */
        async loadJSON(path) {
            const text = await this.loadText(path);
            return JSON.parse(text);
        },

        _resolveUrl(path) {
            if (path.startsWith('res://')) {
                return this.basePath + path.slice(6);
            }
            if (path.startsWith('http://') || path.startsWith('https://') || path.startsWith('data:')) {
                return path;
            }
            return this.basePath + path;
        },

        clearCache() {
            this.cache.clear();
        }
    };

    // ============================================================================
    // Image class (MGFX-compatible)
    // ============================================================================

    class MgfxImage {
        constructor(width, height) {
            this._img = new Image();
            if (width) this._img.width = width;
            if (height) this._img.height = height;
            this._complete = false;
            this._onload = null;
            this._onerror = null;

            this._img.onload = () => {
                this._complete = true;
                if (this._onload) this._onload();
            };
            this._img.onerror = (e) => {
                if (this._onerror) this._onerror(e);
            };
        }

        get src() { return this._img.src; }
        set src(value) {
            this._complete = false;
            this._img.src = Resources._resolveUrl(value);
        }

        get width() { return this._img.width; }
        get height() { return this._img.height; }
        get naturalWidth() { return this._img.naturalWidth; }
        get naturalHeight() { return this._img.naturalHeight; }
        get complete() { return this._complete && this._img.complete; }

        get onload() { return this._onload; }
        set onload(fn) { this._onload = fn; }

        get onerror() { return this._onerror; }
        set onerror(fn) { this._onerror = fn; }

        // For internal use - get the native image
        get _native() { return this._img; }
    }

    // ============================================================================
    // Theme System
    // ============================================================================

    const Theme = {
        _current: 'dark',

        themes: {
            dark: {
                background: '#1a1a1a',
                backgroundAlt: '#242424',
                surface: '#2d2d2d',
                surfaceAlt: '#383838',
                text: '#E8E8E8',
                textDim: '#9E9E9E',
                textDisabled: '#5C5C5C',
                accent: '#5C9CE6',
                accentAlt: '#9575CD',
                success: '#66BB6A',
                warning: '#FFB74D',
                error: '#EF5350',
                info: '#42A5F5',
                controlBg: '#333333',
                controlFg: '#5C9CE6',
                controlFrame: '#505050',
                controlHighlight: 'rgba(255,255,255,0.1)',
            },
            light: {
                background: '#F5F5F5',
                backgroundAlt: '#E8E8E8',
                surface: '#FFFFFF',
                surfaceAlt: '#FAFAFA',
                text: '#1a1a1a',
                textDim: '#666666',
                textDisabled: '#AAAAAA',
                accent: '#1976D2',
                accentAlt: '#7B1FA2',
                success: '#388E3C',
                warning: '#F57C00',
                error: '#D32F2F',
                info: '#1976D2',
                controlBg: '#E0E0E0',
                controlFg: '#1976D2',
                controlFrame: '#BDBDBD',
                controlHighlight: 'rgba(0,0,0,0.1)',
            }
        },

        get current() {
            return this.themes[this._current];
        },

        setTheme(name) {
            if (this.themes[name]) {
                this._current = name;
            }
        },

        // Convert hex to ARGB uint32
        hexToArgb(hex) {
            hex = hex.replace('#', '');
            if (hex.length === 3) {
                hex = hex[0] + hex[0] + hex[1] + hex[1] + hex[2] + hex[2];
            }
            if (hex.length === 6) {
                hex = 'FF' + hex;
            }
            return parseInt(hex, 16) >>> 0;
        },

        // Convert ARGB uint32 to CSS rgba
        argbToRgba(argb) {
            const a = ((argb >> 24) & 0xFF) / 255;
            const r = (argb >> 16) & 0xFF;
            const g = (argb >> 8) & 0xFF;
            const b = argb & 0xFF;
            return `rgba(${r},${g},${b},${a})`;
        }
    };

    // ============================================================================
    // Widget Base Classes
    // ============================================================================

    /**
     * Base widget class
     */
    class Widget {
        constructor(options = {}) {
            this.x = options.x || 0;
            this.y = options.y || 0;
            this.width = options.width || 100;
            this.height = options.height || 100;
            this.tag = options.tag || 0;
            this.name = options.name || '';
            this.hidden = options.hidden || false;
            this.disabled = options.disabled || false;
            this.parent = null;
            this.children = [];
            this._dirty = true;
            this._focused = false;
            this._captured = false;
        }

        get bounds() {
            return { x: this.x, y: this.y, width: this.width, height: this.height };
        }

        set bounds(b) {
            this.x = b.x !== undefined ? b.x : (b.left || 0);
            this.y = b.y !== undefined ? b.y : (b.top || 0);
            this.width = b.width || this.width;
            this.height = b.height || this.height;
            this.setDirty();
        }

        // Get absolute position (accounting for parent hierarchy)
        getAbsolutePosition() {
            let x = this.x;
            let y = this.y;
            let p = this.parent;
            while (p) {
                x += p.x;
                y += p.y;
                p = p.parent;
            }
            return { x, y };
        }

        // Check if point is inside widget
        containsPoint(px, py) {
            const abs = this.getAbsolutePosition();
            return px >= abs.x && px < abs.x + this.width &&
                   py >= abs.y && py < abs.y + this.height;
        }

        setDirty() {
            this._dirty = true;
            if (this.parent) {
                this.parent.setDirty();
            }
        }

        addChild(widget) {
            widget.parent = this;
            this.children.push(widget);
            this.setDirty();
            return widget;
        }

        removeChild(widget) {
            const idx = this.children.indexOf(widget);
            if (idx >= 0) {
                this.children.splice(idx, 1);
                widget.parent = null;
                this.setDirty();
            }
        }

        // Override in subclasses
        draw(ctx) {
            // Draw children
            for (const child of this.children) {
                if (!child.hidden) {
                    ctx.save();
                    ctx.translate(child.x, child.y);
                    child.draw(ctx);
                    ctx.restore();
                }
            }
            this._dirty = false;
        }

        // Event handlers - override in subclasses
        onMouseDown(x, y, button, modifiers) { return false; }
        onMouseUp(x, y, button, modifiers) { return false; }
        onMouseDrag(x, y, modifiers) { return false; }
        onMouseMove(x, y, modifiers) { return false; }
        onMouseWheel(x, y, deltaX, deltaY, modifiers) { return false; }
        onDoubleClick(x, y, modifiers) { return false; }
        onKeyDown(key, modifiers) { return false; }
        onKeyUp(key, modifiers) { return false; }
        onFocusGained() {}
        onFocusLost() {}
    }

    /**
     * Container widget for grouping
     */
    class Container extends Widget {
        constructor(options = {}) {
            super(options);
            this.layout = options.layout || 'manual'; // 'manual', 'flex-row', 'flex-column'
            this.gap = options.gap || 0;
            this.padding = options.padding || 0;
        }

        layoutChildren() {
            if (this.layout === 'manual') return;

            let offset = this.padding;
            const isRow = this.layout === 'flex-row';

            for (const child of this.children) {
                if (child.hidden) continue;

                if (isRow) {
                    child.x = offset;
                    child.y = this.padding;
                    offset += child.width + this.gap;
                } else {
                    child.x = this.padding;
                    child.y = offset;
                    offset += child.height + this.gap;
                }
            }
        }

        draw(ctx) {
            this.layoutChildren();
            super.draw(ctx);
        }
    }

    /**
     * Parameter-bound widget base class
     */
    class ParameterWidget extends Widget {
        constructor(options = {}) {
            super(options);
            this.value = options.value !== undefined ? options.value : 0.5;
            this.defaultValue = options.defaultValue !== undefined ? options.defaultValue : 0.5;
            this.paramIndex = options.paramIndex !== undefined ? options.paramIndex : -1;
            this.sensitivity = options.sensitivity || 200; // pixels for full range
            this.fineSensitivityMultiplier = options.fineSensitivityMultiplier || 0.1;
            this._onValueChange = options.onValueChange || null;
            this._lastY = 0;
            this._lastX = 0;
            this._dragging = false;
        }

        get onValueChange() { return this._onValueChange; }
        set onValueChange(fn) { this._onValueChange = fn; }

        setValue(v, notify = true) {
            const oldValue = this.value;
            this.value = Math.max(0, Math.min(1, v));
            if (this.value !== oldValue) {
                this.setDirty();
                if (notify && this._onValueChange) {
                    this._onValueChange(this.value, this);
                }
            }
        }

        resetToDefault() {
            this.setValue(this.defaultValue);
        }

        onDoubleClick(x, y, modifiers) {
            this.resetToDefault();
            return true;
        }
    }

    // ============================================================================
    // Vector Style
    // ============================================================================

    class VectorStyle {
        constructor(options = {}) {
            const t = Theme.current;
            this.bgColor = options.bgColor || t.controlBg;
            this.fgColor = options.fgColor || t.controlFg;
            this.frameColor = options.frameColor || t.controlFrame;
            this.textColor = options.textColor || t.text;
            this.trackColor = options.trackColor || t.surfaceAlt;
            this.highlightColor = options.highlightColor || t.accent;
            this.roundness = options.roundness !== undefined ? options.roundness : 4;
            this.frameThickness = options.frameThickness !== undefined ? options.frameThickness : 1;
            this.indicatorThickness = options.indicatorThickness !== undefined ? options.indicatorThickness : 2;
        }

        clone() {
            return new VectorStyle(this);
        }
    }

    // ============================================================================
    // Vector Knob
    // ============================================================================

    class VectorKnob extends ParameterWidget {
        constructor(options = {}) {
            super(options);
            this.style = options.style || new VectorStyle();
            this.mode = options.mode || 'vertical'; // 'vertical', 'rotary', 'horizontal'
            this.startAngle = options.startAngle !== undefined ? options.startAngle : -135;
            this.endAngle = options.endAngle !== undefined ? options.endAngle : 135;
            this.bipolar = options.bipolar || false;
            this.showValue = options.showValue !== undefined ? options.showValue : false;
            this.label = options.label || '';
        }

        draw(ctx) {
            const w = this.width;
            const h = this.height;
            const cx = w / 2;
            const cy = h / 2;
            const radius = Math.min(cx, cy) - 4;
            const style = this.style;

            // Background circle
            ctx.beginPath();
            ctx.arc(cx, cy, radius, 0, Math.PI * 2);
            ctx.fillStyle = style.bgColor;
            ctx.fill();

            // Track arc
            const trackRadius = radius - 4;
            const startRad = (this.startAngle - 90) * Math.PI / 180;
            const endRad = (this.endAngle - 90) * Math.PI / 180;

            ctx.beginPath();
            ctx.arc(cx, cy, trackRadius, startRad, endRad);
            ctx.strokeStyle = style.trackColor;
            ctx.lineWidth = 3;
            ctx.lineCap = 'round';
            ctx.stroke();

            // Value arc
            const valueAngle = this.startAngle + this.value * (this.endAngle - this.startAngle);
            const valueRad = (valueAngle - 90) * Math.PI / 180;

            let arcStart = startRad;
            let arcEnd = valueRad;

            if (this.bipolar) {
                const centerAngle = (this.startAngle + this.endAngle) / 2;
                const centerRad = (centerAngle - 90) * Math.PI / 180;
                if (this.value >= 0.5) {
                    arcStart = centerRad;
                    arcEnd = valueRad;
                } else {
                    arcStart = valueRad;
                    arcEnd = centerRad;
                }
            }

            ctx.beginPath();
            ctx.arc(cx, cy, trackRadius, arcStart, arcEnd);
            ctx.strokeStyle = style.fgColor;
            ctx.lineWidth = 3;
            ctx.lineCap = 'round';
            ctx.stroke();

            // Indicator line
            const indicatorRadius = radius - 10;
            const indicatorX = cx + Math.cos(valueRad) * indicatorRadius;
            const indicatorY = cy + Math.sin(valueRad) * indicatorRadius;

            ctx.beginPath();
            ctx.moveTo(cx, cy);
            ctx.lineTo(indicatorX, indicatorY);
            ctx.strokeStyle = style.fgColor;
            ctx.lineWidth = style.indicatorThickness;
            ctx.lineCap = 'round';
            ctx.stroke();

            // Center dot
            ctx.beginPath();
            ctx.arc(cx, cy, 3, 0, Math.PI * 2);
            ctx.fillStyle = style.fgColor;
            ctx.fill();

            // Frame
            if (style.frameThickness > 0) {
                ctx.beginPath();
                ctx.arc(cx, cy, radius, 0, Math.PI * 2);
                ctx.strokeStyle = style.frameColor;
                ctx.lineWidth = style.frameThickness;
                ctx.stroke();
            }

            // Label
            if (this.label) {
                ctx.fillStyle = style.textColor;
                ctx.font = '11px sans-serif';
                ctx.textAlign = 'center';
                ctx.textBaseline = 'top';
                ctx.fillText(this.label, cx, h - 14);
            }

            // Value display
            if (this.showValue) {
                ctx.fillStyle = style.textColor;
                ctx.font = '10px monospace';
                ctx.textAlign = 'center';
                ctx.textBaseline = 'middle';
                ctx.fillText((this.value * 100).toFixed(0) + '%', cx, cy);
            }

            super.draw(ctx);
        }

        onMouseDown(x, y, button, modifiers) {
            if (this.disabled) return false;
            this._lastY = y;
            this._lastX = x;
            this._dragging = true;
            return true;
        }

        onMouseDrag(x, y, modifiers) {
            if (!this._dragging || this.disabled) return false;

            let delta;
            if (this.mode === 'horizontal') {
                delta = (x - this._lastX) / this.sensitivity;
            } else if (this.mode === 'rotary') {
                // Calculate angle from center
                const cx = this.width / 2;
                const cy = this.height / 2;
                const angle = Math.atan2(y - cy, x - cx) * 180 / Math.PI + 90;
                const normalizedAngle = ((angle % 360) + 360) % 360;
                const range = this.endAngle - this.startAngle;
                const adjustedAngle = normalizedAngle - (this.startAngle + 180);
                delta = adjustedAngle / range - this.value;
            } else {
                // Vertical mode (default)
                delta = -(y - this._lastY) / this.sensitivity;
            }

            // Fine control with shift
            if (modifiers && modifiers.shift) {
                delta *= this.fineSensitivityMultiplier;
            }

            this.setValue(this.value + delta);
            this._lastY = y;
            this._lastX = x;
            return true;
        }

        onMouseUp(x, y, button, modifiers) {
            this._dragging = false;
            return true;
        }

        onMouseWheel(x, y, deltaX, deltaY, modifiers) {
            if (this.disabled) return false;
            let delta = -deltaY / 1000;
            if (modifiers && modifiers.shift) {
                delta *= this.fineSensitivityMultiplier;
            }
            this.setValue(this.value + delta);
            return true;
        }
    }

    // ============================================================================
    // Vector Slider
    // ============================================================================

    class VectorSlider extends ParameterWidget {
        constructor(options = {}) {
            super(options);
            this.style = options.style || new VectorStyle();
            this.orientation = options.orientation || 'vertical'; // 'vertical', 'horizontal'
            this.bipolar = options.bipolar || false;
            this.showValue = options.showValue !== undefined ? options.showValue : false;
            this.label = options.label || '';
            this.handleSize = options.handleSize || 20;
        }

        draw(ctx) {
            const w = this.width;
            const h = this.height;
            const style = this.style;
            const isVertical = this.orientation === 'vertical';

            const trackPadding = 4;
            const trackWidth = isVertical ? w - trackPadding * 2 : w - trackPadding * 2;
            const trackHeight = isVertical ? h - trackPadding * 2 - this.handleSize : h - trackPadding * 2;
            const trackX = trackPadding;
            const trackY = trackPadding + (isVertical ? this.handleSize / 2 : 0);

            // Track background
            ctx.fillStyle = style.trackColor;
            if (isVertical) {
                this._roundRect(ctx, trackX, trackY, trackWidth, trackHeight, style.roundness);
            } else {
                this._roundRect(ctx, trackX, trackY, trackWidth, trackHeight, style.roundness);
            }
            ctx.fill();

            // Value fill
            ctx.fillStyle = style.fgColor;
            if (isVertical) {
                const fillHeight = trackHeight * this.value;
                const fillY = trackY + trackHeight - fillHeight;
                if (this.bipolar) {
                    const centerY = trackY + trackHeight / 2;
                    if (this.value >= 0.5) {
                        this._roundRect(ctx, trackX, centerY - (this.value - 0.5) * trackHeight,
                                       trackWidth, (this.value - 0.5) * trackHeight, style.roundness);
                    } else {
                        this._roundRect(ctx, trackX, centerY,
                                       trackWidth, (0.5 - this.value) * trackHeight, style.roundness);
                    }
                } else {
                    this._roundRect(ctx, trackX, fillY, trackWidth, fillHeight, style.roundness);
                }
            } else {
                const fillWidth = trackWidth * this.value;
                if (this.bipolar) {
                    const centerX = trackX + trackWidth / 2;
                    if (this.value >= 0.5) {
                        this._roundRect(ctx, centerX, trackY,
                                       (this.value - 0.5) * trackWidth, trackHeight, style.roundness);
                    } else {
                        this._roundRect(ctx, trackX + this.value * trackWidth, trackY,
                                       (0.5 - this.value) * trackWidth, trackHeight, style.roundness);
                    }
                } else {
                    this._roundRect(ctx, trackX, trackY, fillWidth, trackHeight, style.roundness);
                }
            }
            ctx.fill();

            // Handle
            let handleX, handleY;
            if (isVertical) {
                handleX = w / 2;
                handleY = trackY + trackHeight * (1 - this.value);
            } else {
                handleX = trackX + trackWidth * this.value;
                handleY = h / 2;
            }

            ctx.beginPath();
            ctx.arc(handleX, handleY, this.handleSize / 2 - 2, 0, Math.PI * 2);
            ctx.fillStyle = style.bgColor;
            ctx.fill();
            ctx.strokeStyle = style.frameColor;
            ctx.lineWidth = style.frameThickness;
            ctx.stroke();

            // Frame
            if (style.frameThickness > 0) {
                ctx.strokeStyle = style.frameColor;
                ctx.lineWidth = style.frameThickness;
                if (isVertical) {
                    this._roundRect(ctx, trackX, trackY, trackWidth, trackHeight, style.roundness);
                } else {
                    this._roundRect(ctx, trackX, trackY, trackWidth, trackHeight, style.roundness);
                }
                ctx.stroke();
            }

            super.draw(ctx);
        }

        _roundRect(ctx, x, y, w, h, r) {
            if (w < 0 || h < 0) return;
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

        onMouseDown(x, y, button, modifiers) {
            if (this.disabled) return false;
            this._updateValueFromPosition(x, y);
            this._dragging = true;
            return true;
        }

        onMouseDrag(x, y, modifiers) {
            if (!this._dragging || this.disabled) return false;
            this._updateValueFromPosition(x, y);
            return true;
        }

        onMouseUp(x, y, button, modifiers) {
            this._dragging = false;
            return true;
        }

        _updateValueFromPosition(x, y) {
            const isVertical = this.orientation === 'vertical';
            const trackPadding = 4;

            if (isVertical) {
                const trackHeight = this.height - trackPadding * 2 - this.handleSize;
                const trackY = trackPadding + this.handleSize / 2;
                const relY = Math.max(0, Math.min(trackHeight, y - trackY));
                this.setValue(1 - relY / trackHeight);
            } else {
                const trackWidth = this.width - trackPadding * 2;
                const trackX = trackPadding;
                const relX = Math.max(0, Math.min(trackWidth, x - trackX));
                this.setValue(relX / trackWidth);
            }
        }

        onMouseWheel(x, y, deltaX, deltaY, modifiers) {
            if (this.disabled) return false;
            let delta = -deltaY / 1000;
            if (modifiers && modifiers.shift) {
                delta *= this.fineSensitivityMultiplier;
            }
            this.setValue(this.value + delta);
            return true;
        }
    }

    // ============================================================================
    // Vector Button
    // ============================================================================

    class VectorButton extends Widget {
        constructor(options = {}) {
            super(options);
            this.style = options.style || new VectorStyle();
            this.label = options.label || 'Button';
            this.pressed = false;
            this._onClick = options.onClick || null;
        }

        get onClick() { return this._onClick; }
        set onClick(fn) { this._onClick = fn; }

        draw(ctx) {
            const w = this.width;
            const h = this.height;
            const style = this.style;

            // Background
            ctx.fillStyle = this.pressed ? style.fgColor : style.bgColor;
            this._roundRect(ctx, 0, 0, w, h, style.roundness);
            ctx.fill();

            // Frame
            if (style.frameThickness > 0) {
                ctx.strokeStyle = style.frameColor;
                ctx.lineWidth = style.frameThickness;
                this._roundRect(ctx, 0, 0, w, h, style.roundness);
                ctx.stroke();
            }

            // Label
            ctx.fillStyle = this.pressed ? style.bgColor : style.textColor;
            ctx.font = '12px sans-serif';
            ctx.textAlign = 'center';
            ctx.textBaseline = 'middle';
            ctx.fillText(this.label, w / 2, h / 2);

            super.draw(ctx);
        }

        _roundRect(ctx, x, y, w, h, r) {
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

        onMouseDown(x, y, button, modifiers) {
            if (this.disabled) return false;
            this.pressed = true;
            this.setDirty();
            return true;
        }

        onMouseUp(x, y, button, modifiers) {
            if (this.pressed) {
                this.pressed = false;
                this.setDirty();
                if (this._onClick && this.containsPoint(x + this.x, y + this.y)) {
                    this._onClick(this);
                }
            }
            return true;
        }
    }

    // ============================================================================
    // Vector Switch (Toggle)
    // ============================================================================

    class VectorSwitch extends ParameterWidget {
        constructor(options = {}) {
            super(options);
            this.style = options.style || new VectorStyle();
            this.numStates = options.numStates || 2;
            this.labels = options.labels || null; // ['Off', 'On'] or null for no labels
        }

        get state() {
            return Math.round(this.value * (this.numStates - 1));
        }

        set state(s) {
            this.setValue(s / (this.numStates - 1));
        }

        draw(ctx) {
            const w = this.width;
            const h = this.height;
            const style = this.style;
            const isOn = this.value >= 0.5;

            // Background
            ctx.fillStyle = style.bgColor;
            this._roundRect(ctx, 0, 0, w, h, h / 2);
            ctx.fill();

            // Track
            const trackPadding = 3;
            ctx.fillStyle = isOn ? style.fgColor : style.trackColor;
            this._roundRect(ctx, trackPadding, trackPadding,
                           w - trackPadding * 2, h - trackPadding * 2, (h - trackPadding * 2) / 2);
            ctx.fill();

            // Handle
            const handleRadius = (h - trackPadding * 2) / 2 - 2;
            const handleX = isOn ? w - trackPadding - handleRadius - 2 : trackPadding + handleRadius + 2;
            const handleY = h / 2;

            ctx.beginPath();
            ctx.arc(handleX, handleY, handleRadius, 0, Math.PI * 2);
            ctx.fillStyle = '#FFFFFF';
            ctx.fill();

            // Frame
            if (style.frameThickness > 0) {
                ctx.strokeStyle = style.frameColor;
                ctx.lineWidth = style.frameThickness;
                this._roundRect(ctx, 0, 0, w, h, h / 2);
                ctx.stroke();
            }

            super.draw(ctx);
        }

        _roundRect(ctx, x, y, w, h, r) {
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

        onMouseDown(x, y, button, modifiers) {
            if (this.disabled) return false;
            // Toggle between states
            const nextState = (this.state + 1) % this.numStates;
            this.state = nextState;
            return true;
        }
    }

    // ============================================================================
    // Vector Label
    // ============================================================================

    class VectorLabel extends Widget {
        constructor(options = {}) {
            super(options);
            this.style = options.style || new VectorStyle();
            this.text = options.text || '';
            this.fontSize = options.fontSize || 12;
            this.fontFamily = options.fontFamily || 'sans-serif';
            this.fontWeight = options.fontWeight || 'normal';
            this.textAlign = options.textAlign || 'left'; // 'left', 'center', 'right'
            this.textBaseline = options.textBaseline || 'top';
        }

        draw(ctx) {
            const style = this.style;

            ctx.fillStyle = style.textColor;
            ctx.font = `${this.fontWeight} ${this.fontSize}px ${this.fontFamily}`;
            ctx.textAlign = this.textAlign;
            ctx.textBaseline = this.textBaseline;

            let x = 0;
            if (this.textAlign === 'center') x = this.width / 2;
            else if (this.textAlign === 'right') x = this.width;

            let y = 0;
            if (this.textBaseline === 'middle') y = this.height / 2;
            else if (this.textBaseline === 'bottom') y = this.height;

            ctx.fillText(this.text, x, y);

            super.draw(ctx);
        }
    }

    // ============================================================================
    // Bitmap Knob (Sprite-based)
    // ============================================================================

    class BitmapKnob extends ParameterWidget {
        constructor(options = {}) {
            super(options);
            this.image = null;
            this.frameCount = options.frameCount || 127;
            this.frameWidth = options.frameWidth || null; // Auto-detect from image
            this.frameHeight = options.frameHeight || null;
            this.orientation = options.orientation || 'vertical'; // sprite sheet orientation
            this._imageLoaded = false;
        }

        /**
         * Load the sprite sheet image
         * @param {string} path - Resource path to sprite sheet
         * @returns {Promise<void>}
         */
        async loadImage(path) {
            this.image = await Resources.loadImage(path);
            this._imageLoaded = true;

            // Auto-detect frame dimensions
            if (this.orientation === 'vertical') {
                this.frameWidth = this.frameWidth || this.image.naturalWidth;
                this.frameHeight = this.frameHeight || Math.floor(this.image.naturalHeight / this.frameCount);
            } else {
                this.frameWidth = this.frameWidth || Math.floor(this.image.naturalWidth / this.frameCount);
                this.frameHeight = this.frameHeight || this.image.naturalHeight;
            }

            // Update widget size to match frame
            if (!this.width || this.width === 100) this.width = this.frameWidth;
            if (!this.height || this.height === 100) this.height = this.frameHeight;

            this.setDirty();
        }

        draw(ctx) {
            if (!this._imageLoaded || !this.image) {
                // Draw placeholder
                ctx.fillStyle = '#333';
                ctx.fillRect(0, 0, this.width, this.height);
                ctx.strokeStyle = '#666';
                ctx.strokeRect(0, 0, this.width, this.height);
                ctx.fillStyle = '#888';
                ctx.font = '10px sans-serif';
                ctx.textAlign = 'center';
                ctx.textBaseline = 'middle';
                ctx.fillText('Loading...', this.width / 2, this.height / 2);
                super.draw(ctx);
                return;
            }

            const frame = Math.floor(this.value * (this.frameCount - 1));

            let srcX, srcY;
            if (this.orientation === 'vertical') {
                srcX = 0;
                srcY = frame * this.frameHeight;
            } else {
                srcX = frame * this.frameWidth;
                srcY = 0;
            }

            ctx.drawImage(
                this.image,
                srcX, srcY, this.frameWidth, this.frameHeight,
                0, 0, this.width, this.height
            );

            super.draw(ctx);
        }

        onMouseDown(x, y, button, modifiers) {
            if (this.disabled) return false;
            this._lastY = y;
            this._lastX = x;
            this._dragging = true;
            return true;
        }

        onMouseDrag(x, y, modifiers) {
            if (!this._dragging || this.disabled) return false;

            let delta = -(y - this._lastY) / this.sensitivity;

            if (modifiers && modifiers.shift) {
                delta *= this.fineSensitivityMultiplier;
            }

            this.setValue(this.value + delta);
            this._lastY = y;
            this._lastX = x;
            return true;
        }

        onMouseUp(x, y, button, modifiers) {
            this._dragging = false;
            return true;
        }

        onMouseWheel(x, y, deltaX, deltaY, modifiers) {
            if (this.disabled) return false;
            let delta = -deltaY / 1000;
            if (modifiers && modifiers.shift) {
                delta *= this.fineSensitivityMultiplier;
            }
            this.setValue(this.value + delta);
            return true;
        }
    }

    // ============================================================================
    // MGFX Application
    // ============================================================================

    class MgfxApp {
        constructor(canvasOrId, options = {}) {
            // Get canvas element
            if (typeof canvasOrId === 'string') {
                this.canvas = document.getElementById(canvasOrId);
            } else {
                this.canvas = canvasOrId;
            }

            if (!this.canvas) {
                throw new Error('Canvas element not found');
            }

            this.ctx = this.canvas.getContext('2d');
            this.root = new Container({
                width: this.canvas.width,
                height: this.canvas.height
            });

            this._running = false;
            this._capturedWidget = null;
            this._focusedWidget = null;
            this._lastTimestamp = 0;

            // User callbacks
            this._onRender = options.onRender || null;
            this._onInit = options.onInit || null;

            // Set up event listeners
            this._setupEvents();

            // Handle resize
            if (options.autoResize !== false) {
                this._setupResize();
            }
        }

        _setupEvents() {
            const canvas = this.canvas;

            // Mouse events
            canvas.addEventListener('mousedown', (e) => this._handleMouseDown(e));
            canvas.addEventListener('mouseup', (e) => this._handleMouseUp(e));
            canvas.addEventListener('mousemove', (e) => this._handleMouseMove(e));
            canvas.addEventListener('wheel', (e) => this._handleWheel(e), { passive: false });
            canvas.addEventListener('dblclick', (e) => this._handleDoubleClick(e));

            // Touch events (basic support)
            canvas.addEventListener('touchstart', (e) => this._handleTouchStart(e), { passive: false });
            canvas.addEventListener('touchend', (e) => this._handleTouchEnd(e));
            canvas.addEventListener('touchmove', (e) => this._handleTouchMove(e), { passive: false });

            // Keyboard events
            canvas.tabIndex = 0; // Make canvas focusable
            canvas.addEventListener('keydown', (e) => this._handleKeyDown(e));
            canvas.addEventListener('keyup', (e) => this._handleKeyUp(e));

            // Prevent context menu
            canvas.addEventListener('contextmenu', (e) => e.preventDefault());
        }

        _setupResize() {
            const resizeObserver = new ResizeObserver(() => {
                const rect = this.canvas.getBoundingClientRect();
                const dpr = window.devicePixelRatio || 1;
                this.canvas.width = rect.width * dpr;
                this.canvas.height = rect.height * dpr;
                this.ctx.scale(dpr, dpr);
                this.root.width = rect.width;
                this.root.height = rect.height;
                this.root.setDirty();
            });
            resizeObserver.observe(this.canvas);
        }

        _getModifiers(e) {
            return {
                shift: e.shiftKey,
                ctrl: e.ctrlKey,
                alt: e.altKey,
                meta: e.metaKey
            };
        }

        _getCanvasPos(e) {
            const rect = this.canvas.getBoundingClientRect();
            return {
                x: e.clientX - rect.left,
                y: e.clientY - rect.top
            };
        }

        _findWidgetAt(widget, x, y) {
            if (widget.hidden || widget.disabled) return null;

            const abs = widget.getAbsolutePosition();
            if (x < abs.x || x >= abs.x + widget.width ||
                y < abs.y || y >= abs.y + widget.height) {
                return null;
            }

            // Check children in reverse order (top to bottom)
            for (let i = widget.children.length - 1; i >= 0; i--) {
                const child = widget.children[i];
                const found = this._findWidgetAt(child, x, y);
                if (found) return found;
            }

            return widget;
        }

        _handleMouseDown(e) {
            const pos = this._getCanvasPos(e);
            const mods = this._getModifiers(e);

            const widget = this._findWidgetAt(this.root, pos.x, pos.y);
            if (widget && widget !== this.root) {
                const localX = pos.x - widget.getAbsolutePosition().x;
                const localY = pos.y - widget.getAbsolutePosition().y;
                if (widget.onMouseDown(localX, localY, e.button, mods)) {
                    this._capturedWidget = widget;
                    this._focusedWidget = widget;
                }
            }
        }

        _handleMouseUp(e) {
            const pos = this._getCanvasPos(e);
            const mods = this._getModifiers(e);

            if (this._capturedWidget) {
                const localX = pos.x - this._capturedWidget.getAbsolutePosition().x;
                const localY = pos.y - this._capturedWidget.getAbsolutePosition().y;
                this._capturedWidget.onMouseUp(localX, localY, e.button, mods);
                this._capturedWidget = null;
            }
        }

        _handleMouseMove(e) {
            const pos = this._getCanvasPos(e);
            const mods = this._getModifiers(e);

            if (this._capturedWidget) {
                const localX = pos.x - this._capturedWidget.getAbsolutePosition().x;
                const localY = pos.y - this._capturedWidget.getAbsolutePosition().y;
                this._capturedWidget.onMouseDrag(localX, localY, mods);
            } else {
                const widget = this._findWidgetAt(this.root, pos.x, pos.y);
                if (widget && widget !== this.root) {
                    const localX = pos.x - widget.getAbsolutePosition().x;
                    const localY = pos.y - widget.getAbsolutePosition().y;
                    widget.onMouseMove(localX, localY, mods);
                }
            }
        }

        _handleWheel(e) {
            e.preventDefault();
            const pos = this._getCanvasPos(e);
            const mods = this._getModifiers(e);

            const widget = this._findWidgetAt(this.root, pos.x, pos.y);
            if (widget && widget !== this.root) {
                const localX = pos.x - widget.getAbsolutePosition().x;
                const localY = pos.y - widget.getAbsolutePosition().y;
                widget.onMouseWheel(localX, localY, e.deltaX, e.deltaY, mods);
            }
        }

        _handleDoubleClick(e) {
            const pos = this._getCanvasPos(e);
            const mods = this._getModifiers(e);

            const widget = this._findWidgetAt(this.root, pos.x, pos.y);
            if (widget && widget !== this.root) {
                const localX = pos.x - widget.getAbsolutePosition().x;
                const localY = pos.y - widget.getAbsolutePosition().y;
                widget.onDoubleClick(localX, localY, mods);
            }
        }

        // Touch event handlers
        _handleTouchStart(e) {
            e.preventDefault();
            if (e.touches.length === 1) {
                const touch = e.touches[0];
                const mouseEvent = { clientX: touch.clientX, clientY: touch.clientY, button: 0 };
                Object.assign(mouseEvent, this._getModifiers(e));
                this._handleMouseDown(mouseEvent);
            }
        }

        _handleTouchEnd(e) {
            const mouseEvent = { clientX: 0, clientY: 0, button: 0 };
            this._handleMouseUp(mouseEvent);
        }

        _handleTouchMove(e) {
            e.preventDefault();
            if (e.touches.length === 1) {
                const touch = e.touches[0];
                const mouseEvent = { clientX: touch.clientX, clientY: touch.clientY };
                Object.assign(mouseEvent, this._getModifiers(e));
                this._handleMouseMove(mouseEvent);
            }
        }

        _handleKeyDown(e) {
            if (this._focusedWidget) {
                const mods = this._getModifiers(e);
                if (this._focusedWidget.onKeyDown(e.key, mods)) {
                    e.preventDefault();
                }
            }
        }

        _handleKeyUp(e) {
            if (this._focusedWidget) {
                const mods = this._getModifiers(e);
                this._focusedWidget.onKeyUp(e.key, mods);
            }
        }

        // Render loop
        _render(timestamp) {
            if (!this._running) return;

            const dt = timestamp - this._lastTimestamp;
            this._lastTimestamp = timestamp;

            // Clear
            this.ctx.fillStyle = Theme.current.background;
            this.ctx.fillRect(0, 0, this.canvas.width, this.canvas.height);

            // User render callback (for custom drawing)
            if (this._onRender) {
                this._onRender(this.ctx, timestamp, dt);
            }

            // Draw widget tree
            this.root.draw(this.ctx);

            requestAnimationFrame((ts) => this._render(ts));
        }

        /**
         * Start the application
         */
        async start() {
            if (this._onInit) {
                await this._onInit(this);
            }
            this._running = true;
            this._lastTimestamp = performance.now();
            requestAnimationFrame((ts) => this._render(ts));
        }

        /**
         * Stop the application
         */
        stop() {
            this._running = false;
        }

        // Convenience methods for creating widgets
        createKnob(options) { return this.root.addChild(new VectorKnob(options)); }
        createSlider(options) { return this.root.addChild(new VectorSlider(options)); }
        createButton(options) { return this.root.addChild(new VectorButton(options)); }
        createSwitch(options) { return this.root.addChild(new VectorSwitch(options)); }
        createLabel(options) { return this.root.addChild(new VectorLabel(options)); }
        createContainer(options) { return this.root.addChild(new Container(options)); }
        createBitmapKnob(options) { return this.root.addChild(new BitmapKnob(options)); }
    }

    // ============================================================================
    // Console (for compatibility)
    // ============================================================================

    // Browser already has console, but ensure it exists
    if (typeof console === 'undefined') {
        global.console = {
            log: function() {},
            warn: function() {},
            error: function() {},
            info: function() {},
            debug: function() {}
        };
    }

    // ============================================================================
    // Export
    // ============================================================================

    const mgfx = {
        // Core
        Resources,
        Theme,
        MgfxApp,

        // Widgets
        Widget,
        Container,
        ParameterWidget,
        VectorStyle,
        VectorKnob,
        VectorSlider,
        VectorButton,
        VectorSwitch,
        VectorLabel,
        BitmapKnob,

        // Compatibility
        Image: MgfxImage,

        // Version
        version: '0.1.0',
        platform: 'browser'
    };

    // Export to global and as module
    global.mgfx = mgfx;

    if (typeof module !== 'undefined' && module.exports) {
        module.exports = mgfx;
    }

})(typeof window !== 'undefined' ? window : this);
