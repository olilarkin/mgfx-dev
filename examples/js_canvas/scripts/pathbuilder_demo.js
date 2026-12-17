// PathBuilder Demo - Showcasing Extended Skia Path2D Features
// Demonstrates conic curves, boolean ops, path queries, transforms, and more

// Demo state
let currentDemo = 0;
const demos = [
    { name: 'Boolean Operations', fn: drawBooleanOps },
    { name: 'Conic Curves', fn: drawConicCurves },
    { name: 'Path Primitives', fn: drawPrimitives },
    { name: 'Relative Commands', fn: drawRelativeCommands },
    { name: 'Stroke to Fill', fn: drawStrokeToFill },
    { name: 'Path Queries', fn: drawPathQueries },
    { name: 'Transform & Offset', fn: drawTransformOffset },
    { name: 'Complex Shapes', fn: drawComplexShapes },
];

let animationTime = 0;
let width, height;
let scale = 1; // Scale factor for responsive sizing

// Reference dimensions (content designed for this size)
const REF_WIDTH = 800;
const REF_HEIGHT = 600;

// Initialize
function init() {
    width = ctx.canvas.width;
    height = ctx.canvas.height;

    // Keyboard navigation
    canvas.addEventListener('keydown', (e) => {
        if (e.key === 'ArrowRight' || e.key === ' ') {
            currentDemo = (currentDemo + 1) % demos.length;
        } else if (e.key === 'ArrowLeft') {
            currentDemo = (currentDemo - 1 + demos.length) % demos.length;
        }
    });

    // Click to advance
    canvas.addEventListener('click', () => {
        currentDemo = (currentDemo + 1) % demos.length;
    });
}

// Draw header (fixed height, centered)
function drawHeader() {
    const headerHeight = 60 * scale;
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(0, 0, width, headerHeight);

    ctx.fillStyle = '#eee';
    ctx.font = `bold ${24 * scale}px sans-serif`;
    ctx.textAlign = 'center';
    ctx.fillText(demos[currentDemo].name, width / 2, 38 * scale);

    ctx.font = `${14 * scale}px sans-serif`;
    ctx.fillStyle = '#888';
    ctx.fillText(`Demo ${currentDemo + 1}/${demos.length} - Click or press arrow keys to navigate`, width / 2, 55 * scale);
}

// === Demo 1: Boolean Operations ===
function drawBooleanOps() {
    const cx = width / 2;
    const cy = height / 2 + 20 * scale;
    const r = 80 * scale;
    const offset = 50 * scale;

    // Create two overlapping circles
    const circle1 = new Path2D();
    circle1.addCircle(cx - offset, cy, r);

    const circle2 = new Path2D();
    circle2.addCircle(cx + offset, cy, r);

    // Draw original shapes (faded)
    ctx.globalAlpha = 0.2;
    ctx.fillStyle = '#ff6b6b';
    ctx.fill(circle1);
    ctx.fillStyle = '#4ecdc4';
    ctx.fill(circle2);
    ctx.globalAlpha = 1;

    // Boolean operations - spread across width
    const spacing = width / 5;
    const operations = [
        { name: 'Unite', path: Path2D.unite(circle1, circle2), color: '#9b59b6', x: spacing },
        { name: 'Intersect', path: Path2D.intersect(circle1, circle2), color: '#3498db', x: spacing * 2 },
        { name: 'Subtract', path: Path2D.subtract(circle1, circle2), color: '#e74c3c', x: spacing * 3 },
        { name: 'XOR', path: Path2D.exclude(circle1, circle2), color: '#2ecc71', x: spacing * 4 },
    ];

    const opScale = 0.35 * scale;
    const yOffset = 180 * scale;

    operations.forEach(op => {
        if (!op.path) return;

        // Transform to smaller size below
        const smallPath = new Path2D();
        smallPath.addPath(op.path);
        smallPath.transform(opScale / scale, 0, 0, opScale / scale, op.x - cx * opScale / scale, cy + yOffset - cy * opScale / scale);

        ctx.fillStyle = op.color;
        ctx.fill(smallPath);

        ctx.fillStyle = '#fff';
        ctx.font = `${12 * scale}px sans-serif`;
        ctx.textAlign = 'center';
        ctx.fillText(op.name, op.x, cy + yOffset + 60 * scale);
    });
}

