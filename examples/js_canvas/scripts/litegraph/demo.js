// LiteGraph Demo for MGFX
// Demonstrates node graph editing with litegraph.js

// Import the MGFX-adapted litegraph
import './litegraph_mgfx.js';

// Get canvas dimensions
let width = ctx.canvas.width;
let height = ctx.canvas.height;

// Track last mouse position for wheel events (which don't include coordinates in MGFX)
let lastMouseX = width / 2;
let lastMouseY = height / 2;

// Create a canvas wrapper that litegraph can work with
// This wraps MGFX's canvas to provide the API litegraph expects
const lgCanvas = {
    _width: width,
    _height: height,
    get width() { return this._width; },
    set width(v) { this._width = v; },
    get height() { return this._height; },
    set height(v) { this._height = v; },
    style: {},
    className: '',
    tabindex: '1',
    data: null,
    _listeners: new Map(),  // Track listeners for proper removal

    getContext: function(type) {
        if (type === '2d') {
            return ctx;  // Return MGFX's 2D context
        }
        return null;
    },

    getBoundingClientRect: function() {
        return {
            left: 0, top: 0, right: this._width, bottom: this._height,
            width: this._width, height: this._height, x: 0, y: 0
        };
    },

    addEventListener: function(type, listener, options) {
        // Create a wrapped listener that auto-wraps events
        const wrappedListener = (e) => {
            // Track mouse position from mouse events
            if (e.x !== undefined && e.y !== undefined) {
                lastMouseX = e.x;
                lastMouseY = e.y;
            }

            const wrapped = wrapEvent(e);

            // For wheel events, inject the last known mouse position
            if (type === 'mousewheel' || type === 'wheel' || type === 'DOMMouseScroll') {
                if (wrapped.clientX === undefined) {
                    wrapped.clientX = lastMouseX;
                    wrapped.clientY = lastMouseY;
                    wrapped.x = lastMouseX;
                    wrapped.y = lastMouseY;
                    wrapped.pageX = lastMouseX;
                    wrapped.pageY = lastMouseY;
                }
            }
            listener(wrapped);
        };
        // Store mapping for removal
        const key = type + '_' + (this._listenerCount || 0);
        this._listenerCount = (this._listenerCount || 0) + 1;
        this._listeners.set(key, { original: listener, wrapped: wrappedListener, type: type });

        // Map legacy wheel event names to standard "wheel"
        let actualType = type;
        if (type === 'mousewheel' || type === 'DOMMouseScroll') {
            actualType = 'wheel';
        }

        // Forward to the real MGFX canvas with wrapped listener
        canvas.addEventListener(actualType, wrappedListener, options);
    },

    removeEventListener: function(type, listener, options) {
        const wrappedListener = this._listeners.get(listener);
        if (wrappedListener) {
            canvas.removeEventListener(type, wrappedListener, options);
            this._listeners.delete(listener);
        }
    },

    setAttribute: function(name, value) {
        this[name] = value;
    },

    getAttribute: function(name) {
        return this[name];
    },

    focus: function() {},
    blur: function() {}
};

