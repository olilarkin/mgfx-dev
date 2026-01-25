// document.js - Fake DOM shim for litegraph.js in MGFX
// Provides minimal document/window API that litegraph expects

(function(global) {
    'use strict';

    // Store reference to the main canvas (set by litegraph_mgfx.js)
    let _mainCanvas = null;
    let _canvasWidth = 800;
    let _canvasHeight = 600;

    // Set the main canvas (called from litegraph_mgfx.js)
    global.__setMainCanvas = function(canvas, width, height) {
        _mainCanvas = canvas;
        _canvasWidth = width;
        _canvasHeight = height;
    };

    // Fake element that does nothing
    function FakeElement(tagName) {
        this.tagName = tagName.toUpperCase();
        this.localName = tagName.toLowerCase();  // HTML element local name
        this.className = '';
        this.innerHTML = '';
        this.style = {};
        this.children = [];
        this.parentNode = null;
        this._eventListeners = {};
    }

    FakeElement.prototype.appendChild = function(child) {
        this.children.push(child);
        child.parentNode = this;
        return child;
    };

    FakeElement.prototype.removeChild = function(child) {
        const idx = this.children.indexOf(child);
        if (idx >= 0) {
            this.children.splice(idx, 1);
            child.parentNode = null;
        }
        return child;
    };

    FakeElement.prototype.addEventListener = function(type, listener, options) {
        if (!this._eventListeners[type]) {
            this._eventListeners[type] = [];
        }
        this._eventListeners[type].push(listener);
    };

    FakeElement.prototype.removeEventListener = function(type, listener, options) {
        if (this._eventListeners[type]) {
            const idx = this._eventListeners[type].indexOf(listener);
            if (idx >= 0) {
                this._eventListeners[type].splice(idx, 1);
            }
        }
    };

    FakeElement.prototype.getBoundingClientRect = function() {
        return {
            left: 0,
            top: 0,
            right: _canvasWidth,
            bottom: _canvasHeight,
            width: _canvasWidth,
            height: _canvasHeight,
            x: 0,
            y: 0
        };
    };

    FakeElement.prototype.focus = function() {};
    FakeElement.prototype.blur = function() {};

    FakeElement.prototype.setAttribute = function(name, value) {
        this[name] = value;
    };

    FakeElement.prototype.getAttribute = function(name) {
        return this[name];
    };

    // Fake canvas that delegates to the main canvas
    function FakeCanvas() {
        FakeElement.call(this, 'canvas');
        this.width = _canvasWidth;
        this.height = _canvasHeight;
    }

    FakeCanvas.prototype = Object.create(FakeElement.prototype);
    FakeCanvas.prototype.constructor = FakeCanvas;

    FakeCanvas.prototype.getContext = function(contextType) {
        if (_mainCanvas && contextType === '2d') {
            return _mainCanvas.getContext('2d');
        }
        // Return a minimal stub for other contexts
        return null;
    };

    FakeCanvas.prototype.getBoundingClientRect = function() {
        return {
            left: 0,
            top: 0,
            right: this.width,
            bottom: this.height,
            width: this.width,
            height: this.height,
            x: 0,
            y: 0
        };
    };

    FakeCanvas.prototype.toDataURL = function(type) {
        // Not supported in MGFX
        return '';
    };

    // Fake body
    const fakeBody = new FakeElement('body');
    fakeBody.clientWidth = _canvasWidth;
    fakeBody.clientHeight = _canvasHeight;
    Object.defineProperty(fakeBody, 'clientWidth', {
        get: function() { return _canvasWidth; }
    });
    Object.defineProperty(fakeBody, 'clientHeight', {
        get: function() { return _canvasHeight; }
    });

    // document shim
    global.document = {
        createElement: function(tagName) {
            if (tagName.toLowerCase() === 'canvas') {
                // Return the main canvas for litegraph
                const fakeCanvas = new FakeCanvas();
                // Update dimensions from global state
                fakeCanvas.width = _canvasWidth;
                fakeCanvas.height = _canvasHeight;
                return fakeCanvas;
            }
            return new FakeElement(tagName);
        },

        createEvent: function(type) {
            return {
                initCustomEvent: function(name, canBubble, cancelable, detail) {
                    this.type = name;
                    this.bubbles = canBubble;
                    this.cancelable = cancelable;
                    this.detail = detail;
                },
                srcElement: null
            };
        },

        body: fakeBody,
        documentElement: fakeBody,
        fullscreenElement: null,

        getElementById: function(id) {
            return null;
        },

        getElementsByClassName: function(className) {
            return [];
        },

        getElementsByTagName: function(tagName) {
            return [];
        },

        querySelector: function(selector) {
            return null;
        },

        querySelectorAll: function(selector) {
            return [];
        },

        addEventListener: function(type, listener, options) {
            fakeBody.addEventListener(type, listener, options);
        },

        removeEventListener: function(type, listener, options) {
            fakeBody.removeEventListener(type, listener, options);
        }
    };

    // window shim - ensure window has all the globals litegraph needs
    // MGFX provides setTimeout, setInterval, requestAnimationFrame as globals
    // but they might not be on the window object
    //
    // Note: In MGFX, 'window' is a separate variable from globalThis.window
    // We can access it directly since it's a global

    // Copy essential timing functions from globalThis to window
    const globalFunctions = [
        'setTimeout', 'clearTimeout',
        'setInterval', 'clearInterval',
        'requestAnimationFrame', 'cancelAnimationFrame'
    ];

    // Access the actual window object (MGFX creates this)
    if (typeof window !== 'undefined') {
        for (const fn of globalFunctions) {
            if (typeof global[fn] === 'function' && typeof window[fn] === 'undefined') {
                window[fn] = global[fn];
            }
        }
        window.document = global.document;
    }

    // Also set up globalThis.window to point to the same window
    global.window = (typeof window !== 'undefined') ? window : global;

    // Add window dimensions (with defaults, will be updated when canvas is set)
    if (typeof global.window.devicePixelRatio === 'undefined') {
        global.window.devicePixelRatio = 1;
    }

    Object.defineProperty(global.window, 'innerWidth', {
        get: function() { return _canvasWidth; },
        configurable: true
    });
    Object.defineProperty(global.window, 'innerHeight', {
        get: function() { return _canvasHeight; },
        configurable: true
    });

    // Add getComputedStyle if not present
    if (typeof global.window.getComputedStyle !== 'function') {
        global.window.getComputedStyle = function(element) {
            return {
                getPropertyValue: function(prop) {
                    return element.style ? element.style[prop] || '' : '';
                }
            };
        };
    }

    // Stub out browser-specific methods that don't exist in MGFX
    if (typeof global.window.open !== 'function') global.window.open = function() { return null; };
    if (typeof global.window.close !== 'function') global.window.close = function() {};
    if (typeof global.window.focus !== 'function') global.window.focus = function() {};
    if (typeof global.window.blur !== 'function') global.window.blur = function() {};
    if (typeof global.window.scrollTo !== 'function') global.window.scrollTo = function() {};
    if (typeof global.window.scrollBy !== 'function') global.window.scrollBy = function() {};

    // Mark that we're in MGFX environment
    global.__MGFX__ = true;

    // Export FakeElement for context menu usage
    global.__FakeElement = FakeElement;

})(globalThis);
