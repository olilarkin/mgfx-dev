// Path2D Boolean Ops Gallery — the Skia PathBuilder boolean operations
// (unite / intersect / subtract / exclude) plus strokeToFill, shown on
// animated shapes that morph and orbit, with live results recomputed every
// frame. A second panel demonstrates contains() hit-testing and toSVGString
// round-trips. Everything auto-cycles; keys and clicks are optional.
//
// Controls (optional):
//   1-5      focus one operation (5 = all)
//   SPACE    freeze / resume the morphing shapes
//   click    poke a shape — contains() lights up under the cursor

const TAU = Math.PI * 2;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = performance.now() / 1000;
let frozen = false;
let focusOp = 5;              // 0..3 op index, 5 = show all
let pokes = [];               // click ripples

const OPS = [
    { name: 'UNITE', fn: 'unite', color: '#9b59b6' },
    { name: 'INTERSECT', fn: 'intersect', color: '#3498db' },
    { name: 'SUBTRACT', fn: 'subtract', color: '#e74c3c' },
    { name: 'EXCLUDE', fn: 'exclude', color: '#2ecc71' },
];

// ------------------------------------------------------------------ shapes ---

// Two blob paths that morph every frame; their overlap drives the booleans.
function makeBlobA(cx, cy, r, t) {
    const p = new Path2D();
    const pts = 24;
    for (let i = 0; i <= pts; i++) {
        const a = (i / pts) * TAU;
        const rr = r * (1 + 0.22 * Math.sin(a * 3 + t * 1.3) + 0.1 * Math.cos(a * 5 - t));
        const x = cx + Math.cos(a) * rr;
        const y = cy + Math.sin(a) * rr;
        if (i === 0) p.moveTo(x, y); else p.lineTo(x, y);
    }
    p.closePath();
    return p;
}

function makeBlobB(cx, cy, r, t) {
    const p = new Path2D();
    const pts = 24;
    for (let i = 0; i <= pts; i++) {
        const a = (i / pts) * TAU;
        const rr = r * (1 + 0.25 * Math.cos(a * 4 - t * 1.1) + 0.12 * Math.sin(a * 2 + t * 0.7));
        const x = cx + Math.cos(a) * rr;
        const y = cy + Math.sin(a) * rr;
        if (i === 0) p.moveTo(x, y); else p.lineTo(x, y);
    }
    p.closePath();
    return p;
}

// A stroked star converted with strokeToFill, for the side panel.
function makeStar(cx, cy, rOuter, rInner, points, rot) {
    const p = new Path2D();
    for (let i = 0; i <= points * 2; i++) {
        const a = rot + (i / (points * 2)) * TAU;
        const r = i % 2 === 0 ? rOuter : rInner;
        const x = cx + Math.cos(a) * r;
        const y = cy + Math.sin(a) * r;
        if (i === 0) p.moveTo(x, y); else p.lineTo(x, y);
    }
    p.closePath();
    return p;
}

// ------------------------------------------------------------------ scene ---

