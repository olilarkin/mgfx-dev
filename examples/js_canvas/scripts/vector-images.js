// Vector Images Demo - MGFX JavaScript Canvas SVG Example
// Demonstrates SVGImage loading and rendering on canvas

// Inline SVG definitions for demo (no external files needed)
const STAR_SVG = `
<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100" viewBox="0 0 100 100">
  <polygon points="50,5 61,40 98,40 68,62 79,97 50,75 21,97 32,62 2,40 39,40"
           fill="#FFD700" stroke="#DAA520" stroke-width="2"/>
</svg>`;

const HEART_SVG = `
<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100" viewBox="0 0 100 100">
  <path d="M50,88 C25,65 5,50 5,30 C5,15 18,5 32,5 C42,5 50,12 50,12
           C50,12 58,5 68,5 C82,5 95,15 95,30 C95,50 75,65 50,88 Z"
        fill="#FF6B6B" stroke="#CC5555" stroke-width="2"/>
</svg>`;

const GEAR_SVG = `
<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100" viewBox="0 0 100 100">
  <circle cx="50" cy="50" r="20" fill="none" stroke="#4ECDC4" stroke-width="8"/>
  <g fill="#4ECDC4">
    <rect x="46" y="5" width="8" height="20" rx="2"/>
    <rect x="46" y="75" width="8" height="20" rx="2"/>
    <rect x="5" y="46" width="20" height="8" rx="2"/>
    <rect x="75" y="46" width="20" height="8" rx="2"/>
    <rect x="18" y="18" width="8" height="20" rx="2" transform="rotate(45 22 28)"/>
    <rect x="74" y="18" width="8" height="20" rx="2" transform="rotate(-45 78 28)"/>
    <rect x="18" y="62" width="8" height="20" rx="2" transform="rotate(-45 22 72)"/>
    <rect x="74" y="62" width="8" height="20" rx="2" transform="rotate(45 78 72)"/>
  </g>
</svg>`;

const ARROW_SVG = `
<svg xmlns="http://www.w3.org/2000/svg" width="80" height="40" viewBox="0 0 80 40">
  <path d="M5,20 L55,20 L55,10 L75,20 L55,30 L55,20"
        fill="#5F27CD" stroke="#4A1FA0" stroke-width="2" stroke-linejoin="round"/>
</svg>`;

// Animation state
let time = 0;
let svgImages = {};
let loaded = false;
let loadError = null;

// Initialize SVG images
async function initSVGs() {
    try {
        // Create SVGs from inline strings
        svgImages.star = SVGImage.fromString(STAR_SVG);
        svgImages.heart = SVGImage.fromString(HEART_SVG);
        svgImages.gear = SVGImage.fromString(GEAR_SVG);
        svgImages.arrow = SVGImage.fromString(ARROW_SVG);

        console.log('SVG images loaded successfully');
        console.log('  Star: ' + svgImages.star.width + 'x' + svgImages.star.height);
        console.log('  Heart: ' + svgImages.heart.width + 'x' + svgImages.heart.height);
        console.log('  Gear: ' + svgImages.gear.width + 'x' + svgImages.gear.height);
        console.log('  Arrow: ' + svgImages.arrow.width + 'x' + svgImages.arrow.height);

        loaded = true;
    } catch (e) {
        loadError = e.message;
        console.error('Failed to load SVGs: ' + e.message);
    }
}