// === Demo 2: Conic Curves ===
function drawConicCurves() {
    const startY = height / 2;
    const margin = 100 * scale;

    ctx.font = `${14 * scale}px sans-serif`;
    ctx.textAlign = 'center';

    // Draw conic curves with different weights
    const weights = [0.2, 0.5, 0.707, 1.0, 2.0, 5.0];
    const spacing = (width - margin * 2) / (weights.length - 1);

    weights.forEach((weight, i) => {
        const x = margin + i * spacing;
        const path = new Path2D();

        const curveHeight = 80 * scale;
        const curveWidth = 40 * scale;
        path.moveTo(x - curveWidth, startY + 50 * scale);
        path.conicTo(x, startY - curveHeight, x + curveWidth, startY + 50 * scale, weight);

        // Color based on weight
        const hue = (i / weights.length) * 280;
        ctx.strokeStyle = `hsl(${hue}, 70%, 60%)`;
        ctx.lineWidth = 3 * scale;
        ctx.stroke(path);

        // Draw control point
        ctx.fillStyle = '#fff';
        ctx.beginPath();
        ctx.arc(x, startY - curveHeight, 4 * scale, 0, Math.PI * 2);
        ctx.fill();

        // Label
        ctx.fillStyle = '#aaa';
        ctx.fillText(`w=${weight}`, x, startY + 90 * scale);
    });

    // Explanation
    ctx.fillStyle = '#888';
    ctx.font = `${13 * scale}px sans-serif`;
    ctx.textAlign = 'center';
    ctx.fillText('Conic curves: w<1 = elliptical, w=0.707 = circular, w=1 = parabolic, w>1 = hyperbolic', width / 2, height - 60 * scale);
}

// === Demo 3: Path Primitives ===
function drawPrimitives() {
    const cy = height / 2 + 20 * scale;
    const spacing = width / 5;
    const shapeSize = 50 * scale;

    // Circle
    const circle = new Path2D();
    circle.addCircle(spacing * 0.5, cy, shapeSize);
    ctx.fillStyle = '#ff6b6b';
    ctx.fill(circle);
    ctx.fillStyle = '#fff';
    ctx.font = `${12 * scale}px sans-serif`;
    ctx.textAlign = 'center';
    ctx.fillText('addCircle()', spacing * 0.5, cy + 80 * scale);

    // Oval
    const oval = new Path2D();
    oval.addOval(spacing * 1.5 - shapeSize * 1.2, cy - shapeSize * 0.6, shapeSize * 2.4, shapeSize * 1.2);
    ctx.fillStyle = '#4ecdc4';
    ctx.fill(oval);
    ctx.fillStyle = '#fff';
    ctx.fillText('addOval()', spacing * 1.5, cy + 80 * scale);

    // Arc
    const arc = new Path2D();
    arc.addArc(spacing * 2.5 - shapeSize, cy - shapeSize, shapeSize * 2, shapeSize * 2, 0, Math.PI * 1.5);
    ctx.strokeStyle = '#feca57';
    ctx.lineWidth = 8 * scale;
    ctx.lineCap = 'round';
    ctx.stroke(arc);
    ctx.fillStyle = '#fff';
    ctx.fillText('addArc()', spacing * 2.5, cy + 80 * scale);

    // Polygon (star)
    /** @type {[number, number][]} */
    const starPoints = [];
    for (let i = 0; i < 10; i++) {
        const angle = (i * Math.PI / 5) - Math.PI / 2;
        const r = i % 2 === 0 ? shapeSize : shapeSize * 0.5;
        starPoints.push([spacing * 3.5 + Math.cos(angle) * r, cy + Math.sin(angle) * r]);
    }
    const star = new Path2D();
    star.addPolygon(starPoints, true);
    ctx.fillStyle = '#9b59b6';
    ctx.fill(star);
    ctx.fillStyle = '#fff';
    ctx.fillText('addPolygon()', spacing * 3.5, cy + 80 * scale);

    // Combined using addPath
    const combined = new Path2D();
    combined.addCircle(spacing * 4.5, cy - 20 * scale, 15 * scale);
    combined.addCircle(spacing * 4.5, cy + 20 * scale, 15 * scale);
    combined.addOval(spacing * 4.5 - 30 * scale, cy - 10 * scale, 60 * scale, 20 * scale);
    ctx.fillStyle = '#3498db';
    ctx.fill(combined);
    ctx.fillStyle = '#fff';
    ctx.fillText('addPath()', spacing * 4.5, cy + 80 * scale);
}

