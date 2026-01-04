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
    const imgSize = h - 50;

    if (logoLoaded && logoImage.complete) {
        // Draw the image at natural size
        ctx.drawImage(logoImage, padding, imgY);

        // Info text
        ctx.fillStyle = '#888';
        ctx.font = '12px monospace';
        ctx.fillText(`Natural size: ${logoImage.naturalWidth}x${logoImage.naturalHeight}`, padding, imgY + imgSize + 10);
    } else {
        drawPlaceholderImage(padding, imgY, imgSize, imgSize, 'logo.png');
        ctx.fillStyle = '#888';
        ctx.font = '12px monospace';
        ctx.fillText('Image not loaded', padding, imgY + imgSize + 10);
    }

    // Animated bouncing image
    if (logoLoaded && logoImage.complete) {
        const bounceX = width / 2 + Math.sin(animTime * 2) * 50;
        const bounceY = imgY + imgSize / 2 + Math.cos(animTime * 3) * 30 - logoImage.height / 2;
        ctx.drawImage(logoImage, bounceX, bounceY);

        ctx.fillStyle = '#888';
        ctx.font = '12px monospace';
        ctx.textAlign = 'center';
        ctx.fillText('Animated position', width / 2 + 50, imgY + imgSize + 10);
    }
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
    let xOffset = padding;

    // Scaled down
    if (logoLoaded && logoImage.complete) {
        ctx.drawImage(logoImage, xOffset, imgY, boxSize, boxSize);
    } else {
        drawPlaceholderImage(xOffset, imgY, boxSize, boxSize, 'scaled');
    }
    ctx.fillStyle = '#888';
    ctx.font = '10px monospace';
    ctx.textAlign = 'center';
    ctx.fillText('Scaled', xOffset + boxSize / 2, imgY + boxSize + 5);

    xOffset += boxSize + 20;

    // Stretched wide
    if (logoLoaded && logoImage.complete) {
        ctx.drawImage(logoImage, xOffset, imgY, boxSize * 2, boxSize);
    } else {
        drawPlaceholderImage(xOffset, imgY, boxSize * 2, boxSize, 'stretched');
    }
    ctx.fillText('Stretched', xOffset + boxSize, imgY + boxSize + 5);

    xOffset += boxSize * 2 + 20;

    // Cropped (source region)
    if (logoLoaded && logoImage.complete) {
        // Draw center portion of image
        const sw = logoImage.naturalWidth / 2;
        const sh = logoImage.naturalHeight / 2;
        const sx = sw / 2;
        const sy = sh / 2;
        ctx.drawImage(logoImage, sx, sy, sw, sh, xOffset, imgY, boxSize, boxSize);
    } else {
        drawPlaceholderImage(xOffset, imgY, boxSize, boxSize, 'cropped');
    }
    ctx.fillText('Cropped', xOffset + boxSize / 2, imgY + boxSize + 5);

    xOffset += boxSize + 20;

    // Rotated (using transform)
    ctx.save();
    const rotX = xOffset + boxSize / 2;
    const rotY = imgY + boxSize / 2;
    ctx.translate(rotX, rotY);
    ctx.rotate(animTime);
    if (logoLoaded && logoImage.complete) {
        ctx.drawImage(logoImage, -boxSize / 2, -boxSize / 2, boxSize, boxSize);
    } else {
        drawPlaceholderImage(-boxSize / 2, -boxSize / 2, boxSize, boxSize, 'rotated');
    }
    ctx.restore();
    ctx.fillText('Rotated', xOffset + boxSize / 2, imgY + boxSize + 5);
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
    let xOffset = padding;

    const repetitions = ['repeat', 'repeat-x', 'repeat-y', 'no-repeat'];

    for (const rep of repetitions) {
        if (patternLoaded && patternImage.complete) {
            const pattern = ctx.createPattern(patternImage, rep);
            if (pattern) {
                ctx.fillStyle = pattern;
                ctx.fillRect(xOffset, boxY, boxSize, boxSize);
            }
        } else {
            // Draw placeholder pattern
            drawPlaceholderPattern(xOffset, boxY, boxSize, boxSize);
        }

        // Border
        ctx.strokeStyle = '#4ecdc4';
        ctx.lineWidth = 1;
        ctx.strokeRect(xOffset, boxY, boxSize, boxSize);

        // Label
        ctx.fillStyle = '#888';
        ctx.font = '10px monospace';
        ctx.textAlign = 'center';
        ctx.fillText(rep, xOffset + boxSize / 2, boxY + boxSize + 5);

        xOffset += boxSize + 15;
    }

    // Instructions
    ctx.fillStyle = '#666';
    ctx.font = '11px sans-serif';
    ctx.textAlign = 'left';
    const instructions = patternLoaded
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
