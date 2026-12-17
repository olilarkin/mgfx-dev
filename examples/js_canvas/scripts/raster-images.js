// Raster Images Demo - MGFX JavaScript Canvas
// Demonstrates Image loading, drawImage(), and createPattern()

// Demo state
let width, height;
let logoImage = null;
let patternImage = null;
let logoLoaded = false;
let patternLoaded = false;
let errorMessage = null;
let animTime = 0;

// Initialize
function init() {
    width = ctx.canvas.width;
    height = ctx.canvas.height;

    // res:// paths are looked up from this script's folder: the images are in
    // images/ next to it

    // Load main logo image
    logoImage = new Image();
    logoImage.onload = () => {
        console.log('Logo loaded:', logoImage.width, 'x', logoImage.height);
        logoLoaded = true;
    };
    logoImage.onerror = (err) => {
        console.error('Failed to load logo:', err);
        errorMessage = 'Logo image not found. Place an image at res://images/logo.png';
    };
    logoImage.src = 'res://images/logo.png';

    // Load pattern image
    patternImage = new Image();
    patternImage.onload = () => {
        console.log('Pattern loaded:', patternImage.width, 'x', patternImage.height);
        patternLoaded = true;
    };
    patternImage.onerror = () => {
        console.warn('Pattern image not found, will use generated pattern');
    };
    patternImage.src = 'res://images/pattern.png';
}

// Draw a placeholder/fallback pattern
function drawPlaceholderPattern(x, y, w, h) {
    ctx.save();
    ctx.beginPath();
    ctx.rect(x, y, w, h);
    ctx.clip();

    // Checkerboard pattern
    const size = 20;
    for (let py = y; py < y + h; py += size) {
        for (let px = x; px < x + w; px += size) {
            const isEven = ((Math.floor((px - x) / size) + Math.floor((py - y) / size)) % 2) === 0;
            ctx.fillStyle = isEven ? '#444' : '#666';
            ctx.fillRect(px, py, size, size);
        }
    }
    ctx.restore();
}

// Draw a placeholder image representation
function drawPlaceholderImage(x, y, w, h, label) {
    // Background
    ctx.fillStyle = '#333';
    ctx.fillRect(x, y, w, h);

    // Border
    ctx.strokeStyle = '#666';
    ctx.lineWidth = 2;
    ctx.strokeRect(x, y, w, h);

    // Diagonal lines (image placeholder icon)
    ctx.strokeStyle = '#555';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(x, y);
    ctx.lineTo(x + w, y + h);
    ctx.moveTo(x + w, y);
    ctx.lineTo(x, y + h);
    ctx.stroke();

    // Label
    ctx.fillStyle = '#888';
    ctx.font = '12px monospace';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText(label, x + w / 2, y + h / 2);
}

// Draw a caption under something. It sets every text property it depends on,
// so it does not matter what was drawn before it.
/** @param {MGFX.Align} [align] */
function drawLabel(text, x, y, align = 'center', size = 10) {
    ctx.fillStyle = '#888';
    ctx.font = `${size}px monospace`;
    ctx.textAlign = align;
    ctx.textBaseline = 'top';
    ctx.fillText(text, x, y);
}

// Main render function
function render(timestamp) {
    // Update dimensions in case window was resized
    width = ctx.canvas.width;
    height = ctx.canvas.height;

    animTime = timestamp / 1000;

    // Clear background
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(0, 0, width, height);

    // Title
    ctx.fillStyle = '#fff';
    ctx.font = 'bold 24px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'top';
    ctx.fillText('Raster Images Demo', width / 2, 20);

    // Show error if any
    if (errorMessage) {
        ctx.fillStyle = '#ff6b6b';
        ctx.font = '14px sans-serif';
        ctx.fillText(errorMessage, width / 2, 55);
    }

    const startY = 90;
    const sectionHeight = (height - startY - 20) / 3;

    // === Section 1: Basic drawImage ===
    drawSection1(startY, sectionHeight);

    // === Section 2: Scaled and Cropped drawImage ===
    drawSection2(startY + sectionHeight, sectionHeight);

    // === Section 3: Patterns ===
    drawSection3(startY + sectionHeight * 2, sectionHeight);

    requestAnimationFrame(render);
}

function drawSection1(y, h) {
    const padding = 20;

    // Section title
    ctx.fillStyle = '#4ecdc4';
    ctx.font = 'bold 16px sans-serif';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'top';
    ctx.fillText('1. Basic drawImage(image, x, y)', padding, y);

    const imgY = y + 30;
    const imgSize = h - 70;

    if (!(logoLoaded && logoImage.complete)) {
        drawPlaceholderImage(padding, imgY, imgSize, imgSize, 'logo.png');
        drawLabel('Image not loaded', padding, imgY + imgSize + 8, 'left', 12);
        return;
    }

    // drawImage(image, x, y) draws an image at its own size. Scale the canvas
    // so that it fits the section, whatever size the image is.
    const scale = Math.min(1, imgSize / logoImage.naturalHeight);
    ctx.save();
    ctx.translate(padding, imgY);
    ctx.scale(scale, scale);
    ctx.drawImage(logoImage, 0, 0);
    ctx.restore();

    let info = `Natural size: ${logoImage.naturalWidth}x${logoImage.naturalHeight}`;
    if (scale < 1) info += `, canvas scaled to ${Math.round(scale * 100)}%`;
    drawLabel(info, padding, imgY + imgSize + 8, 'left', 12);

    // Animated bouncing image, at two thirds of that size so it has room to move
    const small = scale * 2 / 3;
    const smallWidth = logoImage.naturalWidth * small;
    const smallHeight = logoImage.naturalHeight * small;
    const bounceX = width / 2 + Math.sin(animTime * 2) * 50;
    const bounceY = imgY + (imgSize - smallHeight) / 2 * (1 + Math.cos(animTime * 3));
    ctx.save();
    ctx.translate(bounceX, bounceY);
    ctx.scale(small, small);
    ctx.drawImage(logoImage, 0, 0);
    ctx.restore();

    drawLabel('Animated position', width / 2 + smallWidth / 2, imgY + imgSize + 8, 'center', 12);
}

