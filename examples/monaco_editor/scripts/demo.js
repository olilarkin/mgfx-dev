// ============================================================================
// MGFX Canvas 2D Demo - Edit and save to see changes!
// ============================================================================

// Load background shader from file
let backgroundShader = null;
try {
    backgroundShader = RuntimeShader.fromFile('background.sksl');
    console.log('Loaded background shader from file');
} catch (e) {
    console.error('Failed to load shader:', e.message);
}

// Initialize post-processing effects
postprocess.addEffect('vignette', {
    intensity: 0.8,   // Very obvious dark edges
    radius: 0.5,
    softness: 0.5
});

postprocess.addEffect('crt', {
    scanlineIntensity: 0.6,
    curvature: 0.04,
    chromaticAberration: 0.008
});

postprocess.addEffect('bloom', {
    threshold: 0.4,
    intensity: 2.5,
    blurPasses: 5
});

console.log('Post-processing effects enabled:', postprocess.getActiveEffects());

let t = 0;
let startTime = 0;

function draw(timestamp) {
    if (startTime === 0) startTime = timestamp;
    const time = (timestamp - startTime) / 1000.0;

    const w = ctx.canvas.width / 2;  // Right half only (editor on left)
    const h = ctx.canvas.height;

    // Update post-processing resolution to match canvas area
    postprocess.setResolution(w, h);

    // Draw shader background
    if (backgroundShader && backgroundShader.isValid) {
        backgroundShader.setUniform('iResolution', w, h);
        backgroundShader.setUniform('iTime', time);
        backgroundShader.drawFullscreen();
    } else {
        // Fallback solid color
        ctx.fillStyle = '#1e1e2e';
        ctx.fillRect(0, 0, w, h);
    }

    // -------------------------------------------------------------------------
    // SHAPES - Basic filled and stroked shapes
    // -------------------------------------------------------------------------

    // Filled rectangle
    ctx.fillStyle = '#f38ba8';  // Pink
    ctx.fillRect(50, 50, 80, 60);

    // Stroked rectangle
    ctx.strokeStyle = '#89b4fa';  // Blue
    ctx.lineWidth = 3;
    ctx.strokeRect(150, 50, 80, 60);

    // -------------------------------------------------------------------------
    // PATHS - Complex shapes with beginPath/closePath
    // -------------------------------------------------------------------------

    // Triangle
    ctx.fillStyle = '#a6e3a1';  // Green
    ctx.beginPath();
    ctx.moveTo(300, 110);
    ctx.lineTo(340, 50);
    ctx.lineTo(380, 110);
    ctx.closePath();
    ctx.fill();

    // Circle (animated)
    ctx.fillStyle = '#fab387';  // Peach
    ctx.beginPath();
    ctx.arc(
        w/2 + Math.cos(t) * 100,
        h/2 + Math.sin(t) * 50,
        40, 0, Math.PI * 2
    );
    ctx.fill();

    // -------------------------------------------------------------------------
    // TEXT - Font rendering
    // -------------------------------------------------------------------------

    ctx.fillStyle = '#cdd6f4';
    ctx.font = '16px sans-serif';
    ctx.fillText('Edit demo.js or background.sksl', 20, 30);

    ctx.font = 'bold 24px sans-serif';
    ctx.fillText('MGFX Canvas', 50, 180);

    // Centered text
    ctx.textAlign = 'center';
    ctx.font = '14px sans-serif';
    ctx.fillText('Press Escape to toggle editor', w/2, 220);
    ctx.textAlign = 'left';  // Reset

    // -------------------------------------------------------------------------
    // TRANSFORMS - save/restore, translate, rotate, scale
    // -------------------------------------------------------------------------

    ctx.save();
    ctx.translate(100, 300);
    ctx.rotate(t * 0.5);
    ctx.fillStyle = '#cba6f7';  // Mauve
    ctx.fillRect(-25, -25, 50, 50);
    ctx.restore();

    // Scaled shape
    ctx.save();
    ctx.translate(250, 300);
    ctx.scale(1 + Math.sin(t) * 0.3, 1 + Math.cos(t) * 0.3);
    ctx.fillStyle = '#f9e2af';  // Yellow
    ctx.beginPath();
    ctx.arc(0, 0, 30, 0, Math.PI * 2);
    ctx.fill();
    ctx.restore();

    // -------------------------------------------------------------------------
    // LINES & CURVES
    // -------------------------------------------------------------------------

    ctx.strokeStyle = '#94e2d5';  // Teal
    ctx.lineWidth = 2;
    ctx.lineCap = 'round';
    ctx.lineJoin = 'round';

    // Bezier curve
    ctx.beginPath();
    ctx.moveTo(50, 400);
    ctx.bezierCurveTo(100, 350, 200, 450, 250, 400);
    ctx.stroke();

    // Quadratic curve
    ctx.beginPath();
    ctx.moveTo(300, 400);
    ctx.quadraticCurveTo(350, 350 + Math.sin(t * 2) * 30, 400, 400);
    ctx.stroke();

    // -------------------------------------------------------------------------
    // TRANSPARENCY
    // -------------------------------------------------------------------------

    ctx.globalAlpha = 0.5;
    ctx.fillStyle = '#f38ba8';
    ctx.fillRect(50, 480, 100, 60);
    ctx.fillStyle = '#89b4fa';
    ctx.fillRect(100, 510, 100, 60);
    ctx.globalAlpha = 1.0;  // Reset

    t += 0.02;
    requestAnimationFrame(draw);
}

requestAnimationFrame(draw);
