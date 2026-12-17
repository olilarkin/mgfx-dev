// Comprehensive Canvas API Test
// Tests every single API exposed via the JavaScript bindings

console.log("=== Canvas API Test Suite ===");
console.log("Canvas size:", ctx.canvas.width, "x", ctx.canvas.height);

// Test tracking
let testsPassed = 0;
let testsFailed = 0;
const testResults = [];

function test(name, fn) {
    try {
        fn();
        testsPassed++;
        testResults.push({ name, passed: true });
        console.log("[PASS]", name);
    } catch (e) {
        testsFailed++;
        testResults.push({ name, passed: false, error: e.message || String(e) });
        console.error("[FAIL]", name, "-", e.message || e);
    }
}

// ============================================
// CONSOLE API TESTS
// ============================================
console.log("\n--- Console API Tests ---");

test("console.log", () => {
    console.log("Testing console.log with", "multiple", "arguments", 123);
});

test("console.warn", () => {
    console.warn("Testing console.warn");
});

test("console.error", () => {
    console.error("Testing console.error");
});

// ============================================
// TIMER API TESTS
// ============================================
console.log("\n--- Timer API Tests ---");

let timeoutFired = false;
let intervalCount = 0;
let intervalId = null;

test("setTimeout", () => {
    const id = setTimeout(() => {
        timeoutFired = true;
        console.log("setTimeout callback fired");
    }, 100);
    if (typeof id !== 'number') throw new Error("setTimeout should return a number");
});

test("setInterval", () => {
    intervalId = setInterval(() => {
        intervalCount++;
        console.log("setInterval callback fired, count:", intervalCount);
        if (intervalCount >= 3 && intervalId !== null) {
            clearInterval(intervalId);
            intervalId = null;
        }
    }, 200);
    if (typeof intervalId !== 'number') throw new Error("setInterval should return a number");
});

test("clearTimeout", () => {
    const id = setTimeout(() => {
        throw new Error("This should not fire");
    }, 50);
    clearTimeout(id);
});

test("clearInterval - tested via setInterval callback", () => {
    // Will be tested when interval fires 3 times
});

test("requestAnimationFrame", () => {
    const id = requestAnimationFrame((timestamp) => {
        // This will be called
    });
    if (typeof id !== 'number') throw new Error("requestAnimationFrame should return a number");
});

test("cancelAnimationFrame", () => {
    const id = requestAnimationFrame(() => {
        throw new Error("This should not fire");
    });
    cancelAnimationFrame(id);
});

// ============================================
// EVENT API TESTS
// ============================================
console.log("\n--- Event API Tests ---");

test("addEventListener - mousemove", () => {
    const handler = canvas.addEventListener('mousemove', (e) => {
        // Handler registered
    });
    if (!handler) throw new Error("addEventListener should return handler id");
});

test("addEventListener - mousedown", () => {
    canvas.addEventListener('mousedown', (e) => {});
});

test("addEventListener - mouseup", () => {
    canvas.addEventListener('mouseup', (e) => {});
});

test("addEventListener - click", () => {
    canvas.addEventListener('click', (e) => {});
});

test("addEventListener - keydown", () => {
    canvas.addEventListener('keydown', (e) => {});
});

test("addEventListener - keyup", () => {
    canvas.addEventListener('keyup', (e) => {});
});

test("addEventListener - wheel", () => {
    canvas.addEventListener('wheel', (e) => {});
});

test("addEventListener - resize", () => {
    canvas.addEventListener('resize', (e) => {});
});

test("removeEventListener", () => {
    const handler = canvas.addEventListener('mousemove', (e) => {});
    canvas.removeEventListener('mousemove', handler);
});

// ============================================
// VISUAL TESTS - Run in animation frame
// ============================================

let currentTest = 0;
const visualTests = [];

function addVisualTest(name, fn) {
    visualTests.push({ name, fn });
}

// --- Canvas State ---
addVisualTest("save/restore", (x, y, w, h) => {
    ctx.save();
    ctx.fillStyle = '#FF0000';
    ctx.fillRect(x, y, w/2, h);
    ctx.restore();
    ctx.fillStyle = '#00FF00';
    ctx.fillRect(x + w/2, y, w/2, h);
});