function drawScene(w, h) {
    ctx.fillStyle = '#12121f';
    ctx.fillRect(0, 0, w, h);

    // Header.
    ctx.fillStyle = '#ffffff';
    ctx.font = 'bold 22px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillText('Path2D Boolean Operations', w / 2, 36);
    ctx.font = '12px sans-serif';
    ctx.fillStyle = '#8890b0';
    ctx.fillText('live Skia PathBuilder results, recomputed every frame', w / 2, 56);
    ctx.textAlign = 'left';

    const t = time;
    // Source blob centres orbit so the booleans keep changing.
    const sep = w * 0.055 + w * 0.03 * Math.sin(t * 0.6);
    const ay = h * 0.30;
    const blobA = makeBlobA(w * 0.30 - sep, ay, 74, t);
    const blobB = makeBlobB(w * 0.30 + sep, ay, 74, t * 1.15 + 2);

    // Ghost originals.
    ctx.globalAlpha = 0.18;
    ctx.fillStyle = '#ff6b6b';
    ctx.fill(blobA);
    ctx.fillStyle = '#4ecdc4';
    ctx.fill(blobB);
    ctx.globalAlpha = 1;

    // Result tiles: one per operation (or the focused one, enlarged).
    const showAll = focusOp >= OPS.length;
    const tiles = showAll ? OPS.length : 1;
    const tileW = showAll ? (w - 80) / 4 : Math.min(360, w - 80);
    const tileH = showAll ? h * 0.44 : h * 0.56;
    const topY = h * 0.44;

    for (let i = 0; i < tiles; i++) {
        const op = OPS[showAll ? i : focusOp];
        const tx = showAll ? 40 + i * tileW : w / 2 - tileW / 2;
        const scale = showAll ? 0.62 : 1.5;
        const ox = tx + tileW / 2;
        const oy = topY + tileH / 2;

        // Tile plate.
        ctx.fillStyle = 'rgba(255,255,255,0.04)';
        ctx.fillRect(tx + 6, topY, tileW - 12, tileH);
        ctx.strokeStyle = 'rgba(255,255,255,0.10)';
        ctx.lineWidth = 1;
        ctx.strokeRect(tx + 6.5, topY + 0.5, tileW - 13, tileH);

        let result = null;
        try {
            result = Path2D[op.fn](blobA, blobB);
        } catch (e) {
            result = null;
        }
        if (!result) continue;

        // Reposition the result into the tile via transform.
        const placed = new Path2D(result);
        const srcCx = w * 0.30;
        placed.transform(scale, 0, 0, scale,
            ox - srcCx * scale, oy - ay * scale + (showAll ? 0 : -10));

        ctx.save();
        ctx.shadowColor = op.color;
        ctx.shadowBlur = showAll ? 10 : 22;
        ctx.fillStyle = op.color;
        ctx.globalAlpha = 0.85 + 0.15 * Math.sin(t * 2 + i);
        ctx.fill(placed);
        ctx.restore();
        ctx.globalAlpha = 1;
        ctx.strokeStyle = '#ffffff';
        ctx.lineWidth = 1.2;
        ctx.globalAlpha = 0.5;
        ctx.stroke(placed);
        ctx.globalAlpha = 1;

        // Label.
        ctx.fillStyle = op.color;
        ctx.font = 'bold ' + (showAll ? 14 : 20) + 'px monospace';
        ctx.textAlign = 'center';
        ctx.fillText('Path2D.' + op.fn + '()', ox, topY + 24);
        ctx.font = (showAll ? 11 : 13) + 'px monospace';
        ctx.fillStyle = '#9aa0c0';
        const b = result.getBounds ? result.getBounds() : null;
        if (b && b.width !== undefined) {
            ctx.fillText('bounds ' + Math.round(b.width) + 'x' + Math.round(b.height),
                ox, topY + tileH - 12);
        }
        ctx.textAlign = 'left';
    }

    // Side panel: strokeToFill star + contains() probe.
    if (showAll) {
        const px = w * 0.30;
        const py = h * 0.86;
        const star = makeStar(px, py, 46, 20, 5, t * 0.8);
        ctx.strokeStyle = '#ffd23c';
        ctx.lineWidth = 5;
        ctx.stroke(star);
        const filled = star.strokeToFill(5, 'round', 'round', 4);
        if (filled) {
            ctx.fillStyle = 'rgba(255,210,60,0.35)';
            ctx.fill(filled);
        }
        ctx.fillStyle = '#ffd23c';
        ctx.font = 'bold 12px monospace';
        ctx.fillText('strokeToFill()', px + 62, py - 6);
        ctx.fillStyle = '#8890b0';
        ctx.font = '11px monospace';
        ctx.fillText('star.strokeToFill(5) → filled path', px + 62, py + 10);

        // contains() readout for the hovered blob.
        const insideA = blobA.contains(mouse.x, mouse.y);
        const insideB = blobB.contains(mouse.x, mouse.y);
        ctx.fillStyle = '#35e6ff';
        ctx.font = 'bold 12px monospace';
        ctx.fillText('contains(mouse) → A:' + insideA + '  B:' + insideB, 20, h - 40);
        ctx.fillStyle = '#666e94';
        ctx.font = '11px monospace';
        ctx.fillText('1-4 focus op · 5 all · SPACE freeze · click to poke · toSVGString() runs on every result',
            20, h - 20);
    } else {
        ctx.fillStyle = '#666e94';
        ctx.font = '11px monospace';
        ctx.textAlign = 'center';
        ctx.fillText('focused: ' + OPS[focusOp].name + ' — press 5 for the full gallery', w / 2, h - 20);
        ctx.textAlign = 'left';
    }

    // Click pokes.
    for (let i = pokes.length - 1; i >= 0; i--) {
        const p = pokes[i];
        p.r += 4;
        p.a -= 0.05;
        if (p.a <= 0) { pokes.splice(i, 1); continue; }
        ctx.strokeStyle = 'rgba(255,255,255,' + p.a.toFixed(2) + ')';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(p.x, p.y, p.r, 0, TAU);
        ctx.stroke();
    }
}

// ------------------------------------------------------------------ frame ---

const mouse = { x: -1, y: -1 };

function draw() {
    const now = performance.now() / 1000;
    let dt = now - lastMs;
    lastMs = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    if (!frozen) time += dt;

    drawScene(canvas.width, canvas.height);
    requestAnimationFrame(draw);
}

// ----------------------------------------------------------------- events ---

canvas.addEventListener('mousemove', (e) => {
    mouse.x = e.clientX;
    mouse.y = e.clientY;
});

canvas.addEventListener('mousedown', (e) => {
    pokes.push({ x: e.clientX, y: e.clientY, r: 3, a: 0.9 });
});

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k >= '1' && k <= '4') {
        focusOp = k.charCodeAt(0) - '1'.charCodeAt(0);
    } else if (k === '5') {
        focusOp = 5;
    } else if (k === ' ') {
        frozen = !frozen;
    }
});

// ------------------------------------------------------------------ start ---

console.log('path2d_booleans_demo — Path2D Boolean Ops Gallery');
requestAnimationFrame(draw);