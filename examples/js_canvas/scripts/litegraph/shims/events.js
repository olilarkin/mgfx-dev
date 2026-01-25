// events.js - Event property translation for MGFX → litegraph
// Adds missing event properties that litegraph expects

(function(global) {
    'use strict';

    /**
     * Wrap an MGFX event to add properties litegraph expects
     * @param {Event} e - The original MGFX event
     * @returns {Event} - The wrapped event with additional properties
     */
    global.wrapEvent = function(e) {
        // If already wrapped, return as-is
        if (e._mgfxWrapped) {
            return e;
        }

        // Create a proxy-like wrapper
        const wrapped = Object.create(e);
        wrapped._mgfxWrapped = true;
        wrapped._originalEvent = e;

        // Copy all enumerable properties
        for (const key in e) {
            if (typeof e[key] !== 'function') {
                wrapped[key] = e[key];
            }
        }

        // litegraph uses 'which' (1=left, 2=middle, 3=right)
        // MGFX uses 'button' (0=left, 1=middle, 2=right)
        if (e.button !== undefined && wrapped.which === undefined) {
            wrapped.which = e.button + 1;
        }

        // Ensure button is also available (some litegraph code uses both)
        if (e.button === undefined && e.which !== undefined) {
            wrapped.button = e.which - 1;
        }

        // Convert deltaY to wheelDeltaY for older scroll handling
        // litegraph checks: e.wheelDeltaY != null ? e.wheelDeltaY : e.detail * -60
        if (e.deltaY !== undefined) {
            // Standard wheel event uses deltaY (positive = scroll down)
            // wheelDeltaY is inverted (positive = scroll up) and scaled
            wrapped.wheelDeltaY = -e.deltaY * 40;
            wrapped.wheelDelta = -e.deltaY * 40;
            wrapped.detail = e.deltaY / 3;  // detail is in "lines", roughly
        }

        // Ensure clientX/clientY are available
        if (wrapped.clientX === undefined && e.x !== undefined) {
            wrapped.clientX = e.x;
            wrapped.clientY = e.y;
        }

        // Ensure pageX/pageY are available (same as client in MGFX, no scroll)
        if (wrapped.pageX === undefined) {
            wrapped.pageX = wrapped.clientX || 0;
            wrapped.pageY = wrapped.clientY || 0;
        }

        // Add layerX/layerY (same as clientX/clientY for full-canvas)
        if (wrapped.layerX === undefined) {
            wrapped.layerX = wrapped.clientX || 0;
            wrapped.layerY = wrapped.clientY || 0;
        }

        // Add offsetX/offsetY if missing
        if (wrapped.offsetX === undefined) {
            wrapped.offsetX = wrapped.clientX || 0;
            wrapped.offsetY = wrapped.clientY || 0;
        }

        // Ensure modifier keys are available
        wrapped.ctrlKey = e.ctrlKey || false;
        wrapped.shiftKey = e.shiftKey || false;
        wrapped.altKey = e.altKey || false;
        wrapped.metaKey = e.metaKey || false;

        // Add preventDefault and stopPropagation if not present
        wrapped.preventDefault = function() {
            if (e.preventDefault) {
                e.preventDefault();
            }
        };

        wrapped.stopPropagation = function() {
            if (e.stopPropagation) {
                e.stopPropagation();
            }
        };

        wrapped.stopImmediatePropagation = function() {
            if (e.stopImmediatePropagation) {
                e.stopImmediatePropagation();
            }
        };

        // Set target and currentTarget
        // Ensure target has localName property (litegraph checks e.target.localName == "input")
        let target = e.target || global.canvas;
        if (target && !target.localName) {
            target.localName = 'canvas';  // Default to canvas
        }
        wrapped.target = target;
        wrapped.currentTarget = e.currentTarget || global.canvas;

        // Add srcElement for IE compatibility (litegraph uses this)
        wrapped.srcElement = wrapped.target;

        // Set event type constructor name for litegraph event type checking
        if (e.type === 'mousedown' || e.type === 'mouseup' || e.type === 'mousemove' ||
            e.type === 'click' || e.type === 'dblclick' || e.type === 'contextmenu') {
            // Make it look like a MouseEvent
            Object.defineProperty(wrapped, 'constructor', {
                value: { name: 'MouseEvent' }
            });
        } else if (e.type === 'wheel') {
            Object.defineProperty(wrapped, 'constructor', {
                value: { name: 'WheelEvent' }
            });
        } else if (e.type === 'keydown' || e.type === 'keyup' || e.type === 'keypress') {
            Object.defineProperty(wrapped, 'constructor', {
                value: { name: 'KeyboardEvent' }
            });
        } else {
            Object.defineProperty(wrapped, 'constructor', {
                value: { name: 'PointerEvent' }
            });
        }

        return wrapped;
    };

    /**
     * Create a custom event compatible with litegraph
     */
    global.createLitegraphEvent = function(type, detail) {
        return {
            type: type,
            detail: detail,
            bubbles: true,
            cancelable: true,
            preventDefault: function() {},
            stopPropagation: function() {},
            constructor: { name: 'CustomEvent' }
        };
    };

})(globalThis);