// Draw the demo
function draw() {
    const width = ctx.canvas.width;
    const height = ctx.canvas.height;

    // Background gradient
    const bgGradient = ctx.createLinearGradient(0, 0, 0, height);
    bgGradient.addColorStop(0, '#1a1a2e');
    bgGradient.addColorStop(1, '#16213e');
    ctx.fillStyle = bgGradient;
    ctx.fillRect(0, 0, width, height);

    // Title
    ctx.font = 'bold 32px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = '#FFFFFF';
    ctx.fillText('SVGImage Demo', width / 2, 50);

    ctx.font = '16px sans-serif';
    ctx.fillStyle = 'rgba(255, 255, 255, 0.6)';
    ctx.fillText('Loading and rendering SVG vector graphics', width / 2, 80);

    if (loadError) {
        ctx.fillStyle = '#FF6B6B';
        ctx.fillText('Error: ' + loadError, width / 2, height / 2);
        return;
    }

    if (!loaded) {
        ctx.fillStyle = '#4ECDC4';
        ctx.fillText('Loading SVGs...', width / 2, height / 2);
        return;
    }

    // Section 1: Original size
    drawSection(120, 'Original Size (intrinsic dimensions)', () => {
        const startX = width / 2 - 200;
        ctx.drawSVG(svgImages.star, startX, 0);
        ctx.drawSVG(svgImages.heart, startX + 110, 0);
        ctx.drawSVG(svgImages.gear, startX + 220, 0);
        ctx.drawSVG(svgImages.arrow, startX + 330, 30);
    });

    // Section 2: Scaled sizes
    drawSection(260, 'Scaled (50x50, 75x75, 40x40)', () => {
        const startX = width / 2 - 150;
        ctx.drawSVG(svgImages.star, startX, 0, 50, 50);
        ctx.drawSVG(svgImages.heart, startX + 70, 0, 75, 75);
        ctx.drawSVG(svgImages.gear, startX + 160, 15, 40, 40);
        ctx.drawSVG(svgImages.arrow, startX + 220, 25, 100, 30);
    });

    // Section 3: Animated rotation using canvas transform
    drawSection(400, 'Animated with Canvas Transforms', () => {
        const centerX = width / 2;

        // Spinning gear
        ctx.save();
        ctx.translate(centerX - 100, 50);
        ctx.rotate(time * 0.02);
        ctx.translate(-50, -50);
        ctx.drawSVG(svgImages.gear, 0, 0);
        ctx.restore();

        // Pulsing heart
        const heartScale = 0.8 + Math.sin(time * 0.05) * 0.2;
        ctx.save();
        ctx.translate(centerX, 50);
        ctx.scale(heartScale, heartScale);
        ctx.translate(-40, -40);
        ctx.drawSVG(svgImages.heart, 0, 0, 80, 80);
        ctx.restore();

        // Rotating star
        ctx.save();
        ctx.translate(centerX + 100, 50);
        ctx.rotate(-time * 0.03);
        ctx.translate(-40, -40);
        ctx.drawSVG(svgImages.star, 0, 0, 80, 80);
        ctx.restore();
    });

    // Section 4: Grid of scaled SVGs
    drawSection(540, 'Tiled Pattern (various sizes)', () => {
        const startX = width / 2 - 200;
        const sizes = [25, 35, 45, 35, 25];
        const svgs = [svgImages.star, svgImages.heart, svgImages.gear, svgImages.heart, svgImages.star];

        for (let i = 0; i < 5; i++) {
            const size = sizes[i];
            const x = startX + i * 85 + (45 - size) / 2;
            const y = (70 - size) / 2;

            // Add subtle animation offset
            const yOffset = Math.sin(time * 0.03 + i * 0.5) * 5;

            ctx.drawSVG(svgs[i], x, y + yOffset, size, size);
        }
    });

    // Footer
    ctx.font = '14px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = 'rgba(255, 255, 255, 0.4)';
    ctx.fillText('SVGImage.fromString() | ctx.drawSVG(svg, x, y, [width, height])', width / 2, height - 20);
}

// Helper to draw labeled sections
function drawSection(y, label, drawFunc) {
    const width = ctx.canvas.width;

    // Section label
    ctx.font = '14px sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = '#4ECDC4';
    ctx.fillText(label, 30, y);

    // Section content area
    ctx.save();
    ctx.translate(0, y + 10);
    drawFunc();
    ctx.restore();
}

// Main loop
function gameLoop(timestamp) {
    time = timestamp * 0.1;
    draw();
    requestAnimationFrame(gameLoop);
}

// Start
console.log('Vector Images demo starting...');
console.log('Demonstrating SVGImage API for loading and rendering SVGs');
initSVGs();
requestAnimationFrame(gameLoop);