// === Demo 4: Relative Commands ===
function drawRelativeCommands() {
    const margin = width * 0.1;
    const startX = margin;
    const startY = height / 2;
    const segLen = (width * 0.5 - margin) / 4;

    // Absolute path (reference)
    const absPath = new Path2D();
    absPath.moveTo(startX, startY);
    absPath.lineTo(startX + segLen, startY - 50 * scale);
    absPath.lineTo(startX + segLen * 2, startY);
    absPath.lineTo(startX + segLen * 3, startY - 50 * scale);
    absPath.lineTo(startX + segLen * 4, startY);

    ctx.strokeStyle = '#ff6b6b';
    ctx.lineWidth = 4 * scale;
    ctx.lineCap = 'round';
    ctx.lineJoin = 'round';
    ctx.stroke(absPath);

    // Relative path (same shape, different approach)
    const relPath = new Path2D();
    relPath.moveTo(startX, startY + 100 * scale);
    relPath.rLineTo(segLen, -50 * scale);
    relPath.rLineTo(segLen, 50 * scale);
    relPath.rLineTo(segLen, -50 * scale);
    relPath.rLineTo(segLen, 50 * scale);

    ctx.strokeStyle = '#4ecdc4';
    ctx.stroke(relPath);

    // Relative bezier
    const bezPath = new Path2D();
    const bezX = width * 0.6;
    bezPath.moveTo(bezX, startY);
    bezPath.rBezierCurveTo(50 * scale, -80 * scale, 100 * scale, 80 * scale, 150 * scale, 0);

    ctx.strokeStyle = '#feca57';
    ctx.stroke(bezPath);

    // Labels
    ctx.fillStyle = '#ff6b6b';
    ctx.font = `${12 * scale}px sans-serif`;
    ctx.textAlign = 'left';
    ctx.fillText('lineTo() - absolute', startX, startY - 70 * scale);

    ctx.fillStyle = '#4ecdc4';
    ctx.fillText('rLineTo() - relative', startX, startY + 140 * scale);

    ctx.fillStyle = '#feca57';
    ctx.fillText('rBezierCurveTo()', bezX, startY - 70 * scale);
}

// === Demo 5: Stroke to Fill ===
function drawStrokeToFill() {
    const cy = height / 2 + 20 * scale;
    const shapeW = 100 * scale;
    const shapeH = 70 * scale;
    const spacing = width / 4;

    // Create a simple path at origin
    function makeShape(ox, oy) {
        const p = new Path2D();
        p.moveTo(ox, oy);
        p.lineTo(ox + shapeW, oy - shapeH);
        p.lineTo(ox + shapeW * 2, oy);
        p.lineTo(ox + shapeW * 1.5, oy + shapeH * 0.75);
        p.lineTo(ox + shapeW * 0.5, oy + shapeH * 0.75);
        p.closePath();
        return p;
    }

    // Draw original stroked
    const originalPath = makeShape(spacing * 0.5 - shapeW, cy);
    ctx.strokeStyle = '#ff6b6b';
    ctx.lineWidth = 20 * scale;
    ctx.lineJoin = 'round';
    ctx.lineCap = 'round';
    ctx.stroke(originalPath);

    ctx.fillStyle = '#fff';
    ctx.font = `${12 * scale}px sans-serif`;
    ctx.textAlign = 'center';
    ctx.fillText('Original (stroked)', spacing * 0.5, cy + 120 * scale);

    // Convert stroke to fill with different caps/joins
    /** @type {{ cap: MGFX.LineCap, join: MGFX.LineJoin, x: number }[]} */
    const configs = [
        { cap: 'butt', join: 'miter', x: spacing * 1.5 },
        { cap: 'round', join: 'round', x: spacing * 2.5 },
        { cap: 'square', join: 'bevel', x: spacing * 3.5 },
    ];

    configs.forEach(cfg => {
        const path = makeShape(cfg.x - shapeW, cy);
        const filled = path.strokeToFill(20 * scale, cfg.cap, cfg.join, 4);
        if (filled) {
            ctx.fillStyle = '#4ecdc4';
            ctx.fill(filled);
            ctx.fillStyle = '#fff';
            ctx.fillText(`${cfg.cap}/${cfg.join}`, cfg.x, cy + 120 * scale);
        }
    });
}