// --- Transforms ---
addVisualTest("scale", (x, y, w, h) => {
    ctx.save();
    ctx.translate(x + w/2, y + h/2);
    ctx.scale(0.5, 0.5);
    ctx.fillStyle = '#FF6B6B';
    ctx.fillRect(-w/2, -h/2, w, h);
    ctx.restore();
});

addVisualTest("rotate", (x, y, w, h) => {
    ctx.save();
    ctx.translate(x + w/2, y + h/2);
    ctx.rotate(Math.PI / 6);
    ctx.fillStyle = '#4ECDC4';
    ctx.fillRect(-w/4, -h/4, w/2, h/2);
    ctx.restore();
});

addVisualTest("translate", (x, y, w, h) => {
    ctx.save();
    ctx.translate(x + 10, y + 10);
    ctx.fillStyle = '#FF9F43';
    ctx.fillRect(0, 0, w - 20, h - 20);
    ctx.restore();
});

addVisualTest("transform", (x, y, w, h) => {
    ctx.save();
    ctx.translate(x + w/2, y + h/2);
    ctx.transform(1, 0.2, 0.2, 1, 0, 0); // Skew
    ctx.fillStyle = '#5F27CD';
    ctx.fillRect(-w/4, -h/4, w/2, h/2);
    ctx.restore();
});

addVisualTest("setTransform", (x, y, w, h) => {
    ctx.save();
    ctx.setTransform(1, 0, 0, 1, x + w/2, y + h/2);
    ctx.fillStyle = '#FF6B9D';
    ctx.fillRect(-w/4, -h/4, w/2, h/2);
    ctx.restore();
});

addVisualTest("resetTransform", (x, y, w, h) => {
    ctx.save();
    ctx.translate(1000, 1000);
    ctx.resetTransform();
    ctx.fillStyle = '#48DBFB';
    ctx.fillRect(x, y, w, h);
    ctx.restore();
});

// --- Rectangles ---
addVisualTest("clearRect", (x, y, w, h) => {
    ctx.fillStyle = '#FF0000';
    ctx.fillRect(x, y, w, h);
    ctx.clearRect(x + w/4, y + h/4, w/2, h/2);
});

addVisualTest("fillRect", (x, y, w, h) => {
    ctx.fillStyle = '#00FF00';
    ctx.fillRect(x, y, w, h);
});

addVisualTest("strokeRect", (x, y, w, h) => {
    ctx.strokeStyle = '#0000FF';
    ctx.lineWidth = 4;
    ctx.strokeRect(x + 5, y + 5, w - 10, h - 10);
});

// --- Path Operations ---
addVisualTest("beginPath/moveTo/lineTo/stroke", (x, y, w, h) => {
    ctx.beginPath();
    ctx.moveTo(x, y);
    ctx.lineTo(x + w, y + h);
    ctx.lineTo(x + w, y);
    ctx.lineTo(x, y + h);
    ctx.strokeStyle = '#FF6B6B';
    ctx.lineWidth = 3;
    ctx.stroke();
});

addVisualTest("closePath", (x, y, w, h) => {
    ctx.beginPath();
    ctx.moveTo(x + w/2, y);
    ctx.lineTo(x + w, y + h);
    ctx.lineTo(x, y + h);
    ctx.closePath();
    ctx.fillStyle = '#4ECDC4';
    ctx.fill();
});

addVisualTest("arc (full circle)", (x, y, w, h) => {
    ctx.beginPath();
    ctx.arc(x + w/2, y + h/2, Math.min(w, h)/2 - 5, 0, Math.PI * 2);
    ctx.fillStyle = '#FECA57';
    ctx.fill();
});

addVisualTest("arc (partial)", (x, y, w, h) => {
    ctx.beginPath();
    ctx.arc(x + w/2, y + h/2, Math.min(w, h)/2 - 5, 0, Math.PI * 1.5);
    ctx.strokeStyle = '#5F27CD';
    ctx.lineWidth = 5;
    ctx.stroke();
});

addVisualTest("arcTo", (x, y, w, h) => {
    ctx.beginPath();
    ctx.moveTo(x, y + h);
    ctx.arcTo(x, y, x + w, y, 20);
    ctx.arcTo(x + w, y, x + w, y + h, 20);
    ctx.lineTo(x + w, y + h);
    ctx.strokeStyle = '#FF9F43';
    ctx.lineWidth = 3;
    ctx.stroke();
});