// Register some basic node types
function registerBasicNodes() {
    // Constant Number node
    function ConstantNumber() {
        this.addOutput("value", "number");
        this.addProperty("value", 1.0);
        this.widget = this.addWidget("number", "Value", 1, function(v) {
            this.properties.value = v;
        }.bind(this), { min: -100, max: 100 });
    }
    ConstantNumber.title = "Const";
    ConstantNumber.prototype.onExecute = function() {
        this.setOutputData(0, this.properties.value);
    };
    LiteGraph.registerNodeType("basic/const", ConstantNumber);

    // Add node
    function MathAdd() {
        this.addInput("A", "number");
        this.addInput("B", "number");
        this.addOutput("A+B", "number");
    }
    MathAdd.title = "Add";
    MathAdd.prototype.onExecute = function() {
        const A = this.getInputData(0) || 0;
        const B = this.getInputData(1) || 0;
        this.setOutputData(0, A + B);
    };
    LiteGraph.registerNodeType("math/add", MathAdd);

    // Multiply node
    function MathMultiply() {
        this.addInput("A", "number");
        this.addInput("B", "number");
        this.addOutput("A*B", "number");
    }
    MathMultiply.title = "Multiply";
    MathMultiply.prototype.onExecute = function() {
        const A = this.getInputData(0) || 0;
        const B = this.getInputData(1) || 0;
        this.setOutputData(0, A * B);
    };
    LiteGraph.registerNodeType("math/multiply", MathMultiply);

    // Watch node (displays value)
    function Watch() {
        this.addInput("value", 0, { label: "" });
        this.value = 0;
        this.size = [80, 30];
    }
    Watch.title = "Watch";
    Watch.prototype.onExecute = function() {
        this.value = this.getInputData(0);
    };
    Watch.prototype.onDrawForeground = function(ctx) {
        const v = this.value !== undefined ? this.value.toFixed(3) : "?";
        ctx.fillStyle = "#AAF";
        ctx.font = "14px monospace";
        ctx.textAlign = "center";
        ctx.fillText(v, this.size[0] * 0.5, this.size[1] * 0.5 + 5);
    };
    LiteGraph.registerNodeType("basic/watch", Watch);

    // Time node
    function Time() {
        this.addOutput("time", "number");
        this.size = [80, 30];
    }
    Time.title = "Time";
    Time.prototype.onExecute = function() {
        this.setOutputData(0, LiteGraph.getTime() * 0.001);
    };
    LiteGraph.registerNodeType("basic/time", Time);

    // Sin node
    function MathSin() {
        this.addInput("x", "number");
        this.addOutput("sin(x)", "number");
    }
    MathSin.title = "Sin";
    MathSin.prototype.onExecute = function() {
        const x = this.getInputData(0) || 0;
        this.setOutputData(0, Math.sin(x));
    };
    LiteGraph.registerNodeType("math/sin", MathSin);

    console.log("Basic nodes registered");
}

// Register the basic nodes
registerBasicNodes();

// Create the graph and canvas
const graph = new LGraph();
const graphCanvas = new LGraphCanvas(lgCanvas, graph);

// Configure graph canvas
graphCanvas.background_image = null;  // Disable background image
graphCanvas.render_canvas_border = false;
graphCanvas.render_connections_border = false;

// Create some initial nodes
const constNode1 = LiteGraph.createNode("basic/const");
constNode1.pos = [100, 150];
constNode1.properties.value = 2.0;
graph.add(constNode1);

const constNode2 = LiteGraph.createNode("basic/const");
constNode2.pos = [100, 250];
constNode2.properties.value = 3.0;
graph.add(constNode2);

const addNode = LiteGraph.createNode("math/add");
addNode.pos = [300, 200];
graph.add(addNode);

const watchNode = LiteGraph.createNode("basic/watch");
watchNode.pos = [500, 200];
graph.add(watchNode);

// Connect nodes
constNode1.connect(0, addNode, 0);  // Const1 -> Add.A
constNode2.connect(0, addNode, 1);  // Const2 -> Add.B
addNode.connect(0, watchNode, 0);   // Add -> Watch

// Start the graph
graph.start();

// Note: Event handling is automatic via lgCanvas wrapper
// which wraps all events with wrapEvent() before passing to litegraph

// Render loop
function draw(timestamp) {
    // Check for resize
    const newWidth = ctx.canvas.width;
    const newHeight = ctx.canvas.height;
    if (newWidth !== width || newHeight !== height) {
        width = newWidth;
        height = newHeight;
        lgCanvas._width = newWidth;
        lgCanvas._height = newHeight;
        graphCanvas.resize(newWidth, newHeight);
    }

    // Run graph step
    graph.runStep();

    // Let litegraph draw
    graphCanvas.draw(true, true);

    // Draw title
    ctx.save();
    ctx.fillStyle = 'rgba(255, 255, 255, 0.8)';
    ctx.font = 'bold 18px sans-serif';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'top';
    ctx.fillText('LiteGraph Demo', 10, 10);

    ctx.font = '12px sans-serif';
    ctx.fillStyle = 'rgba(255, 255, 255, 0.6)';
    ctx.fillText('Right-click for context menu | Scroll to zoom | Drag to pan', 10, 35);
    ctx.restore();

    requestAnimationFrame(draw);
}

console.log('LiteGraph demo starting...');
console.log('Nodes: Const(2) + Const(3) = Watch(5)');
requestAnimationFrame(draw);