// === Demo 6: Path Queries ===
function drawPathQueries() {
    const pathCx = width * 0.3;
    const pathCy = height * 0.5;
    const pathScale = Math.min(width, height) / 600;

    // Create a complex path - scaled and centered
    const path = new Path2D();
    path.moveTo(pathCx - 75 * pathScale, pathCy - 125 * pathScale);
    path.lineTo(pathCx + 75 * pathScale, pathCy - 175 * pathScale);
    path.bezierCurveTo(
        pathCx + 175 * pathScale, pathCy - 125 * pathScale,
        pathCx + 175 * pathScale, pathCy + 25 * pathScale,
        pathCx + 75 * pathScale, pathCy + 75 * pathScale
    );
    path.lineTo(pathCx - 75 * pathScale, pathCy + 125 * pathScale);
    path.quadraticCurveTo(pathCx - 175 * pathScale, pathCy, pathCx - 75 * pathScale, pathCy - 125 * pathScale);
    path.closePath();

    // Draw the path
    ctx.fillStyle = '#3498db';
    ctx.fill(path);
    ctx.strokeStyle = '#fff';
    ctx.lineWidth = 2 * scale;
    ctx.stroke(path);

    // Get and display path info
    const bounds = path.getBounds();
    const pointCount = path.countPoints();
    const verbCount = path.countVerbs();
    const isEmpty = path.isEmpty();
    const lastPt = path.getLastPoint();
    const svgStr = path.toSVGString();

    // Draw bounds rectangle
    ctx.strokeStyle = '#e74c3c';
    ctx.lineWidth = 2 * scale;
    ctx.setLineDash([5 * scale, 5 * scale]);
    ctx.strokeRect(bounds.left, bounds.top, bounds.width, bounds.height);
    ctx.setLineDash([]);

    // Draw points
    const points = path.getPoints();
    points.forEach((pt, i) => {
        ctx.fillStyle = i === 0 ? '#2ecc71' : '#feca57';
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, 5 * scale, 0, Math.PI * 2);
        ctx.fill();
    });

    // Info panel
    const infoX = width * 0.55;
    const infoY = height * 0.15;
    const infoW = width * 0.4;
    const infoH = height * 0.5;
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(infoX, infoY, infoW, infoH);

    ctx.fillStyle = '#fff';
    ctx.font = `bold ${14 * scale}px monospace`;
    ctx.textAlign = 'left';
    ctx.fillText('Path Queries:', infoX + 15 * scale, infoY + 25 * scale);

    ctx.font = `${12 * scale}px monospace`;
    ctx.fillStyle = '#aaa';
    const info = [
        `isEmpty(): ${isEmpty}`,
        `countPoints(): ${pointCount}`,
        `countVerbs(): ${verbCount}`,
        ``,
        `getBounds():`,
        `  left: ${bounds.left.toFixed(0)}`,
        `  top: ${bounds.top.toFixed(0)}`,
        `  width: ${bounds.width.toFixed(0)}`,
        `  height: ${bounds.height.toFixed(0)}`,
        ``,
        `getLastPoint():`,
        `  x: ${lastPt ? lastPt.x.toFixed(0) : 'null'}`,
        `  y: ${lastPt ? lastPt.y.toFixed(0) : 'null'}`,
    ];

    info.forEach((line, i) => {
        ctx.fillText(line, infoX + 15 * scale, infoY + 50 * scale + i * 16 * scale);
    });

    // SVG string (truncated)
    ctx.fillStyle = '#888';
    ctx.font = `${11 * scale}px monospace`;
    ctx.fillText('toSVGString():', width * 0.1, height - 60 * scale);
    ctx.fillStyle = '#4ecdc4';
    const maxLen = Math.floor(width / (7 * scale));
    const truncated = svgStr.length > maxLen ? svgStr.substring(0, maxLen) + '...' : svgStr;
    ctx.fillText(truncated, width * 0.1, height - 40 * scale);
}