addVisualTest("bezierCurveTo", (x, y, w, h) => {
    ctx.beginPath();
    ctx.moveTo(x, y + h);
    ctx.bezierCurveTo(x, y, x + w, y, x + w, y + h);
    ctx.strokeStyle = '#FF6B9D';
    ctx.lineWidth = 4;
    ctx.stroke();
});

addVisualTest("quadraticCurveTo", (x, y, w, h) => {
    ctx.beginPath();
    ctx.moveTo(x, y + h);
    ctx.quadraticCurveTo(x + w/2, y - h/2, x + w, y + h);
    ctx.strokeStyle = '#48DBFB';
    ctx.lineWidth = 4;
    ctx.stroke();
});

addVisualTest("rect", (x, y, w, h) => {
    ctx.beginPath();
    ctx.rect(x + 5, y + 5, w - 10, h - 10);
    ctx.fillStyle = '#00CEC9';
    ctx.fill();
});

addVisualTest("roundRect", (x, y, w, h) => {
    ctx.beginPath();
    ctx.roundRect(x + 5, y + 5, w - 10, h - 10, 15);
    ctx.fillStyle = '#6C5CE7';
    ctx.fill();
});

addVisualTest("ellipse", (x, y, w, h) => {
    ctx.beginPath();
    ctx.ellipse(x + w/2, y + h/2, w/2 - 5, h/2 - 5, 0, 0, Math.PI * 2);
    ctx.fillStyle = '#FDCB6E';
    ctx.fill();
});

addVisualTest("ellipse (rotated)", (x, y, w, h) => {
    ctx.beginPath();
    ctx.ellipse(x + w/2, y + h/2, w/2 - 5, h/4, Math.PI / 4, 0, Math.PI * 2);
    ctx.fillStyle = '#E17055';
    ctx.fill();
});

// --- Fill and Stroke ---
addVisualTest("fill", (x, y, w, h) => {
    ctx.beginPath();
    ctx.arc(x + w/2, y + h/2, Math.min(w, h)/2 - 5, 0, Math.PI * 2);
    ctx.fillStyle = '#00B894';
    ctx.fill();
});

addVisualTest("stroke", (x, y, w, h) => {
    ctx.beginPath();
    ctx.arc(x + w/2, y + h/2, Math.min(w, h)/2 - 10, 0, Math.PI * 2);
    ctx.strokeStyle = '#D63031';
    ctx.lineWidth = 8;
    ctx.stroke();
});

addVisualTest("clip", (x, y, w, h) => {
    ctx.save();
    ctx.beginPath();
    ctx.arc(x + w/2, y + h/2, Math.min(w, h)/2 - 5, 0, Math.PI * 2);
    ctx.clip();
    ctx.fillStyle = '#0984E3';
    ctx.fillRect(x, y, w, h);
    ctx.fillStyle = '#FDCB6E';
    ctx.fillRect(x + w/2, y, w/2, h);
    ctx.restore();
});

// --- Text ---
addVisualTest("fillText", (x, y, w, h) => {
    ctx.font = 'bold 20px sans-serif';
    ctx.fillStyle = '#2D3436';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText('Hello!', x + w/2, y + h/2);
});

addVisualTest("strokeText", (x, y, w, h) => {
    ctx.font = 'bold 24px sans-serif';
    ctx.strokeStyle = '#6C5CE7';
    ctx.lineWidth = 2;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.strokeText('Stroke', x + w/2, y + h/2);
});

addVisualTest("measureText", (x, y, w, h) => {
    ctx.font = '16px sans-serif';
    const text = 'Measured';
    const metrics = ctx.measureText(text);
    ctx.fillStyle = '#FF7675';
    ctx.fillRect(x + 5, y + h/2 - 10, metrics.width, 20);
    ctx.fillStyle = '#FFFFFF';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'middle';
    ctx.fillText(text, x + 5, y + h/2);
});

// --- Styles ---
addVisualTest("fillStyle (color)", (x, y, w, h) => {
    ctx.fillStyle = '#E84393';
    ctx.fillRect(x, y, w, h);
});

addVisualTest("strokeStyle (color)", (x, y, w, h) => {
    ctx.strokeStyle = '#00CEC9';
    ctx.lineWidth = 6;
    ctx.strokeRect(x + 10, y + 10, w - 20, h - 20);
});

