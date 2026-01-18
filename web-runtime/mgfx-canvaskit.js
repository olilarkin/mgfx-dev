/**
 * MGFX CanvasKit Runtime
 *
 * Uses Skia's CanvasKit (WebAssembly) for full Skia feature parity,
 * including SkSL runtime shaders.
 *
 * Trade-offs vs pure Canvas 2D runtime:
 * - Pro: Full SkSL shader support
 * - Pro: Identical rendering to native MGFX
 * - Pro: Advanced features (path ops, image filters, paragraphs)
 * - Con: ~1-3MB WASM download (gzipped ~500KB-1MB)
 * - Con: Async initialization required
 *
 * For simple UIs without shaders, use mgfx-runtime.js instead.
 */

(function(global) {
    'use strict';

    // ============================================================================
    // CanvasKit Loader
    // ============================================================================

    let CanvasKit = null;
    let isInitialized = false;
    let initPromise = null;

    const CanvasKitLoader = {
        /**
         * CDN URLs for CanvasKit WASM
         * Using unpkg as primary, with Google's CDN as fallback
         */
        cdnUrls: [
            'https://unpkg.com/canvaskit-wasm@0.39.1/bin/canvaskit.wasm',
            'https://storage.googleapis.com/skia-cdn/canvaskit/0.39.1/canvaskit.wasm'
        ],

        /**
         * Initialize CanvasKit
         * @param {object} options - Configuration options
         * @param {string} options.wasmUrl - Custom WASM URL (optional)
         * @returns {Promise<CanvasKit>}
         */
        async init(options = {}) {
            if (isInitialized) {
                return CanvasKit;
            }

            if (initPromise) {
                return initPromise;
            }

            initPromise = this._doInit(options);
            return initPromise;
        },

        async _doInit(options) {
            // Load the CanvasKit JS module
            if (typeof CanvasKitInit === 'undefined') {
                await this._loadScript(
                    options.jsUrl || 'https://unpkg.com/canvaskit-wasm@0.39.1/bin/canvaskit.js'
                );
            }

            // Initialize with WASM
            const wasmUrl = options.wasmUrl || this.cdnUrls[0];

            try {
                CanvasKit = await CanvasKitInit({
                    locateFile: (file) => {
                        if (file.endsWith('.wasm')) {
                            return wasmUrl;
                        }
                        return file;
                    }
                });
                isInitialized = true;
                console.log('CanvasKit initialized successfully');
                return CanvasKit;
            } catch (err) {
                console.error('Failed to initialize CanvasKit:', err);
                throw err;
            }
        },

        _loadScript(url) {
            return new Promise((resolve, reject) => {
                const script = document.createElement('script');
                script.src = url;
                script.onload = resolve;
                script.onerror = () => reject(new Error(`Failed to load: ${url}`));
                document.head.appendChild(script);
            });
        },

        get CanvasKit() {
            return CanvasKit;
        },

        get isReady() {
            return isInitialized;
        }
    };

    // ============================================================================
    // Resource Manager (same as pure JS version)
    // ============================================================================

    const Resources = {
        basePath: './resources/',
        cache: new Map(),

        setBasePath(path) {
            this.basePath = path.endsWith('/') ? path : path + '/';
        },

        async loadImage(path) {
            const url = this._resolveUrl(path);

            if (this.cache.has(url)) {
                return this.cache.get(url);
            }

            // Fetch as ArrayBuffer for CanvasKit
            const response = await fetch(url);
            if (!response.ok) {
                throw new Error(`Failed to load image: ${url}`);
            }

            const data = await response.arrayBuffer();
            const skImage = CanvasKit.MakeImageFromEncoded(data);

            if (!skImage) {
                throw new Error(`Failed to decode image: ${url}`);
            }

            this.cache.set(url, skImage);
            return skImage;
        },

        async loadShader(path) {
            const url = this._resolveUrl(path);
            const response = await fetch(url);
            if (!response.ok) {
                throw new Error(`Failed to load shader: ${url}`);
            }
            return response.text();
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
            // Dispose Skia objects
            for (const [, obj] of this.cache) {
                if (obj && typeof obj.delete === 'function') {
                    obj.delete();
                }
            }
            this.cache.clear();
        }
    };

    // ============================================================================
    // RuntimeShader (SkSL Support)
    // ============================================================================

    /**
     * Runtime shader using SkSL
     * Compatible with MGFX native RuntimeShader API
     */
    class RuntimeShader {
        constructor(sksl, type = 'shader') {
            if (!CanvasKit) {
                throw new Error('CanvasKit not initialized. Call mgfxCK.init() first.');
            }

            this.sksl = sksl;
            this.type = type;
            this.effect = null;
            this.uniforms = new Map();
            this.uniformValues = null;
            this.childShaders = [];
            this._compile();
        }

        _compile() {
            this.effect = CanvasKit.RuntimeEffect.Make(this.sksl);

            if (!this.effect) {
                throw new Error('Failed to compile SkSL shader');
            }

            // Query uniform metadata
            const count = this.effect.getUniformCount();
            let floatOffset = 0;

            for (let i = 0; i < count; i++) {
                const uniform = this.effect.getUniform(i);
                this.uniforms.set(uniform.name, {
                    index: i,
                    offset: floatOffset,
                    columns: uniform.columns,
                    rows: uniform.rows,
                    count: uniform.columns * uniform.rows
                });
                floatOffset += uniform.columns * uniform.rows;
            }

            // Initialize uniform buffer
            this.uniformValues = new Float32Array(this.effect.getUniformFloatCount());
        }

        /**
         * Set a uniform value
         * @param {string} name - Uniform name
         * @param {...number} values - Values to set
         */
        setUniform(name, ...values) {
            const info = this.uniforms.get(name);
            if (!info) {
                console.warn(`Unknown uniform: ${name}`);
                return;
            }

            for (let i = 0; i < Math.min(values.length, info.count); i++) {
                this.uniformValues[info.offset + i] = values[i];
            }
        }

        /**
         * Set color uniform (convenience method)
         */
        setColor(name, r, g, b, a = 1.0) {
            this.setUniform(name, r, g, b, a);
        }

        /**
         * Set child shader (for shader composition)
         */
        setChildShader(index, shader) {
            this.childShaders[index] = shader;
        }

        /**
         * Get uniform metadata
         */
        getUniforms() {
            const result = [];
            for (const [name, info] of this.uniforms) {
                result.push({ name, ...info });
            }
            return result;
        }

        /**
         * Make a Skia shader object
         * @param {SkMatrix} [localMatrix] - Optional transform matrix
         * @returns {SkShader}
         */
        makeShader(localMatrix = null) {
            if (this.childShaders.length > 0) {
                return this.effect.makeShaderWithChildren(
                    this.uniformValues,
                    localMatrix !== null,
                    this.childShaders,
                    localMatrix
                );
            }
            return this.effect.makeShader(this.uniformValues, localMatrix);
        }

        /**
         * Create from file
         */
        static async fromFile(path, type = 'shader') {
            const sksl = await Resources.loadShader(path);
            return new RuntimeShader(sksl, type);
        }

        dispose() {
            if (this.effect) {
                this.effect.delete();
                this.effect = null;
            }
        }
    }

    // ============================================================================
    // Canvas2D API Wrapper (CanvasKit-backed)
    // ============================================================================

    /**
     * Canvas2D-like API backed by CanvasKit
     * Provides familiar HTML5 Canvas API while using Skia underneath
     */
    class SkiaCanvas {
        constructor(width, height, htmlCanvas = null) {
            if (!CanvasKit) {
                throw new Error('CanvasKit not initialized');
            }

            this.width = width;
            this.height = height;
            this.htmlCanvas = htmlCanvas;

            // Create Skia surface
            if (htmlCanvas) {
                this.surface = CanvasKit.MakeWebGLCanvasSurface(htmlCanvas);
                if (!this.surface) {
                    // Fallback to software rendering
                    this.surface = CanvasKit.MakeSWCanvasSurface(htmlCanvas);
                }
            } else {
                this.surface = CanvasKit.MakeSurface(width, height);
            }

            if (!this.surface) {
                throw new Error('Failed to create Skia surface');
            }

            this.skCanvas = this.surface.getCanvas();
            this._paint = new CanvasKit.Paint();
            this._path = new CanvasKit.Path();

            // State
            this._fillStyle = CanvasKit.BLACK;
            this._strokeStyle = CanvasKit.BLACK;
            this._lineWidth = 1;
            this._lineCap = CanvasKit.StrokeCap.Butt;
            this._lineJoin = CanvasKit.StrokeJoin.Miter;
            this._globalAlpha = 1.0;
            this._font = null;
            this._fontSize = 12;
            this._fontFamily = 'sans-serif';
            this._textAlign = 'left';
            this._textBaseline = 'alphabetic';

            // State stack
            this._stateStack = [];
        }

        // === State Management ===

        save() {
            this.skCanvas.save();
            this._stateStack.push({
                fillStyle: this._fillStyle,
                strokeStyle: this._strokeStyle,
                lineWidth: this._lineWidth,
                globalAlpha: this._globalAlpha
            });
        }

        restore() {
            this.skCanvas.restore();
            if (this._stateStack.length > 0) {
                const state = this._stateStack.pop();
                this._fillStyle = state.fillStyle;
                this._strokeStyle = state.strokeStyle;
                this._lineWidth = state.lineWidth;
                this._globalAlpha = state.globalAlpha;
            }
        }

        // === Transforms ===

        translate(x, y) {
            this.skCanvas.translate(x, y);
        }

        rotate(radians) {
            this.skCanvas.rotate(radians * 180 / Math.PI, 0, 0);
        }

        scale(x, y) {
            this.skCanvas.scale(x, y);
        }

        // === Style Properties ===

        get fillStyle() { return this._fillStyle; }
        set fillStyle(value) {
            this._fillStyle = this._parseColor(value);
        }

        get strokeStyle() { return this._strokeStyle; }
        set strokeStyle(value) {
            this._strokeStyle = this._parseColor(value);
        }

        get lineWidth() { return this._lineWidth; }
        set lineWidth(value) { this._lineWidth = value; }

        get globalAlpha() { return this._globalAlpha; }
        set globalAlpha(value) { this._globalAlpha = Math.max(0, Math.min(1, value)); }

        get font() { return `${this._fontSize}px ${this._fontFamily}`; }
        set font(value) {
            const match = value.match(/(\d+)px\s+(.+)/);
            if (match) {
                this._fontSize = parseInt(match[1]);
                this._fontFamily = match[2];
            }
        }

        get textAlign() { return this._textAlign; }
        set textAlign(value) { this._textAlign = value; }

        get textBaseline() { return this._textBaseline; }
        set textBaseline(value) { this._textBaseline = value; }

        // === Drawing ===

        clearRect(x, y, w, h) {
            this._paint.setStyle(CanvasKit.PaintStyle.Fill);
            this._paint.setColor(CanvasKit.TRANSPARENT);
            this._paint.setBlendMode(CanvasKit.BlendMode.Src);
            this.skCanvas.drawRect(CanvasKit.XYWHRect(x, y, w, h), this._paint);
            this._paint.setBlendMode(CanvasKit.BlendMode.SrcOver);
        }

        fillRect(x, y, w, h) {
            this._setupFill();
            this.skCanvas.drawRect(CanvasKit.XYWHRect(x, y, w, h), this._paint);
        }

        strokeRect(x, y, w, h) {
            this._setupStroke();
            this.skCanvas.drawRect(CanvasKit.XYWHRect(x, y, w, h), this._paint);
        }

        // === Path Operations ===

        beginPath() {
            this._path.reset();
        }

        closePath() {
            this._path.close();
        }

        moveTo(x, y) {
            this._path.moveTo(x, y);
        }

        lineTo(x, y) {
            this._path.lineTo(x, y);
        }

        arc(x, y, radius, startAngle, endAngle, counterclockwise = false) {
            const startDeg = startAngle * 180 / Math.PI;
            const endDeg = endAngle * 180 / Math.PI;
            let sweep = endDeg - startDeg;
            if (counterclockwise) {
                sweep = -sweep;
            }
            this._path.addArc(
                CanvasKit.XYWHRect(x - radius, y - radius, radius * 2, radius * 2),
                startDeg,
                sweep
            );
        }

        quadraticCurveTo(cpx, cpy, x, y) {
            this._path.quadTo(cpx, cpy, x, y);
        }

        bezierCurveTo(cp1x, cp1y, cp2x, cp2y, x, y) {
            this._path.cubicTo(cp1x, cp1y, cp2x, cp2y, x, y);
        }

        rect(x, y, w, h) {
            this._path.addRect(CanvasKit.XYWHRect(x, y, w, h));
        }

        fill() {
            this._setupFill();
            this.skCanvas.drawPath(this._path, this._paint);
        }

        stroke() {
            this._setupStroke();
            this.skCanvas.drawPath(this._path, this._paint);
        }

        clip() {
            this.skCanvas.clipPath(this._path, CanvasKit.ClipOp.Intersect, true);
        }

        // === Text ===

        fillText(text, x, y) {
            this._setupFill();
            const font = new CanvasKit.Font(null, this._fontSize);
            const blob = CanvasKit.TextBlob.MakeFromText(text, font);
            if (blob) {
                this.skCanvas.drawTextBlob(blob, x, y, this._paint);
                blob.delete();
            }
            font.delete();
        }

        strokeText(text, x, y) {
            this._setupStroke();
            const font = new CanvasKit.Font(null, this._fontSize);
            const blob = CanvasKit.TextBlob.MakeFromText(text, font);
            if (blob) {
                this.skCanvas.drawTextBlob(blob, x, y, this._paint);
                blob.delete();
            }
            font.delete();
        }

        measureText(text) {
            const font = new CanvasKit.Font(null, this._fontSize);
            const glyphs = font.getGlyphIDs(text);
            const widths = font.getGlyphWidths(glyphs);
            const width = widths.reduce((a, b) => a + b, 0);
            font.delete();
            return { width };
        }

        // === Images ===

        drawImage(image, ...args) {
            this._paint.setStyle(CanvasKit.PaintStyle.Fill);
            this._paint.setColor(CanvasKit.WHITE);
            this._applyAlpha();

            if (args.length === 2) {
                // drawImage(img, dx, dy)
                this.skCanvas.drawImage(image, args[0], args[1], this._paint);
            } else if (args.length === 4) {
                // drawImage(img, dx, dy, dw, dh)
                const [dx, dy, dw, dh] = args;
                const src = CanvasKit.XYWHRect(0, 0, image.width(), image.height());
                const dst = CanvasKit.XYWHRect(dx, dy, dw, dh);
                this.skCanvas.drawImageRect(image, src, dst, this._paint);
            } else if (args.length === 8) {
                // drawImage(img, sx, sy, sw, sh, dx, dy, dw, dh)
                const [sx, sy, sw, sh, dx, dy, dw, dh] = args;
                const src = CanvasKit.XYWHRect(sx, sy, sw, sh);
                const dst = CanvasKit.XYWHRect(dx, dy, dw, dh);
                this.skCanvas.drawImageRect(image, src, dst, this._paint);
            }
        }

        // === Shaders ===

        /**
         * Fill a rectangle with a RuntimeShader
         */
        fillRectWithShader(x, y, w, h, shader) {
            this._paint.setStyle(CanvasKit.PaintStyle.Fill);
            this._paint.setShader(shader.makeShader());
            this._applyAlpha();
            this.skCanvas.drawRect(CanvasKit.XYWHRect(x, y, w, h), this._paint);
            this._paint.setShader(null);
        }

        /**
         * Fill the entire canvas with a RuntimeShader
         */
        fillWithShader(shader) {
            this.fillRectWithShader(0, 0, this.width, this.height, shader);
        }

        // === Gradients ===

        createLinearGradient(x0, y0, x1, y1) {
            return new SkiaGradient('linear', { x0, y0, x1, y1 });
        }

        createRadialGradient(x0, y0, r0, x1, y1, r1) {
            return new SkiaGradient('radial', { x0, y0, r0, x1, y1, r1 });
        }

        // === Internal Helpers ===

        _parseColor(value) {
            if (typeof value === 'number') {
                return value;
            }
            if (typeof value !== 'string') {
                // Might be a gradient or pattern
                return value;
            }

            // Handle hex colors
            if (value.startsWith('#')) {
                let hex = value.slice(1);
                if (hex.length === 3) {
                    hex = hex[0] + hex[0] + hex[1] + hex[1] + hex[2] + hex[2];
                }
                if (hex.length === 6) {
                    hex = 'FF' + hex;
                }
                const r = parseInt(hex.slice(2, 4), 16) / 255;
                const g = parseInt(hex.slice(4, 6), 16) / 255;
                const b = parseInt(hex.slice(6, 8), 16) / 255;
                const a = parseInt(hex.slice(0, 2), 16) / 255;
                return CanvasKit.Color4f(r, g, b, a);
            }

            // Handle rgb/rgba
            const rgbMatch = value.match(/rgba?\((\d+),\s*(\d+),\s*(\d+)(?:,\s*([\d.]+))?\)/);
            if (rgbMatch) {
                const r = parseInt(rgbMatch[1]) / 255;
                const g = parseInt(rgbMatch[2]) / 255;
                const b = parseInt(rgbMatch[3]) / 255;
                const a = rgbMatch[4] ? parseFloat(rgbMatch[4]) : 1;
                return CanvasKit.Color4f(r, g, b, a);
            }

            // Named colors (basic set)
            const namedColors = {
                black: CanvasKit.BLACK,
                white: CanvasKit.WHITE,
                red: CanvasKit.RED,
                green: CanvasKit.GREEN,
                blue: CanvasKit.BLUE,
                transparent: CanvasKit.TRANSPARENT
            };

            return namedColors[value.toLowerCase()] || CanvasKit.BLACK;
        }

        _setupFill() {
            this._paint.setStyle(CanvasKit.PaintStyle.Fill);

            if (this._fillStyle instanceof SkiaGradient) {
                this._paint.setShader(this._fillStyle.makeShader());
            } else {
                this._paint.setShader(null);
                this._paint.setColor(this._fillStyle);
            }

            this._applyAlpha();
        }

        _setupStroke() {
            this._paint.setStyle(CanvasKit.PaintStyle.Stroke);
            this._paint.setStrokeWidth(this._lineWidth);
            this._paint.setStrokeCap(this._lineCap);
            this._paint.setStrokeJoin(this._lineJoin);

            if (this._strokeStyle instanceof SkiaGradient) {
                this._paint.setShader(this._strokeStyle.makeShader());
            } else {
                this._paint.setShader(null);
                this._paint.setColor(this._strokeStyle);
            }

            this._applyAlpha();
        }

        _applyAlpha() {
            if (this._globalAlpha < 1) {
                this._paint.setAlphaf(this._globalAlpha);
            } else {
                this._paint.setAlphaf(1);
            }
        }

        // === Lifecycle ===

        flush() {
            this.surface.flush();
        }

        dispose() {
            this._paint.delete();
            this._path.delete();
            this.surface.delete();
        }
    }

    // ============================================================================
    // Gradient Wrapper
    // ============================================================================

    class SkiaGradient {
        constructor(type, params) {
            this.type = type;
            this.params = params;
            this.stops = [];
        }

        addColorStop(offset, color) {
            this.stops.push({ offset, color });
        }

        makeShader() {
            // Sort stops by offset
            const sorted = [...this.stops].sort((a, b) => a.offset - b.offset);
            const colors = sorted.map(s => {
                if (typeof s.color === 'string') {
                    return parseColorToArray(s.color);
                }
                return s.color;
            });
            const positions = sorted.map(s => s.offset);

            if (this.type === 'linear') {
                return CanvasKit.Shader.MakeLinearGradient(
                    [this.params.x0, this.params.y0],
                    [this.params.x1, this.params.y1],
                    colors,
                    positions,
                    CanvasKit.TileMode.Clamp
                );
            } else {
                return CanvasKit.Shader.MakeTwoPointConicalGradient(
                    [this.params.x0, this.params.y0], this.params.r0,
                    [this.params.x1, this.params.y1], this.params.r1,
                    colors,
                    positions,
                    CanvasKit.TileMode.Clamp
                );
            }
        }
    }

    function parseColorToArray(value) {
        if (value.startsWith('#')) {
            let hex = value.slice(1);
            if (hex.length === 3) {
                hex = hex[0] + hex[0] + hex[1] + hex[1] + hex[2] + hex[2];
            }
            const r = parseInt(hex.slice(0, 2), 16) / 255;
            const g = parseInt(hex.slice(2, 4), 16) / 255;
            const b = parseInt(hex.slice(4, 6), 16) / 255;
            return CanvasKit.Color4f(r, g, b, 1);
        }
        return CanvasKit.BLACK;
    }

    // ============================================================================
    // Application Class
    // ============================================================================

    class MgfxCKApp {
        constructor(canvasOrId, options = {}) {
            if (typeof canvasOrId === 'string') {
                this.htmlCanvas = document.getElementById(canvasOrId);
            } else {
                this.htmlCanvas = canvasOrId;
            }

            if (!this.htmlCanvas) {
                throw new Error('Canvas element not found');
            }

            this.options = options;
            this.skiaCanvas = null;
            this._running = false;
            this._onRender = options.onRender || null;
            this._onInit = options.onInit || null;
        }

        async start() {
            // Ensure CanvasKit is initialized
            await CanvasKitLoader.init(this.options.canvasKit || {});

            // Create Skia canvas
            this.skiaCanvas = new SkiaCanvas(
                this.htmlCanvas.width,
                this.htmlCanvas.height,
                this.htmlCanvas
            );

            if (this._onInit) {
                await this._onInit(this, this.skiaCanvas);
            }

            this._running = true;
            this._render();
        }

        stop() {
            this._running = false;
        }

        _render() {
            if (!this._running) return;

            if (this._onRender) {
                this._onRender(this.skiaCanvas, performance.now());
            }

            this.skiaCanvas.flush();
            requestAnimationFrame(() => this._render());
        }

        dispose() {
            this.stop();
            if (this.skiaCanvas) {
                this.skiaCanvas.dispose();
            }
        }
    }

    // ============================================================================
    // Export
    // ============================================================================

    const mgfxCK = {
        // Core
        init: (options) => CanvasKitLoader.init(options),
        isReady: () => CanvasKitLoader.isReady,
        get CanvasKit() { return CanvasKit; },

        // Classes
        SkiaCanvas,
        RuntimeShader,
        MgfxCKApp,
        Resources,

        // Version info
        version: '0.1.0',
        platform: 'canvaskit'
    };

    global.mgfxCK = mgfxCK;

    if (typeof module !== 'undefined' && module.exports) {
        module.exports = mgfxCK;
    }

})(typeof window !== 'undefined' ? window : this);
