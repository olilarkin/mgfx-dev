// Browser interfaces used by p5.js. Only installed by --p5.
(() => {
    const host = window;
    // Most drawing in a frame targets the same surface. Bind it once and
    // switch only when using another buffer (e.g. createGraphics).
    let activeSurface;
    function withSurface(surface, callback) {
        const previous = activeSurface;
        activeSurface = surface;
        try { return _canvas_withSurface(surface, callback); }
        finally { activeSurface = previous; }
    }
    const listeners = new Map();
    const browser = globalThis;
    // p5 2.x canonicalizes its translation tags at library load. Keep this
    // limited fallback local to the library wrapper, not the sketch's Intl.
    browser.__p5Intl = browser.Intl ?? {
        getCanonicalLocales(locales = []) {
            const tags = typeof locales === 'string' ? [locales] : Array.from(locales);
            return [...new Set(tags.map(tag => String(tag).split('-').map((part, i) => {
                if (i && part.length === 2) return part.toUpperCase();
                if (i && part.length === 4) return part[0].toUpperCase() + part.slice(1).toLowerCase();
                return part.toLowerCase();
            }).join('-')))];
        }
    };
    const clock = performance;
    // Some engines supply a frozen performance object.
    if (Object.getOwnPropertyDescriptor(browser, 'performance')?.writable)
        browser.performance = { now: () => clock.now(), timeOrigin: clock.timeOrigin };
    // p5 2.x aborts its listener signal when a sketch is removed.
    function listen(callbacks, fn, signal) {
        if (signal?.aborted || callbacks.has(fn)) return;
        callbacks.add(fn);
        signal?.addEventListener('abort', () => callbacks.delete(fn));
    }
    Object.assign(browser, {
        window: browser, self: browser, console, Image, CanvasRenderingContext2D,
        location: { origin: 'null', href: 'file:///sketch.js', protocol: 'file:', pathname: '/sketch.js', search: '', hash: '' },
        screen: { width: host.width, height: host.height },
        requestAnimationFrame: fn => host.requestAnimationFrame(() => {
            const el = visibleCanvases()[0];
            const invoke = () => fn(performance.now());
            return el && !el.gl && el.width && el.height ? withSurface(el.surface, invoke) : invoke();
        }),
        cancelAnimationFrame: host.cancelAnimationFrame,
        addEventListener(type, fn, options) {
            if (!listeners.has(type)) {
                listeners.set(type, new Set());
                // p5 always listens for these, which would keep the sensors on
                if (type === 'devicemotion' || type === 'deviceorientation') return listeners.get(type).add(fn);
                host.addEventListener(type, e => {
                    if (type === 'keydown' || type === 'keyup') {
                        const codes = { ArrowLeft: 37, ArrowUp: 38, ArrowRight: 39, ArrowDown: 40,
                            Shift: 16, Control: 17, Alt: 18, Meta: 91, Delete: 46 };
                        e.which = e.keyCode = codes[e.key] ?? (/^[a-z]$/i.test(e.key)
                            ? e.key.toUpperCase().charCodeAt(0) : e.keyCode);
                    }
                    const canvases = visibleCanvases();
                    const target = e.clientY == null ? canvases[0] : canvases.find(el => {
                        const rect = el.getBoundingClientRect();
                        return e.clientY >= rect.top && e.clientY < rect.top + rect.height &&
                            e.clientX >= 0 && e.clientX < rect.width;
                    });
                    if (type === 'resize') {
                        // SDL can send logical and pixel-size notifications for one resize.
                        const w = host.width, h = host.height;
                        if (w <= 0 || h <= 0 || (w === nativeWidth && h === nativeHeight)) return;
                        nativeWidth = w;
                        nativeHeight = h;
                    }
                    if (target) target.dispatchEvent(e);
                    browser.dispatchEvent(e);
                    if (type === 'resize' && canvases.length === 1 && target) followWindow(target);
                    if (type === 'keydown' && e.key.length === 1 && !e.ctrlKey && !e.metaKey)
                        browser.dispatchEvent(new KeyboardEvent('keypress', { key: e.key, keyCode: e.key.charCodeAt(0) }));
                });
            }
            listen(listeners.get(type), fn, options?.signal);
        },
        removeEventListener(type, fn) { listeners.get(type)?.delete(fn); },
        dispatchEvent(e) {
            for (const fn of listeners.get(e.type) || []) fn.call(browser, e);
            return !e.defaultPrevented;
        },
        Event: class Event {
            constructor(type, props) { this.type = type; Object.assign(this, props); }
            preventDefault() { this.defaultPrevented = true; }
        }
    });

    Object.assign(browser, {
        DeviceMotionEvent: class DeviceMotionEvent extends Event {
            constructor(type, props) {
                super(type, props);
                this.acceleration = { x: null, y: null, z: null, ...props?.acceleration };
            }
        },
        DeviceOrientationEvent: class DeviceOrientationEvent extends Event {},
        MouseEvent: class MouseEvent extends Event {},
        WheelEvent: class WheelEvent extends Event {},
        KeyboardEvent: class KeyboardEvent extends Event {
            get which() { return this.keyCode || 0; }
        },
        TouchEvent: class TouchEvent extends Event {
            constructor(type, props) { super(type, { touches: [], changedTouches: [], ...props }); }
        },
        Touch: class Touch { constructor(props) { Object.assign(this, props); } },
        HTMLImageElement: Image
    });
    // The OpenType loader in p5 1.x uses XHR for binary font requests.
    browser.XMLHttpRequest = class XMLHttpRequest {
        addEventListener(type, fn) { this['on' + type] = fn; }
        open(method, url) { this.method = method; this.url = url; }
        async send() {
            try {
                const response = await fetch(this.url, { method: this.method });
                this.status = response.status;
                this.statusText = response.statusText;
                if (response.ok) this.response = this.responseType === 'arraybuffer'
                    ? await response.arrayBuffer() : await response.text();
                const bytes = this.response?.byteLength;
                if (bytes) this.onprogress?.({lengthComputable:true,loaded:bytes,total:bytes});
            } catch (error) {
                this.onerror?.(error);
                return;
            }
            this.onload?.();
        }
    };

    class Storage {
        getItem(key) { return Object.hasOwn(this, key) ? this[key] : null; }
        setItem(key, value) { Object.defineProperty(this, key, {
            value: String(value), enumerable: true, configurable: true, writable: true
        }); }
        removeItem(key) { delete this[key]; }
        clear() { for (const key of Object.keys(this)) delete this[key]; }
    }
    browser.localStorage = new Storage();
    navigator.userAgent = 'MGFX';
    navigator.language = 'en-US';
    navigator.languages = [navigator.language];
    class Element {
        constructor(tag) {
            this.tagName = this.nodeName = tag.toUpperCase();
            this.style = {};
            this.children = this.childNodes = [];
            // DOMStringMap stringifies assignments. p5 sets hidden to true
            // during setup, then tests for the string "true" to reveal it.
            this.dataset = new Proxy({}, {
                set: (target, key, value) => Reflect.set(target, key, String(value))
            });
            this.attributes = {};
            this.classList = new Set();
            this.classList.remove = this.classList.delete;
            this.classList.contains = this.classList.has;
            this.classList.toggle = k => this.classList.has(k) ? this.classList.delete(k) : this.classList.add(k);
        }
        appendChild(el) {
            if (this.tagName === 'STYLE' && typeof _font_register === 'function') {
                const face = /font-family:\s*([^;]+);\s*src:\s*url\(([^)]+)\)/.exec(el.textContent);
                if (face) _font_register(face[2], face[1]);
            }
            el.remove();
            el.parentNode = el.parentElement = this;
            this.children.push(el);
            return el;
        }
        removeChild(el) {
            const i = this.children.indexOf(el);
            if (i !== -1) this.children.splice(i, 1);
            el.parentNode = el.parentElement = null;
            return el;
        }
        remove() { this.parentNode?.removeChild(this); }
        // p5.describe(), describeElement() and textOutput() write fallback
        // markup into the canvas, then look up its headings and tables by ID.
        // Keep that subtree queryable without executing HTML or laying it out.
        get innerHTML() { return this._html ?? ''; }
        set innerHTML(value) {
            for (const child of this.children) child.parentNode = child.parentElement = null;
            this.children.length = 0;
            this._html = String(value);
            this._insertMarkup(this._html, 0);
        }
        insertAdjacentHTML(where, html) {
            if (where === 'beforeend' || where === 'afterbegin') {
                this._html = where === 'beforeend' ? this.innerHTML + html : html + this.innerHTML;
                this._insertMarkup(html, where === 'beforeend' ? this.children.length : 0);
            } else if (this.parentNode && (where === 'beforebegin' || where === 'afterend')) {
                const index = this.parentNode.children.indexOf(this);
                this.parentNode._insertMarkup(html, index + (where === 'afterend' ? 1 : 0));
            }
        }
        _insertMarkup(html, index) {
            const stack = [this];
            for (const [,close,tag,attrs] of html.matchAll(/<(\/?)([a-z][\w-]*)\b([^>]*)>/gi)) {
                if (close) {
                    if (stack.length > 1) stack.pop();
                    continue;
                }
                const parent = stack[stack.length - 1];
                const el = new Element(tag);
                for (const [,name,,value] of attrs.matchAll(/([\w-]+)\s*=\s*(["'])(.*?)\2/g))
                    el.setAttribute(name, value);
                el.parentNode = el.parentElement = parent;
                if (parent === this) parent.children.splice(index++, 0, el);
                else parent.children.push(el);
                if (!/^(br|hr|img|input|meta|link)$/i.test(tag) && !attrs.endsWith('/')) stack.push(el);
            }
        }
        get className() { return [...this.classList].join(' '); }
        set className(v) {
            this.classList.clear();
            for (const name of v.split(/\s+/)) if (name) this.classList.add(name);
        }
        setAttribute(k,v) {
            this.attributes[k] = String(v);
            if (k === 'class') this.className = v;
            else if (['id','width','height','src','value'].includes(k)) this[k] = v;
        }
        getAttribute(k) { return k === 'class' ? this.className : this.attributes[k] ?? null; }
        removeAttribute(k) { delete this.attributes[k]; }
        addEventListener(type, fn, options) {
            this.listeners ??= new Map();
            if (!this.listeners.has(type)) this.listeners.set(type, new Set());
            listen(this.listeners.get(type), fn, options?.signal);
        }
        removeEventListener(type, fn) { this.listeners?.get(type)?.delete(fn); }
        dispatchEvent(e) {
            e.target ??= this;
            for (const fn of this.listeners?.get(e.type) || []) fn.call(this, e);
            if (e.bubbles) return browser.dispatchEvent(e);
            return !e.defaultPrevented;
        }
        getBoundingClientRect() { return { left: 0, top: 0, width: this.scrollWidth, height: this.scrollHeight }; }
        get scrollWidth() { return parseFloat(this.style.width) || this.width; }
        get scrollHeight() { return parseFloat(this.style.height) || this.height; }
        querySelectorAll(selector) {
            return this.children.flatMap(el => {
                const matches = selector[0] === '#' ? el.id === selector.slice(1) : el.tagName === selector.toUpperCase();
                return [...(matches ? [el] : []), ...el.querySelectorAll(selector)];
            });
        }
        querySelector(s) { return this.querySelectorAll(s)[0] || null; }
    }

    class ImageData {
        constructor(width, height, buffer) {
            if (width instanceof Uint8ClampedArray) {
                this.data = width;
                this.width = height;
                this.height = buffer ?? width.length / (4 * height);
                return;
            }
            this.width = width;
            this.height = height;
            this.data = new Uint8ClampedArray(buffer || width * height * 4);
        }
    }

    // The accessible output helpers map shape positions through the canvas
    // transform and map the corners back into sketch coordinates.
    class DOMPoint {
        constructor(x = 0, y = 0) { this.x = x; this.y = y; }
        matrixTransform({a,b,c,d,e,f}) {
            return new DOMPoint(a*this.x + c*this.y + e, b*this.x + d*this.y + f);
        }
    }
    class DOMMatrix {
        constructor({a,b,c,d,e,f}) { Object.assign(this,{a,b,c,d,e,f}); }
        inverse() {
            const {a,b,c,d,e,f} = this;
            const det = a*d - b*c;
            return new DOMMatrix({a:d/det, b:-b/det, c:-c/det, d:a/det,
                e:(c*f-d*e)/det, f:(b*e-a*f)/det});
        }
    }
    Object.assign(browser, { DOMPoint, DOMPointReadOnly: DOMPoint, DOMMatrix });

    class Context extends CanvasRenderingContext2D {
        constructor(element) {
            super();
            this.element = element;
            this.stack = [];
        }
        get canvas() { return this.element; }
        getTransform() { return new DOMMatrix(_canvas_getTransform()); }
        save() {
            super.save();
            this.stack.push(Object.fromEntries(Object.entries(this).filter(([k]) => k.startsWith('_'))));
        }
        restore() {
            super.restore();
            if (this.stack.length) Object.assign(this, this.stack.pop());
        }
        drawImage(source, ...args) {
            if (source instanceof Canvas && source.gl) source.gl._present(...args);
            else if (source instanceof Canvas) _canvas_drawImage(source.surface, ...args);
            else super.drawImage(source, ...args);
        }
        createImageData(w,h) { return new ImageData(w,h); }
        getImageData(x,y,w,h) {
            const buffer = _canvas_pixels(x,y,w,h);
            if (!buffer) throw new RangeError('Invalid pixel dimensions');
            return new ImageData(w,h,buffer);
        }
        putImageData(img,x,y,...dirty) {
            _canvas_pixels(x,y,img.width,img.height,img.data.buffer,...dirty);
        }
    }

    // resizeCanvas enumerates the drawing state and reapplies it after resizing.
    for (const [key, desc] of Object.entries(Object.getOwnPropertyDescriptors(CanvasRenderingContext2D.prototype))) {
        if (!desc.set) continue;
        Object.defineProperty(Context.prototype, key, {
            ...desc, enumerable: true,
            get() {
                const value = desc.get.call(this);
                if (key !== 'fillStyle' && key !== 'strokeStyle') return value;
                const rgb = /^rgba\((\d+),(\d+),(\d+),1\)$/.exec(value);
                return rgb ? '#' + rgb.slice(1).map(v => Number(v).toString(16).padStart(2,'0')).join('') : value;
            }
        });
    }

    // Wrap the drawing methods once. Check the destination at call time so
    // even a method bound before resizeCanvas uses the new backing surface.
    class BoundContext extends Context {}
    for (const prototype of [Context.prototype, CanvasRenderingContext2D.prototype]) {
        for (const [key, desc] of Object.entries(Object.getOwnPropertyDescriptors(prototype))) {
            if (key === 'constructor' || Object.hasOwn(BoundContext.prototype, key)) continue;
            if (typeof desc.value === 'function') {
                const method = desc.value;
                desc.value = function(...args) {
                    const surface = this.element.surface;
                    if (surface === activeSurface) return method.apply(this, args);
                    return withSurface(surface, () => method.apply(this, args));
                };
            } else if (desc.set) {
                const set = desc.set;
                desc.set = function(value) {
                    const surface = this.element.surface;
                    if (surface === activeSurface) set.call(this, value);
                    else withSurface(surface, () => set.call(this, value));
                };
            }
            Object.defineProperty(BoundContext.prototype, key, desc);
        }
    }

    class Canvas extends Element {
        constructor() {
            super('canvas');
            this._width = 300;
            this._height = 150;
        }
        get width() { return this._width; }
        get height() { return this._height; }
        set width(v) { this._width = Math.trunc(v); this.reset(); }
        set height(v) { this._height = Math.trunc(v); this.reset(); }
        reset() {
            this._surface = null;
            if (this.context) Object.assign(this.context, new Context(this));
        }
        get surface() {
            this._surface ||= _canvas_createSurface(this.width, this.height);
            if (!this._surface) throw new RangeError('Invalid canvas dimensions');
            return this._surface;
        }
        getBoundingClientRect() {
            const rect = super.getBoundingClientRect();
            for (const el of visibleCanvases()) {
                if (el === this) return rect;
                rect.top += el.scrollHeight;
            }
            return super.getBoundingClientRect();
        }
        toDataURL() {
            if (!this.width || !this.height) return 'data:,';
            const {width, height, data} = this._pixels();
            return _canvas_pngURL(width, height, data.buffer);
        }
        _pixels() {
            if (this.gl) return this.gl._pixels();
            return this.getContext('2d').getImageData(0, 0, this.width, this.height);
        }
        getContext(type, options) {
            if (type !== '2d' && !this.context) {
                const gl = browser._createWebGL?.(this, type, options);
                if (gl) this.gl = gl;
                return gl ?? null;
            }
            if (type !== '2d' || this.gl) return null;
            return this.context ??= new BoundContext(this);
        }
    }

    const doc = new Element('html');
    Object.assign(browser, { Element, HTMLElement: Element, HTMLCanvasElement: Canvas, ImageData, document: doc });
    // p5 2.x reads the layout viewport at startup and again on resize.
    Object.defineProperties(doc, {
        clientWidth: { get: () => host.width },
        clientHeight: { get: () => host.height }
    });
    Object.assign(doc, {
        documentElement: doc, readyState: 'complete', location: browser.location,
        head: doc.appendChild(new Element('head')), body: doc.appendChild(new Element('body')),
        createTextNode: textContent => Object.assign(new Element('#text'), { textContent }),
        createElementNS: (_, tag) => doc.createElement(tag),
        createElement: tag => tag === 'canvas' ? new Canvas() : new Element(tag),
        getElementById: id => doc.querySelector('#' + id),
        getElementsByTagName: tag => doc.querySelectorAll(tag),
        hasFocus: () => true
    });

    // Stack visible canvases in document order. p5 attaches createGraphics
    // buffers to the document too, but hides them with display: none.
    function visibleCanvases() {
        return doc.querySelectorAll('canvas').filter(el => {
            if (!el.width || !el.height) return false;
            for (let node = el; node; node = node.parentNode) {
                if (node.hidden || node.style.display === 'none' || node.style.visibility === 'hidden') return false;
            }
            return true;
        });
    }

    // Both setup hooks receive the global or instance-mode sketch as this.
    // Only the main canvas follows the window, never createGraphics buffers.
    const owners = new WeakMap();
    let nativeWidth, nativeHeight, lastWidth, lastHeight, presentedCanvas;
    function followWindow(el) {
        const sketch = owners.get(el);
        if (!sketch || el !== presentedCanvas) return;
        // A custom windowResized handler has already had a chance to lay out
        // the sketch. Otherwise resize before the next draw, even in noLoop.
        if (typeof sketch.windowResized !== 'function' &&
            (el.scrollWidth !== nativeWidth || el.scrollHeight !== nativeHeight)) {
            sketch.resizeCanvas(nativeWidth, nativeHeight, sketch.isLooping());
        }
        // Never feed a resize caused by the window back into _window_setSize.
        lastWidth = el.scrollWidth;
        lastHeight = el.scrollHeight;
    }
    const usesAddonHooks = () => typeof p5.registerAddon === 'function';
    browser.__installP5Resize = () => {
        // Resolve website-root assets from the sketch's local assets directory.
        for (const name of ['loadImage','loadFont','loadSound','loadJSON','loadTable']) {
            const load = p5.prototype[name];
            if (load) p5.prototype[name] = function(url, ...args) {
                if (typeof url === 'string' && url.startsWith('/assets/')) url = url.slice(1);
                return load.call(this, url, ...args);
            };
        }
        function rememberCanvas() {
            if (this.canvas) owners.set(this.canvas, this);
        }
        if (usesAddonHooks()) {
            // The native host does not present HTML overlays.
            p5.loadingAnimation = false;
            p5.registerAddon((_, __, hooks) => {
                hooks.postsetup = rememberCanvas;
                // setAttributes can replace the main canvas after setup.
                hooks.postdraw = rememberCanvas;
            });
        } else {
            p5.Color.prototype.array ??= function() { return this._array.slice(); };
            p5.prototype.registerMethod('afterSetup', rememberCanvas);
            p5.prototype.registerMethod('post', rememberCanvas);
        }
    };

    // Newer global sketches await loaders in async setup(). p5 1.x starts
    // drawing immediately and returns placeholders, so bridge just that mode.
    function supportAsyncSetup() {
        const setup = browser.setup, draw = browser.draw;
        if (setup?.constructor?.name !== 'AsyncFunction') return;
        let ready = false;
        browser.setup = function() {
            for (const name of ['loadImage','loadFont','loadSound','loadJSON','loadTable']) {
                const load = browser[name];
                if (!load) continue;
                browser[name] = (url, ...args) => new Promise((resolve,reject) => {
                    const options = args.filter(v => typeof v !== 'function');
                    const [success, failure] = args.filter(v => typeof v === 'function');
                    if (name === 'loadTable' && options[0] === ',') options[0] = 'csv';
                    load(url, ...options, value => {
                        try { success?.(value); resolve(value); } catch (e) { reject(e); }
                    }, error => { reject(error); failure?.(error); });
                });
            }
            setup.call(this).then(() => {
                ready = true;
                if (draw && !browser.isLooping()) browser.redraw();
            }, error => console.error('Async setup failed', String(error), error?.stack));
        };
        if (draw) browser.draw = function() { if (ready) return draw.call(this); };
    }

    browser.__startP5 = lookup => {
        for (const name of [
            'preload','setup','draw','windowResized','mouseMoved','mouseDragged','mousePressed',
            'mouseReleased','mouseClicked','doubleClicked','mouseWheel','keyPressed','keyReleased',
            'keyTyped','touchStarted','touchMoved','touchEnded'
        ]) {
            try {
                const fn = lookup(name);
                if (typeof fn === 'function') browser[name] = fn;
            } catch (e) { if (!(e instanceof ReferenceError)) throw e; }
        }
        if (!p5.instance && (browser.setup || browser.draw)) {
            // 2.x awaits setup and its loaders natively.
            if (!usesAddonHooks()) supportAsyncSetup();
            new p5();
        }
        function sizeWindow(canvases) {
            let w = 0, h = 0;
            for (const el of canvases) {
                w = Math.max(w, el.scrollWidth);
                h += el.scrollHeight;
            }
            const single = canvases.length === 1 ? canvases[0] : null;
            if (single !== presentedCanvas || w !== lastWidth || h !== lastHeight) {
                presentedCanvas = single;
                lastWidth = w;
                lastHeight = h;
                if (w && h && (host.width !== w || host.height !== h)) _window_setSize(w, h, true);
            }
        }
        sizeWindow(visibleCanvases());
        function present() {
            const canvases = visibleCanvases();
            sizeWindow(canvases);
            let top = 0;
            for (const el of canvases) {
                if (el.gl) el.gl._present(0, top, el.scrollWidth, el.scrollHeight);
                else _canvas_drawImage(el.surface, 0, top, el.scrollWidth, el.scrollHeight);
                top += el.scrollHeight;
            }
            host.requestAnimationFrame(present);
        }
        host.requestAnimationFrame(present);
    };
})();