addVisualTest("lineWidth", (x, y, w, h) => {
    const widths = [1, 3, 6, 10];
    widths.forEach((lw, i) => {
        ctx.beginPath();
        ctx.moveTo(x, y + (i + 1) * h / 5);
        ctx.lineTo(x + w, y + (i + 1) * h / 5);
        ctx.strokeStyle = '#2D3436';
        ctx.lineWidth = lw;
        ctx.stroke();
    });
});

addVisualTest("lineCap (butt/round/square)", (x, y, w, h) => {
    /** @type {MGFX.LineCap[]} */
    const caps = ['butt', 'round', 'square'];
    caps.forEach((cap, i) => {
        ctx.beginPath();
        ctx.moveTo(x + 20, y + (i + 1) * h / 4);
        ctx.lineTo(x + w - 20, y + (i + 1) * h / 4);
        ctx.strokeStyle = '#6C5CE7';
        ctx.lineWidth = 15;
        ctx.lineCap = cap;
        ctx.stroke();
    });
});

addVisualTest("lineJoin (miter/round/bevel)", (x, y, w, h) => {
    /** @type {MGFX.LineJoin[]} */
    const joins = ['miter', 'round', 'bevel'];
    joins.forEach((join, i) => {
        ctx.beginPath();
        const ox = x + (i * w / 3);
        ctx.moveTo(ox + 5, y + h - 5);
        ctx.lineTo(ox + w/6, y + 5);
        ctx.lineTo(ox + w/3 - 5, y + h - 5);
        ctx.strokeStyle = '#00B894';
        ctx.lineWidth = 10;
        ctx.lineJoin = join;
        ctx.stroke();
    });
});

addVisualTest("miterLimit", (x, y, w, h) => {
    ctx.beginPath();
    ctx.moveTo(x, y + h);
    ctx.lineTo(x + w/2, y);
    ctx.lineTo(x + w, y + h);
    ctx.strokeStyle = '#FDCB6E';
    ctx.lineWidth = 10;
    ctx.lineJoin = 'miter';
    ctx.miterLimit = 2;
    ctx.stroke();
});

addVisualTest("setLineDash", (x, y, w, h) => {
    ctx.beginPath();
    ctx.moveTo(x, y + h/3);
    ctx.lineTo(x + w, y + h/3);
    ctx.setLineDash([10, 5]);
    ctx.strokeStyle = '#E17055';
    ctx.lineWidth = 3;
    ctx.stroke();

    ctx.beginPath();
    ctx.moveTo(x, y + 2*h/3);
    ctx.lineTo(x + w, y + 2*h/3);
    ctx.setLineDash([20, 5, 5, 5]);
    ctx.stroke();
    ctx.setLineDash([]);
});

addVisualTest("lineDashOffset", (x, y, w, h) => {
    ctx.setLineDash([15, 5]);
    ctx.strokeStyle = '#0984E3';
    ctx.lineWidth = 4;

    for (let i = 0; i < 3; i++) {
        ctx.beginPath();
        ctx.moveTo(x, y + (i + 1) * h / 4);
        ctx.lineTo(x + w, y + (i + 1) * h / 4);
        ctx.lineDashOffset = i * 10;
        ctx.stroke();
    }
    ctx.setLineDash([]);
    ctx.lineDashOffset = 0;
});

addVisualTest("font", (x, y, w, h) => {
    ctx.fillStyle = '#2D3436';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'top';
    ctx.font = '12px sans-serif';
    ctx.fillText('12px', x + 5, y + 5);
    ctx.font = 'bold 16px sans-serif';
    ctx.fillText('bold 16px', x + 5, y + 25);
    ctx.font = 'italic 14px sans-serif';
    ctx.fillText('italic 14px', x + 5, y + 50);
});

addVisualTest("textAlign", (x, y, w, h) => {
    ctx.font = '14px sans-serif';
    ctx.fillStyle = '#6C5CE7';
    ctx.textBaseline = 'middle';

    ctx.beginPath();
    ctx.moveTo(x + w/2, y);
    ctx.lineTo(x + w/2, y + h);
    ctx.strokeStyle = '#DDD';
    ctx.lineWidth = 1;
    ctx.stroke();

    ctx.textAlign = 'left';
    ctx.fillText('left', x + w/2, y + h/4);
    ctx.textAlign = 'center';
    ctx.fillText('center', x + w/2, y + h/2);
    ctx.textAlign = 'right';
    ctx.fillText('right', x + w/2, y + 3*h/4);
});