function drawSection2(y, h) {
    const padding = 20;

    // Section title
    ctx.fillStyle = '#4ecdc4';
    ctx.font = 'bold 16px sans-serif';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'top';
    ctx.fillText('2. Scaled & Cropped drawImage', padding, y);

    const imgY = y + 30;
    const boxSize = Math.min(80, h - 60);
    const loaded = logoLoaded && logoImage.complete;
    let xOffset = padding;

    // Scaled down
    if (loaded) {
        ctx.drawImage(logoImage, xOffset, imgY, boxSize, boxSize);
    } else {
        drawPlaceholderImage(xOffset, imgY, boxSize, boxSize, 'scaled');
    }
    drawLabel('Scaled', xOffset + boxSize / 2, imgY + boxSize + 5);

    xOffset += boxSize + 20;

    // Stretched wide
    if (loaded) {
        ctx.drawImage(logoImage, xOffset, imgY, boxSize * 2, boxSize);
    } else {
        drawPlaceholderImage(xOffset, imgY, boxSize * 2, boxSize, 'stretched');
    }
    drawLabel('Stretched', xOffset + boxSize, imgY + boxSize + 5);

    xOffset += boxSize * 2 + 20;

    // Cropped (source region)
    if (loaded) {
        // Draw center portion of image
        const sw = logoImage.naturalWidth / 2;
        const sh = logoImage.naturalHeight / 2;
        const sx = sw / 2;
        const sy = sh / 2;
        ctx.drawImage(logoImage, sx, sy, sw, sh, xOffset, imgY, boxSize, boxSize);
    } else {
        drawPlaceholderImage(xOffset, imgY, boxSize, boxSize, 'cropped');
    }
    drawLabel('Cropped', xOffset + boxSize / 2, imgY + boxSize + 5);

    xOffset += boxSize + 20;

    // Rotated (using transform)
    ctx.save();
    const rotX = xOffset + boxSize / 2;
    const rotY = imgY + boxSize / 2;
    ctx.translate(rotX, rotY);
    ctx.rotate(animTime);
    if (loaded) {
        ctx.drawImage(logoImage, -boxSize / 2, -boxSize / 2, boxSize, boxSize);
    } else {
        drawPlaceholderImage(-boxSize / 2, -boxSize / 2, boxSize, boxSize, 'rotated');
    }
    ctx.restore();
    drawLabel('Rotated', xOffset + boxSize / 2, imgY + boxSize + 5);
}

function drawSection3(y, h) {
    const padding = 20;

    // Section title
    ctx.fillStyle = '#4ecdc4';
    ctx.font = 'bold 16px sans-serif';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'top';
    ctx.fillText('3. createPattern(image, repetition)', padding, y);

    const boxY = y + 30;
    const boxSize = Math.min(100, h - 50);
    const loaded = patternLoaded && patternImage.complete;
    let xOffset = padding;

    /** @type {MGFX.Repetition[]} */
    const repetitions = ['repeat', 'repeat-x', 'repeat-y', 'no-repeat'];

    for (const rep of repetitions) {
        const pattern = loaded ? ctx.createPattern(patternImage, rep) : null;
        if (pattern) {
            // What the pattern does not cover: all but a row, a column or
            // one tile when it does not repeat both ways
            ctx.fillStyle = '#22263a';
            ctx.fillRect(xOffset, boxY, boxSize, boxSize);

            // A pattern starts at the origin, not at the shape it fills:
            // move the origin to the box
            ctx.save();
            ctx.translate(xOffset, boxY);
            ctx.fillStyle = pattern;
            ctx.fillRect(0, 0, boxSize, boxSize);
            ctx.restore();
        } else {
            // Draw placeholder pattern
            drawPlaceholderPattern(xOffset, boxY, boxSize, boxSize);
        }

        // Border
        ctx.strokeStyle = '#4ecdc4';
        ctx.lineWidth = 1;
        ctx.strokeRect(xOffset, boxY, boxSize, boxSize);

        drawLabel(rep, xOffset + boxSize / 2, boxY + boxSize + 5);

        xOffset += boxSize + 15;
    }

    // Instructions
    ctx.fillStyle = '#666';
    ctx.font = '11px sans-serif';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'middle';
    const instructions = loaded
        ? 'Pattern loaded from res://images/pattern.png'
        : 'Place a small tile image at res://images/pattern.png';
    ctx.fillText(instructions, xOffset + 10, boxY + boxSize / 2);
}

// Handle window resize
canvas.addEventListener('resize', (e) => {
    width = e.width;
    height = e.height;
    console.log('Resized to', width, 'x', height);
});

// Start
init();
requestAnimationFrame(render);
