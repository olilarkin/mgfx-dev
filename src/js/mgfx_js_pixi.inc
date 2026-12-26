R"JS(
// Native PixiJS 8 adapter. Imported only by scripts that import 'pixi.js'.
import {
    Application as PixiApplication, autoDetectRenderer as detectRenderer,
    Assets, BrowserAdapter, DOMAdapter, GpuLimitsSystem, ViewSystem, extensions,
    detectMp4, detectOgv, detectWebm, detectBasis, detectCompressed
} from 'pixi.js/dist/pixi.mjs';
export * from 'pixi.js/dist/pixi.mjs';

const screen = document.querySelector('canvas');
ViewSystem.defaultOptions.canvas = screen;

// The window is already a WebGPU surface. Avoid allocating an ANGLE context
// (and copying its pixels back each frame) unless WebGL is requested.
export class Application extends PixiApplication {
    init(options) {
        return super.init({preference: 'webgpu', ...options});
    }
}
export function autoDetectRenderer(options) {
    return detectRenderer({preference: 'webgpu', ...options});
}

class RasterContext extends CanvasRenderingContext2D {
    drawImage(image, ...args) {
        if (image instanceof RasterCanvas) _canvas_drawImage(image.surface, ...args);
        else super.drawImage(image, ...args);
    }
    createImageData(width, height) {
        return {width, height, data: new Uint8ClampedArray(width * height * 4)};
    }
    getImageData(x, y, width, height) {
        const buffer = _canvas_pixels(x, y, width, height);
        if (!buffer) throw new RangeError('Invalid PixiJS pixel region');
        return {width, height, data: new Uint8ClampedArray(buffer)};
    }
    putImageData(image, x, y) {
        _canvas_pixels(x, y, image.width, image.height, image.data.buffer);
    }
}

// Pixi measures text and paints glyphs on independent, reusable 2D canvases.
// Bind each operation to the canvas's current Skia surface, even after resize.
class RasterCanvas {
    constructor(width = 300, height = 150) {
        this.width = width;
        this.height = height;
    }
    get width() { return this._width; }
    get height() { return this._height; }
    set width(value) { this._width = value; this._surface = null; }
    set height(value) { this._height = value; this._surface = null; }
    get surface() {
        this._surface ??= _canvas_createSurface(this.width, this.height);
        if (!this._surface) throw new RangeError('Invalid PixiJS canvas size');
        return this._surface;
    }
    getContext(type, options) {
        // Pixi probes WebGL 1 before requesting WebGL 2. MGFX has a single
        // context, so the probe and renderer must use the same version.
        if (type === 'webgl' && (options?.stencil || gl)) {
            gl ??= screen.getContext('webgl2', options);
            return gl;
        }
        if (type !== '2d') return null;
        const canvas = this;
        return this.context ??= new Proxy(new RasterContext(), {
            get(target, key) {
                if (key === 'canvas') return canvas;
                if (key === 'imageSmoothingEnabled')
                    return _canvas_withSurface(canvas.surface, () => target[key]);
                const value = target[key];
                if (typeof value !== 'function') return value;
                return (...args) => _canvas_withSurface(canvas.surface, () => value.apply(target, args));
            },
            set(target, key, value) {
                if (key === 'font') value = value.replace(/["']/g, '');
                _canvas_withSurface(canvas.surface, () => { target[key] = value; });
                return true;
            }
        });
    }
    _pixels() { return this.getContext('2d').getImageData(0, 0, this.width, this.height); }
}

let gl;
DOMAdapter.set({
    ...BrowserAdapter,
    createCanvas: (width, height) => new RasterCanvas(width, height),
    getBaseUrl: () => 'res://',
    getWebGLRenderingContext: () => globalThis.WebGLRenderingContext
});

// No HTML video, worker decoder or optional compression features on this host.
extensions.remove(detectMp4, detectOgv, detectWebm, detectBasis, detectCompressed);
Assets.setPreferences({preferWorkers: false, preferCreateImageBitmap: !!navigator.gpu});

// The display-free CLI supplies a Skia canvas in place of the GPU surface.
// Pixi uses instanceof to decide whether to reuse a target or allocate one.
if (!navigator.gpu) {
    globalThis.HTMLCanvasElement = class HTMLCanvasElement {
        static [Symbol.hasInstance](value) { return value === screen || value instanceof RasterCanvas; }
    };
    document.body.contains = element => element === screen;
    screen.getContext('2d').drawImage = RasterContext.prototype.drawImage;
}

// MGFX does not expose WebGPU pipeline constants. Keep
// Pixi's source-baked shaders while still using the device's real limits.
class NativeLimits extends GpuLimitsSystem {
    _detectOverrideConstantsSupport() { this.supportsOverrideConstants = false; }
}
extensions.remove(GpuLimitsSystem);
extensions.add(NativeLimits);
)JS"