addVisualTest("textBaseline", (x, y, w, h) => {
    ctx.font = '12px sans-serif';
    ctx.fillStyle = '#00B894';
    ctx.textAlign = 'left';

    ctx.beginPath();
    ctx.moveTo(x, y + h/2);
    ctx.lineTo(x + w, y + h/2);
    ctx.strokeStyle = '#DDD';
    ctx.lineWidth = 1;
    ctx.stroke();

    /** @type {CanvasRenderingContext2D["textBaseline"][]} */
    const baselines = ['top', 'middle', 'bottom'];
    baselines.forEach((bl, i) => {
        ctx.textBaseline = bl;
        ctx.fillText(bl, x + 5 + i * w/3, y + h/2);
    });
});

addVisualTest("globalAlpha", (x, y, w, h) => {
    ctx.fillStyle = '#E84393';
    ctx.fillRect(x, y, w, h);

    ctx.globalAlpha = 0.5;
    ctx.fillStyle = '#0984E3';
    ctx.fillRect(x + w/4, y + h/4, w/2, h/2);
    ctx.globalAlpha = 1.0;
});

addVisualTest("globalCompositeOperation", (x, y, w, h) => {
    ctx.fillStyle = '#E84393';
    ctx.beginPath();
    ctx.arc(x + w/3, y + h/2, h/3, 0, Math.PI * 2);
    ctx.fill();

    ctx.globalCompositeOperation = 'multiply';
    ctx.fillStyle = '#0984E3';
    ctx.beginPath();
    ctx.arc(x + 2*w/3, y + h/2, h/3, 0, Math.PI * 2);
    ctx.fill();
    ctx.globalCompositeOperation = 'source-over';
});

// --- Shadows ---
addVisualTest("shadow", (x, y, w, h) => {
    ctx.shadowColor = 'rgba(0, 0, 0, 0.5)';
    ctx.shadowBlur = 10;
    ctx.shadowOffsetX = 5;
    ctx.shadowOffsetY = 5;
    ctx.fillStyle = '#00CEC9';
    ctx.fillRect(x + 10, y + 10, w - 30, h - 30);
    ctx.shadowColor = 'transparent';
    ctx.shadowBlur = 0;
    ctx.shadowOffsetX = 0;
    ctx.shadowOffsetY = 0;
});

// --- Gradients ---
addVisualTest("createLinearGradient", (x, y, w, h) => {
    const gradient = ctx.createLinearGradient(x, y, x + w, y + h);
    gradient.addColorStop(0, '#E84393');
    gradient.addColorStop(0.5, '#FDCB6E');
    gradient.addColorStop(1, '#00CEC9');
    ctx.fillStyle = gradient;
    ctx.fillRect(x, y, w, h);
});

addVisualTest("createRadialGradient", (x, y, w, h) => {
    const cx = x + w/2;
    const cy = y + h/2;
    const gradient = ctx.createRadialGradient(cx, cy, 0, cx, cy, Math.min(w, h)/2);
    gradient.addColorStop(0, '#FFFFFF');
    gradient.addColorStop(0.5, '#6C5CE7');
    gradient.addColorStop(1, '#2D3436');
    ctx.fillStyle = gradient;
    ctx.fillRect(x, y, w, h);
});

addVisualTest("gradient addColorStop", (x, y, w, h) => {
    const gradient = ctx.createLinearGradient(x, y, x + w, y);
    gradient.addColorStop(0, '#FF0000');
    gradient.addColorStop(0.25, '#FFFF00');
    gradient.addColorStop(0.5, '#00FF00');
    gradient.addColorStop(0.75, '#00FFFF');
    gradient.addColorStop(1, '#0000FF');
    ctx.fillStyle = gradient;
    ctx.fillRect(x, y, w, h);
});

// --- Path2D ---
addVisualTest("Path2D (empty)", (x, y, w, h) => {
    const path = new Path2D();
    path.rect(x + 10, y + 10, w - 20, h - 20);
    ctx.fillStyle = '#00B894';
    ctx.fill(path);
});

addVisualTest("Path2D (SVG path)", (x, y, w, h) => {
    // Simple SVG path: move, line, line, close
    const path = new Path2D('M 10 10 L 50 10 L 30 50 Z');
    ctx.save();
    ctx.translate(x, y);
    ctx.scale((w - 20) / 60, (h - 20) / 60);
    ctx.fillStyle = '#6C5CE7';
    ctx.fill(path);
    ctx.restore();
});

