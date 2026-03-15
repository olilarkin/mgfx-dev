// SVG Knob Demo
// Demonstrates SVGKnob widgets rendered from inline SVG

const WIDTH = ctx.canvas.width;
const HEIGHT = ctx.canvas.height;

// Inline SVG knob graphic - circle with indicator line
const knobSVG = SVGImage.fromString(`
<svg xmlns="http://www.w3.org/2000/svg" width="60" height="60" viewBox="0 0 60 60">
  <circle cx="30" cy="30" r="28" fill="#2C3E50" stroke="#555" stroke-width="2"/>
  <circle cx="30" cy="30" r="22" fill="#34495E"/>
  <line x1="30" y1="30" x2="30" y2="8" stroke="#ECF0F1" stroke-width="3" stroke-linecap="round"/>
</svg>
`);

const knobs = [];
const values = [0.75, 0.5, 0.3, 0.8, 0.6, 0.45];
const labels = ['VOL', 'PAN', 'TONE', 'DRIVE', 'REVERB', 'DELAY'];
const knobColors = ['#2ECC71', '#3498DB', '#E74C3C', '#F39C12', '#9B59B6', '#1ABC9C'];

function createKnobs() {
    const root = mgfx.root;
    const cols = 3;
    const startX = 60;
    const startY = 100;
    const spacingX = 120;
    const spacingY = 140;

    for (let i = 0; i < 6; i++) {
        const col = i % cols;
        const row = Math.floor(i / cols);
        const x = startX + col * spacingX;
        const y = startY + row * spacingY;

        const knob = root.createSVGKnob({
            x: x, y: y,
            width: 70, height: 70,
            svg: knobSVG,
            rotationRange: 270,
            startAngle: -135
        });

        knob.value = values[i];
        knob.tag = i + 1;

        const idx = i;
        knob.onValueChange = (value) => {
            values[idx] = value;
        };

        knobs.push(knob);
    }
}

function draw() {
    // Background
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(0, 0, WIDTH, HEIGHT);

    // Title
    ctx.font = 'bold 24px sans-serif';
    ctx.fillStyle = '#4ECDC4';
    ctx.textAlign = 'left';
    ctx.fillText('SVG Knob Demo', 30, 40);

    ctx.font = '14px sans-serif';
    ctx.fillStyle = '#666';
    ctx.fillText('Drag to adjust - SVG knobs with rotation', 30, 60);

    // Labels and values
    const cols = 3;
    const startX = 60;
    const startY = 100;
    const spacingX = 120;
    const spacingY = 140;

    ctx.textAlign = 'center';

    for (let i = 0; i < 6; i++) {
        const col = i % cols;
        const row = Math.floor(i / cols);
        const cx = startX + col * spacingX + 35;
        const y = startY + row * spacingY;

        // Label
        ctx.font = 'bold 12px sans-serif';
        ctx.fillStyle = knobColors[i];
        ctx.fillText(labels[i], cx, y + 85);

        // Value
        ctx.font = '11px monospace';
        ctx.fillStyle = '#aaa';
        ctx.fillText(`${(values[i] * 100).toFixed(0)}%`, cx, y + 100);
    }
}

createKnobs();

function loop() {
    draw();
    requestAnimationFrame(loop);
}

console.log('SVG Knob Demo - Drag knobs to change values');
requestAnimationFrame(loop);