// === Demo 7: Transform & Offset ===
function drawTransformOffset() {
    const cy = height / 2;
    const spacing = width / 7;
    const shapeR = 40 * scale;

    // Original shape factory
    function makeOriginal() {
        const p = new Path2D();
        p.addCircle(0, 0, shapeR);
        p.addCircle(shapeR * 0.75, 0, shapeR * 0.5);
        p.addCircle(-shapeR * 0.75, 0, shapeR * 0.5);
        return p;
    }

    // Position original
    const orig = new Path2D();
    orig.addPath(makeOriginal());
    orig.offset(spacing, cy);

    ctx.fillStyle = '#ff6b6b';
    ctx.fill(orig);
    ctx.fillStyle = '#fff';
    ctx.font = `${12 * scale}px sans-serif`;
    ctx.textAlign = 'center';
    ctx.fillText('Original', spacing, cy + 80 * scale);

    // Offset
    const offsetPath = new Path2D();
    offsetPath.addPath(makeOriginal());
    offsetPath.offset(spacing * 2, cy);

    ctx.fillStyle = '#4ecdc4';
    ctx.fill(offsetPath);
    ctx.fillText('offset()', spacing * 2, cy + 80 * scale);

    // Scale transform
    const scaled = new Path2D();
    scaled.addPath(makeOriginal());
    scaled.transform(1.5, 0, 0, 1.5, spacing * 3, cy);

    ctx.fillStyle = '#feca57';
    ctx.fill(scaled);
    ctx.fillText('scale 1.5x', spacing * 3, cy + 100 * scale);

    // Rotate transform
    const angle = animationTime * 0.02;
    const rotated = new Path2D();
    rotated.addPath(makeOriginal());
    const cos = Math.cos(angle), sin = Math.sin(angle);
    rotated.transform(cos, sin, -sin, cos, spacing * 4, cy);

    ctx.fillStyle = '#9b59b6';
    ctx.fill(rotated);
    ctx.fillText('rotate()', spacing * 4, cy + 80 * scale);

    // Skew transform
    const skewed = new Path2D();
    skewed.addPath(makeOriginal());
    skewed.transform(1, 0.3, 0.3, 1, spacing * 5, cy);

    ctx.fillStyle = '#3498db';
    ctx.fill(skewed);
    ctx.fillText('skew', spacing * 5, cy + 80 * scale);

    // Reverse
    const reversePath = new Path2D();
    const triSize = 30 * scale;
    reversePath.moveTo(0, -triSize);
    reversePath.lineTo(triSize, triSize);
    reversePath.lineTo(-triSize, triSize);
    reversePath.closePath();
    reversePath.offset(spacing * 6, cy);

    ctx.strokeStyle = '#e74c3c';
    ctx.lineWidth = 3 * scale;
    ctx.stroke(reversePath);

    reversePath.reverse();
    ctx.setLineDash([5 * scale, 5 * scale]);
    ctx.strokeStyle = '#2ecc71';
    ctx.stroke(reversePath);
    ctx.setLineDash([]);
    ctx.fillStyle = '#fff';
    ctx.fillText('reverse()', spacing * 6, cy + 80 * scale);
}