addVisualTest("Path2D moveTo/lineTo", (x, y, w, h) => {
    const path = new Path2D();
    path.moveTo(x, y);
    path.lineTo(x + w, y + h/2);
    path.lineTo(x, y + h);
    ctx.strokeStyle = '#E17055';
    ctx.lineWidth = 3;
    ctx.stroke(path);
});

addVisualTest("Path2D arc", (x, y, w, h) => {
    const path = new Path2D();
    path.arc(x + w/2, y + h/2, Math.min(w, h)/2 - 5, 0, Math.PI * 2);
    ctx.fillStyle = '#FDCB6E';
    ctx.fill(path);
});

addVisualTest("Path2D arcTo", (x, y, w, h) => {
    const path = new Path2D();
    path.moveTo(x + 10, y + h - 10);
    path.arcTo(x + 10, y + 10, x + w - 10, y + 10, 20);
    path.lineTo(x + w - 10, y + 10);
    ctx.strokeStyle = '#0984E3';
    ctx.lineWidth = 4;
    ctx.stroke(path);
});

addVisualTest("Path2D bezierCurveTo", (x, y, w, h) => {
    const path = new Path2D();
    path.moveTo(x, y + h);
    path.bezierCurveTo(x + w/3, y, x + 2*w/3, y + h, x + w, y);
    ctx.strokeStyle = '#00CEC9';
    ctx.lineWidth = 4;
    ctx.stroke(path);
});

addVisualTest("Path2D quadraticCurveTo", (x, y, w, h) => {
    const path = new Path2D();
    path.moveTo(x, y + h/2);
    path.quadraticCurveTo(x + w/2, y - h/2, x + w, y + h/2);
    ctx.strokeStyle = '#E84393';
    ctx.lineWidth = 4;
    ctx.stroke(path);
});

addVisualTest("Path2D rect", (x, y, w, h) => {
    const path = new Path2D();
    path.rect(x + 5, y + 5, w/2 - 10, h - 10);
    path.rect(x + w/2 + 5, y + 5, w/2 - 10, h - 10);
    ctx.fillStyle = '#6C5CE7';
    ctx.fill(path);
});

addVisualTest("Path2D roundRect", (x, y, w, h) => {
    const path = new Path2D();
    path.roundRect(x + 5, y + 5, w - 10, h - 10, 15);
    ctx.fillStyle = '#00B894';
    ctx.fill(path);
});

addVisualTest("Path2D ellipse", (x, y, w, h) => {
    const path = new Path2D();
    path.ellipse(x + w/2, y + h/2, w/2 - 5, h/3, 0, 0, Math.PI * 2);
    ctx.fillStyle = '#FF7675';
    ctx.fill(path);
});

addVisualTest("Path2D closePath", (x, y, w, h) => {
    const path = new Path2D();
    path.moveTo(x + w/2, y + 5);
    path.lineTo(x + w - 5, y + h - 5);
    path.lineTo(x + 5, y + h - 5);
    path.closePath();
    ctx.fillStyle = '#FDCB6E';
    ctx.fill(path);
});

addVisualTest("Path2D addPath", (x, y, w, h) => {
    const path1 = new Path2D();
    path1.rect(x + 5, y + 5, w/2 - 10, h - 10);

    const path2 = new Path2D();
    path2.arc(x + 3*w/4, y + h/2, h/3, 0, Math.PI * 2);

    path1.addPath(path2);
    ctx.fillStyle = '#0984E3';
    ctx.fill(path1);
});

addVisualTest("fill(path)", (x, y, w, h) => {
    const path = new Path2D();
    path.arc(x + w/2, y + h/2, Math.min(w, h)/2 - 5, 0, Math.PI * 2);
    ctx.fillStyle = '#2D3436';
    ctx.fill(path);
});

addVisualTest("stroke(path)", (x, y, w, h) => {
    const path = new Path2D();
    path.arc(x + w/2, y + h/2, Math.min(w, h)/2 - 10, 0, Math.PI * 2);
    ctx.strokeStyle = '#E84393';
    ctx.lineWidth = 6;
    ctx.stroke(path);
});

