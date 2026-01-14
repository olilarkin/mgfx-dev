// Multi-Window Demo
// Demonstrates creating and managing multiple windows from JavaScript

// State
let secondaryWindow = null;
let mouseX = 0, mouseY = 0;
let shapes = [];

// Get canvas dimensions
const width = ctx.canvas.width;
const height = ctx.canvas.height;

// Colors for shapes
const colors = ['#FF6B6B', '#4ECDC4', '#45B7D1', '#96CEB4', '#FFEAA7', '#DDA0DD', '#98D8C8'];

// Add a shape at click position
function addShape(x, y) {
    const shape = {
        x: x,
        y: y,
        radius: 20 + Math.random() * 30,
        color: colors[Math.floor(Math.random() * colors.length)],
        vx: (Math.random() - 0.5) * 4,
        vy: (Math.random() - 0.5) * 4
    };
    shapes.push(shape);
}

// Main canvas render
function draw() {
    const w = ctx.canvas.width;
    const h = ctx.canvas.height;

    // Clear
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(0, 0, w, h);

    // Title
    ctx.fillStyle = '#E8E8E8';
    ctx.font = '24px sans-serif';
    ctx.fillText('Multi-Window Demo', 20, 40);

    // Instructions
    ctx.font = '14px sans-serif';
    ctx.fillStyle = '#9E9E9E';
    ctx.fillText('Click to add shapes | W = toggle window | C = clear', 20, 70);
    ctx.fillText(`Shapes: ${shapes.length} | Windows: ${mgfx.getWindowCount()}`, 20, 95);

    // Update and draw shapes
    for (const shape of shapes) {
        // Bounce off walls
        shape.x += shape.vx;
        shape.y += shape.vy;
        if (shape.x < shape.radius || shape.x > w - shape.radius) shape.vx *= -1;
        if (shape.y < shape.radius || shape.y > h - shape.radius) shape.vy *= -1;

        // Draw
        ctx.fillStyle = shape.color;
        ctx.beginPath();
        ctx.arc(shape.x, shape.y, shape.radius, 0, Math.PI * 2);
        ctx.fill();
    }

    // Mouse indicator
    ctx.strokeStyle = '#4ECDC4';
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.arc(mouseX, mouseY, 10, 0, Math.PI * 2);
    ctx.stroke();

    requestAnimationFrame(draw);
}

// Secondary window state
let secondaryAngle = 0;
let secondaryMouseX = 0, secondaryMouseY = 0;

// Button definition
const closeButton = { x: 0, y: 0, width: 80, height: 30, label: 'Close' };

// Check if point is inside button
function isInsideButton(btn, x, y) {
    return x >= btn.x && x <= btn.x + btn.width &&
           y >= btn.y && y <= btn.y + btn.height;
}

// Render callback for secondary window
function renderSecondaryWindow(timestamp) {
    const w = secondaryWindow.width;
    const h = secondaryWindow.height;

    // Update button position (bottom center)
    closeButton.x = (w - closeButton.width) / 2;
    closeButton.y = h - closeButton.height - 15;

    // Dark gradient background
    ctx.fillStyle = '#2d2d44';
    ctx.fillRect(0, 0, w, h);

    // Animated spinning shapes
    const centerX = w / 2;
    const centerY = h / 2 - 20;
    const radius = Math.min(w, h) * 0.25;

    secondaryAngle += 0.02;

    // Draw spinning circles
    for (let i = 0; i < 6; i++) {
        const angle = secondaryAngle + (i * Math.PI / 3);
        const x = centerX + Math.cos(angle) * radius;
        const y = centerY + Math.sin(angle) * radius;

        ctx.fillStyle = colors[i % colors.length];
        ctx.beginPath();
        ctx.arc(x, y, 12, 0, Math.PI * 2);
        ctx.fill();
    }

    // Center circle
    ctx.fillStyle = '#4ECDC4';
    ctx.beginPath();
    ctx.arc(centerX, centerY, 16, 0, Math.PI * 2);
    ctx.fill();

    // Stats text
    ctx.fillStyle = '#FFFFFF';
    ctx.font = '12px sans-serif';
    ctx.fillText(`Shapes: ${shapes.length}`, 10, 20);

    // Draw close button with hover effect
    const isHovered = isInsideButton(closeButton, secondaryMouseX, secondaryMouseY);

    // Button background
    ctx.fillStyle = isHovered ? '#FF6B6B' : '#555566';
    ctx.beginPath();
    ctx.roundRect(closeButton.x, closeButton.y, closeButton.width, closeButton.height, 6);
    ctx.fill();

    // Button border
    ctx.strokeStyle = isHovered ? '#FF8888' : '#666677';
    ctx.lineWidth = 1;
    ctx.stroke();

    // Button text
    ctx.fillStyle = '#FFFFFF';
    ctx.font = '14px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText(closeButton.label, closeButton.x + closeButton.width / 2, closeButton.y + closeButton.height / 2);
    ctx.textAlign = 'left';
    ctx.textBaseline = 'alphabetic';

    // Request next frame
    secondaryWindow.invalidate();
}

// Handle click in secondary window
function handleSecondaryClick(x, y) {
    if (isInsideButton(closeButton, x, y)) {
        console.log('Close button clicked!');
        secondaryWindow.destroy();
        secondaryWindow = null;
    }
}

// Handle mouse move in secondary window
function handleSecondaryMouseMove(x, y) {
    secondaryMouseX = x;
    secondaryMouseY = y;
    if (secondaryWindow) {
        secondaryWindow.invalidate();  // Redraw for hover effect
    }
}

// Toggle secondary window
function toggleWindow() {
    // Check if window was closed externally (native close button)
    if (secondaryWindow && !secondaryWindow.isValid) {
        console.log('Window was closed via close button');
        secondaryWindow = null;
    }

    if (secondaryWindow) {
        console.log('Closing window');
        secondaryWindow.destroy();
        secondaryWindow = null;
        return;
    }

    console.log('Creating window...');
    secondaryWindow = mgfx.createWindow({
        title: 'Animation Window',
        width: 300,
        height: 200,
        resizable: true
    });

    if (secondaryWindow) {
        secondaryWindow.setPosition(850, 100);
        secondaryWindow.setRenderCallback(renderSecondaryWindow);
        secondaryWindow.onClick(handleSecondaryClick);
        secondaryWindow.onMouseMove(handleSecondaryMouseMove);
        console.log('Window created with ID:', secondaryWindow.id);
    }
}

// Event handlers
canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX;
    mouseY = e.clientY;
});

canvas.addEventListener('mousedown', (e) => {
    if (e.button === 0) {  // Left click
        addShape(e.clientX, e.clientY);
    }
});

canvas.addEventListener('keydown', (e) => {
    if (e.key === 'w' || e.key === 'W') {
        toggleWindow();
    } else if (e.key === 'c' || e.key === 'C') {
        shapes = [];
        console.log('Shapes cleared');
    }
});

// Start
console.log('Multi-Window Demo');
console.log('Press W to toggle secondary window');
console.log('Press C to clear shapes');
console.log('Click to add bouncing shapes');

draw();