// === Demo 8: Complex Shapes ===
function drawComplexShapes() {
    const cy = height / 2;
    const spacing = width / 4;
    const shapeSize = Math.min(width, height) * 0.12;

    // Gear shape using boolean operations
    const gearX = spacing;
    const outerRing = new Path2D();
    outerRing.addCircle(gearX, cy, shapeSize);

    const innerRing = new Path2D();
    innerRing.addCircle(gearX, cy, shapeSize * 0.5);

    // Create gear teeth
    const teeth = new Path2D();
    for (let i = 0; i < 12; i++) {
        const angle = (i / 12) * Math.PI * 2;
        const tooth = new Path2D();
        tooth.rect(-shapeSize * 0.1, -shapeSize * 1.2, shapeSize * 0.2, shapeSize * 0.4);
        tooth.transform(Math.cos(angle), Math.sin(angle), -Math.sin(angle), Math.cos(angle), gearX, cy);
        teeth.addPath(tooth);
    }

    // Combine: (outer + teeth) - inner
    let gear = Path2D.unite(outerRing, teeth);
    if (gear) {
        gear = Path2D.subtract(gear, innerRing);
        if (gear) {
            // Animate rotation
            const rotated = new Path2D();
            const angle = animationTime * 0.01;
            const cos = Math.cos(angle), sin = Math.sin(angle);
            rotated.addPath(gear);
            rotated.transform(cos, sin, -sin, cos, gearX * (1 - cos) + cy * sin, cy * (1 - cos) - gearX * sin);

            ctx.fillStyle = '#e67e22';
            ctx.fill(rotated);
        }
    }
    ctx.fillStyle = '#fff';
    ctx.font = `${12 * scale}px sans-serif`;
    ctx.textAlign = 'center';
    ctx.fillText('Gear (boolean ops)', gearX, cy + shapeSize + 40 * scale);

    // Donut chart using arcs
    const donutX = spacing * 2;
    const slices = [0.3, 0.25, 0.2, 0.15, 0.1];
    const colors = ['#ff6b6b', '#4ecdc4', '#feca57', '#9b59b6', '#3498db'];
    let startAngle = -Math.PI / 2;

    slices.forEach((slice, i) => {
        const sweepAngle = slice * Math.PI * 2;
        const slicePath = new Path2D();

        // Create pie slice
        slicePath.moveTo(donutX, cy);
        slicePath.arc(donutX, cy, shapeSize, startAngle, startAngle + sweepAngle);
        slicePath.closePath();

        // Subtract inner circle for donut effect
        const inner = new Path2D();
        inner.addCircle(donutX, cy, shapeSize * 0.5);

        const donutSlice = Path2D.subtract(slicePath, inner);
        if (donutSlice) {
            ctx.fillStyle = colors[i];
            ctx.fill(donutSlice);
        }

        startAngle += sweepAngle;
    });
    ctx.fillStyle = '#fff';
    ctx.fillText('Donut Chart', donutX, cy + shapeSize + 40 * scale);

    // Speech bubble using path operations
    const bubbleX = spacing * 3;
    const bubbleW = shapeSize * 2.5;
    const bubbleH = shapeSize * 1.25;
    const bubble = new Path2D();
    bubble.roundRect(bubbleX - bubbleW / 2, cy - bubbleH / 2, bubbleW, bubbleH, 15 * scale);

    // Add tail
    const tail = new Path2D();
    tail.moveTo(bubbleX - bubbleW * 0.25, cy + bubbleH / 2);
    tail.lineTo(bubbleX - bubbleW * 0.35, cy + bubbleH / 2 + shapeSize * 0.5);
    tail.lineTo(bubbleX - bubbleW * 0.05, cy + bubbleH / 2);
    tail.closePath();

    const speechBubble = Path2D.unite(bubble, tail);
    if (speechBubble) {
        ctx.fillStyle = '#fff';
        ctx.fill(speechBubble);
        ctx.strokeStyle = '#333';
        ctx.lineWidth = 2 * scale;
        ctx.stroke(speechBubble);

        ctx.fillStyle = '#333';
        ctx.font = `${14 * scale}px sans-serif`;
        ctx.fillText('Hello Path2D!', bubbleX, cy + 5 * scale);
    }
    ctx.fillStyle = '#fff';
    ctx.font = `${12 * scale}px sans-serif`;
    ctx.fillText('Speech Bubble', bubbleX, cy + shapeSize + 40 * scale);
}

// Main render loop
function render(timestamp) {
    // Update dimensions in case window was resized
    width = ctx.canvas.width;
    height = ctx.canvas.height;

    // Calculate scale factor based on window size
    scale = Math.min(width / REF_WIDTH, height / REF_HEIGHT);

    animationTime = timestamp;

    // Clear
    ctx.fillStyle = '#16213e';
    ctx.fillRect(0, 0, width, height);

    // Draw current demo
    drawHeader();
    demos[currentDemo].fn();

    requestAnimationFrame(render);
}

// Start
init();
requestAnimationFrame(render);