addVisualTest("clip(path)", (x, y, w, h) => {
    ctx.save();
    const clipPath = new Path2D();
    clipPath.arc(x + w/2, y + h/2, Math.min(w, h)/2 - 5, 0, Math.PI * 2);
    ctx.clip(clipPath);

    // Draw stripes that will be clipped
    for (let i = 0; i < 10; i++) {
        ctx.fillStyle = i % 2 === 0 ? '#E84393' : '#00CEC9';
        ctx.fillRect(x + i * w/10, y, w/10, h);
    }
    ctx.restore();
});

// --- Canvas Properties ---
addVisualTest("canvas.width/height", (x, y, w, h) => {
    ctx.fillStyle = '#2D3436';
    ctx.font = '14px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText(`${ctx.canvas.width}x${ctx.canvas.height}`, x + w/2, y + h/2);
});

// ============================================
// MAIN RENDER LOOP - SINGLE SLIDE VIEW
// ============================================

let currentSlide = 0;
const PADDING = 40;

function resetCanvasState() {
    ctx.fillStyle = '#000000';
    ctx.strokeStyle = '#000000';
    ctx.lineWidth = 1;
    ctx.lineCap = 'butt';
    ctx.lineJoin = 'miter';
    ctx.miterLimit = 10;
    ctx.setLineDash([]);
    ctx.lineDashOffset = 0;
    ctx.font = '16px sans-serif';
    ctx.textAlign = 'start';
    ctx.textBaseline = 'alphabetic';
    ctx.globalAlpha = 1;
    ctx.globalCompositeOperation = 'source-over';
    ctx.shadowColor = 'transparent';
    ctx.shadowBlur = 0;
    ctx.shadowOffsetX = 0;
    ctx.shadowOffsetY = 0;
}

function draw(timestamp) {
    const cw = ctx.canvas.width;
    const ch = ctx.canvas.height;

    // Background gradient
    const bgGradient = ctx.createLinearGradient(0, 0, 0, ch);
    bgGradient.addColorStop(0, '#1a1a2e');
    bgGradient.addColorStop(1, '#16213e');
    ctx.fillStyle = bgGradient;
    ctx.fillRect(0, 0, cw, ch);

    // Header area
    const headerHeight = 70;
    ctx.fillStyle = 'rgba(0, 0, 0, 0.3)';
    ctx.fillRect(0, 0, cw, headerHeight);

    // Title
    ctx.fillStyle = '#FFFFFF';
    ctx.font = 'bold 28px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText('Canvas API Test Suite', cw / 2, 28);

    // Slide counter
    ctx.font = '16px sans-serif';
    ctx.fillStyle = '#4ECDC4';
    ctx.fillText(`Test ${currentSlide + 1} of ${visualTests.length}`, cw / 2, 55);

    // Test area
    const test = visualTests[currentSlide];
    const testAreaY = headerHeight + PADDING;
    const testAreaH = ch - headerHeight - 120;
    const testAreaW = cw - PADDING * 2;

    // Test background (white card)
    ctx.fillStyle = '#FFFFFF';
    ctx.beginPath();
    ctx.roundRect(PADDING, testAreaY, testAreaW, testAreaH, 12);
    ctx.fill();

    // Shadow for card
    ctx.shadowColor = 'rgba(0, 0, 0, 0.3)';
    ctx.shadowBlur = 20;
    ctx.shadowOffsetX = 0;
    ctx.shadowOffsetY = 5;
    ctx.fill();
    ctx.shadowColor = 'transparent';
    ctx.shadowBlur = 0;

    // Run the test with reset state
    ctx.save();
    resetCanvasState();

    // Clip to test area with some padding
    const innerPadding = 20;
    ctx.beginPath();
    ctx.rect(PADDING + innerPadding, testAreaY + innerPadding,
             testAreaW - innerPadding * 2, testAreaH - innerPadding * 2);
    ctx.clip();

    try {
        test.fn(PADDING + innerPadding, testAreaY + innerPadding,
                testAreaW - innerPadding * 2, testAreaH - innerPadding * 2);
    } catch (e) {
        ctx.fillStyle = '#FF0000';
        ctx.font = 'bold 18px sans-serif';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText('ERROR: ' + e.message, cw / 2, testAreaY + testAreaH / 2);
    }

    ctx.restore();

    // Test name (below the card)
    const nameY = testAreaY + testAreaH + 15;
    ctx.fillStyle = '#FFFFFF';
    ctx.font = 'bold 20px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'top';
    ctx.fillText(test.name, cw / 2, nameY);

    // Navigation hint
    ctx.fillStyle = 'rgba(255, 255, 255, 0.5)';
    ctx.font = '12px sans-serif';
    ctx.fillText('Arrow keys or click sides to navigate | Home/End for first/last', cw / 2, nameY + 28);

    // Navigation arrows
    const arrowY = testAreaY + testAreaH / 2;
    const arrowSize = 25;

    // Left arrow
    if (currentSlide > 0) {
        ctx.fillStyle = 'rgba(255, 255, 255, 0.2)';
        ctx.beginPath();
        ctx.arc(PADDING / 2, arrowY, arrowSize, 0, Math.PI * 2);
        ctx.fill();

        ctx.fillStyle = '#FFFFFF';
        ctx.beginPath();
        ctx.moveTo(PADDING / 2 + 8, arrowY - 12);
        ctx.lineTo(PADDING / 2 - 8, arrowY);
        ctx.lineTo(PADDING / 2 + 8, arrowY + 12);
        ctx.closePath();
        ctx.fill();
    }

    // Right arrow
    if (currentSlide < visualTests.length - 1) {
        ctx.fillStyle = 'rgba(255, 255, 255, 0.2)';
        ctx.beginPath();
        ctx.arc(cw - PADDING / 2, arrowY, arrowSize, 0, Math.PI * 2);
        ctx.fill();

        ctx.fillStyle = '#FFFFFF';
        ctx.beginPath();
        ctx.moveTo(cw - PADDING / 2 - 8, arrowY - 12);
        ctx.lineTo(cw - PADDING / 2 + 8, arrowY);
        ctx.lineTo(cw - PADDING / 2 - 8, arrowY + 12);
        ctx.closePath();
        ctx.fill();
    }

    // Progress bar at bottom
    const progressY = ch - 15;
    const progressW = cw - PADDING * 4;
    const progressX = PADDING * 2;

    ctx.fillStyle = 'rgba(255, 255, 255, 0.2)';
    ctx.beginPath();
    ctx.roundRect(progressX, progressY - 4, progressW, 8, 4);
    ctx.fill();

    ctx.fillStyle = '#4ECDC4';
    const progress = (currentSlide + 1) / visualTests.length;
    ctx.beginPath();
    ctx.roundRect(progressX, progressY - 4, progressW * progress, 8, 4);
    ctx.fill();

    requestAnimationFrame(draw);
}

// Navigation
function nextSlide() {
    if (currentSlide < visualTests.length - 1) {
        currentSlide++;
        console.log("Slide:", currentSlide + 1, "-", visualTests[currentSlide].name);
    }
}

function prevSlide() {
    if (currentSlide > 0) {
        currentSlide--;
        console.log("Slide:", currentSlide + 1, "-", visualTests[currentSlide].name);
    }
}

canvas.addEventListener('keydown', (e) => {
    const key = e.key.toLowerCase();
    if (key === 'arrowright' || key === 'd' || key === ' ') {
        nextSlide();
    } else if (key === 'arrowleft' || key === 'a') {
        prevSlide();
    } else if (key === 'home') {
        currentSlide = 0;
    } else if (key === 'end') {
        currentSlide = visualTests.length - 1;
    }
});

canvas.addEventListener('click', (e) => {
    const cw = ctx.canvas.width;
    if (e.clientX < cw / 3) {
        prevSlide();
    } else if (e.clientX > 2 * cw / 3) {
        nextSlide();
    }
});

// Handle scroll for navigation too
canvas.addEventListener('wheel', (e) => {
    if (e.deltaY > 0) {
        nextSlide();
    } else if (e.deltaY < 0) {
        prevSlide();
    }
});

// Start
console.log("\n--- Visual Tests ---");
console.log("Total visual tests:", visualTests.length);
console.log("\nStarting slideshow...");
console.log("Use arrow keys, click sides, or scroll to navigate.");
console.log("Press Home/End for first/last slide.");

requestAnimationFrame(draw);

// Final summary after a delay
setTimeout(() => {
    console.log("\n=== Test Summary ===");
    console.log("API tests passed:", testsPassed);
    console.log("API tests failed:", testsFailed);
    console.log("Visual tests:", visualTests.length);
    if (testsFailed > 0) {
        console.error("Failed tests:");
        testResults.filter(t => !t.passed).forEach(t => {
            console.error(" -", t.name, ":", t.error);
        });
    }
}, 1000);
