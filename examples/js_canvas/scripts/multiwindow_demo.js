// Multi-Window Demo
// Demonstrates per-window keyboard events and focus handling
// Each window only receives events when it has focus

// State
let secondaryWindow = null;
let mouseX = 0, mouseY = 0;
let shapes = [];
let mainWindowFocused = true;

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

    // Clear with focus-dependent color
    ctx.fillStyle = mainWindowFocused ? '#1a1a2e' : '#2a2a3e';
    ctx.fillRect(0, 0, w, h);

    // Title
    ctx.fillStyle = '#E8E8E8';
    ctx.font = '24px sans-serif';
    ctx.fillText('Multi-Window Demo', 20, 40);

    // Focus indicator
    ctx.fillStyle = mainWindowFocused ? '#4ECDC4' : '#666666';
    ctx.fillText(mainWindowFocused ? '(Main window focused)' : '(Main window unfocused)', 250, 40);

    // Instructions
    ctx.font = '14px sans-serif';
    ctx.fillStyle = '#9E9E9E';
    ctx.fillText('Click to add shapes | C = clear shapes', 20, 70);
    ctx.fillText(`Shapes: ${shapes.length} | Windows: ${mgfx.getWindowCount()}`, 20, 95);

    // Window controls help
    ctx.fillStyle = '#7E7E9E';
    ctx.fillText('Window Controls:', 20, 130);
    ctx.fillStyle = '#6E6E8E';
    ctx.fillText('W = toggle window | H = show/hide | M = minimize', 20, 150);
    ctx.fillText('X = maximize | R = restore | F = fullscreen', 20, 170);
    ctx.fillText('1 = centered window | 2 = positioned window', 20, 190);

    // Key event note
    ctx.fillStyle = '#FF6B6B';
    ctx.fillText('Keyboard events only work when THIS window has focus!', 20, 220);

    // Window state info
    if (secondaryWindow && secondaryWindow.isValid) {
        ctx.fillStyle = '#4ECDC4';
        const state = [];
        if (secondaryWindow.isVisible) state.push('visible');
        else state.push('hidden');
        if (secondaryWindow.isMinimized) state.push('minimized');
        if (secondaryWindow.isMaximized) state.push('maximized');
        if (secondaryWindow.isFullscreen) state.push('fullscreen');
        if (secondaryWindow.hasFocus) state.push('FOCUSED');
        ctx.fillText(`Secondary window: ${state.join(', ')}`, 20, 250);
    }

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
    ctx.strokeStyle = mainWindowFocused ? '#4ECDC4' : '#666666';
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.arc(mouseX, mouseY, 10, 0, Math.PI * 2);
    ctx.stroke();

    requestAnimationFrame(draw);
}

// Secondary window state
let secondaryAngle = 0;
let secondaryMouseX = 0, secondaryMouseY = 0;
let secondaryFocused = false;
let lastKeyPressed = '';

// Button definitions
const buttons = [
    { id: 'minimize', x: 0, y: 0, width: 70, height: 26, label: 'Min' },
    { id: 'maximize', x: 0, y: 0, width: 70, height: 26, label: 'Max' },
    { id: 'close', x: 0, y: 0, width: 70, height: 26, label: 'Close' }
];

// Check if point is inside button
function isInsideButton(btn, x, y) {
    return x >= btn.x && x <= btn.x + btn.width &&
           y >= btn.y && y <= btn.y + btn.height;
}

// Render callback for secondary window
function renderSecondaryWindow(timestamp) {
    const w = secondaryWindow.width;
    const h = secondaryWindow.height;

    // Update button positions (bottom row)
    const buttonSpacing = 10;
    const totalWidth = buttons.reduce((sum, btn) => sum + btn.width, 0) + buttonSpacing * (buttons.length - 1);
    let startX = (w - totalWidth) / 2;
    const buttonY = h - buttons[0].height - 15;

    for (const btn of buttons) {
        btn.x = startX;
        btn.y = buttonY;
        startX += btn.width + buttonSpacing;
    }

    // Background changes based on focus
    ctx.fillStyle = secondaryFocused ? '#2d2d44' : '#3d3d54';
    ctx.fillRect(0, 0, w, h);

    // Focus indicator border
    if (secondaryFocused) {
        ctx.strokeStyle = '#4ECDC4';
        ctx.lineWidth = 3;
        ctx.strokeRect(1.5, 1.5, w - 3, h - 3);
    }

    // Animated spinning shapes
    const centerX = w / 2;
    const centerY = h / 2 - 40;
    const radius = Math.min(w, h) * 0.15;

    secondaryAngle += 0.02;

    // Draw spinning circles
    for (let i = 0; i < 6; i++) {
        const angle = secondaryAngle + (i * Math.PI / 3);
        const x = centerX + Math.cos(angle) * radius;
        const y = centerY + Math.sin(angle) * radius;

        ctx.fillStyle = colors[i % colors.length];
        ctx.beginPath();
        ctx.arc(x, y, 8, 0, Math.PI * 2);
        ctx.fill();
    }

    // Center circle
    ctx.fillStyle = '#4ECDC4';
    ctx.beginPath();
    ctx.arc(centerX, centerY, 12, 0, Math.PI * 2);
    ctx.fill();

    // Focus state text
    ctx.fillStyle = '#FFFFFF';
    ctx.font = 'bold 14px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillText(secondaryFocused ? 'FOCUSED - Type here!' : 'Click to focus', w / 2, 25);

    // Show last key pressed
    if (lastKeyPressed) {
        ctx.fillStyle = '#FFEAA7';
        ctx.font = '12px sans-serif';
        ctx.fillText(`Last key: ${lastKeyPressed}`, w / 2, h / 2 + 20);
    }

    ctx.textAlign = 'left';

    // Draw buttons
    for (const btn of buttons) {
        const isHovered = isInsideButton(btn, secondaryMouseX, secondaryMouseY);

        // Button background
        let bgColor = '#555566';
        if (btn.id === 'close') bgColor = isHovered ? '#FF6B6B' : '#885555';
        else if (btn.id === 'maximize') bgColor = isHovered ? '#4ECDC4' : '#447766';
        else if (btn.id === 'minimize') bgColor = isHovered ? '#FFEAA7' : '#776644';
        else bgColor = isHovered ? '#666677' : '#555566';

        ctx.fillStyle = bgColor;
        ctx.beginPath();
        ctx.roundRect(btn.x, btn.y, btn.width, btn.height, 5);
        ctx.fill();

        // Button text
        ctx.fillStyle = '#FFFFFF';
        ctx.font = '12px sans-serif';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText(btn.label, btn.x + btn.width / 2, btn.y + btn.height / 2);
    }

    ctx.textAlign = 'left';
    ctx.textBaseline = 'alphabetic';

    // Request next frame
    secondaryWindow.invalidate();
}

// Handle click in secondary window
function handleSecondaryClick(x, y) {
    for (const btn of buttons) {
        if (isInsideButton(btn, x, y)) {
            console.log(`${btn.id} button clicked!`);
            if (btn.id === 'close') {
                secondaryWindow.destroy();
                secondaryWindow = null;
            } else if (btn.id === 'minimize') {
                secondaryWindow.minimize();
            } else if (btn.id === 'maximize') {
                if (secondaryWindow.isMaximized) {
                    secondaryWindow.restore();
                } else {
                    secondaryWindow.maximize();
                }
            }
            return;
        }
    }
}

// Handle mouse move in secondary window
function handleSecondaryMouseMove(x, y) {
    secondaryMouseX = x;
    secondaryMouseY = y;
    if (secondaryWindow) {
        secondaryWindow.invalidate();
    }
}

// Handle key down in secondary window
function handleSecondaryKeyDown(event) {
    lastKeyPressed = event.key;
    console.log('Secondary window keydown:', event.key);
    if (secondaryWindow) {
        secondaryWindow.invalidate();
    }
}

// Handle focus gained in secondary window
function handleSecondaryFocus() {
    console.log('Secondary window gained focus');
    secondaryFocused = true;
    if (secondaryWindow) {
        secondaryWindow.invalidate();
    }
}

// Handle focus lost in secondary window
function handleSecondaryBlur() {
    console.log('Secondary window lost focus');
    secondaryFocused = false;
    if (secondaryWindow) {
        secondaryWindow.invalidate();
    }
}

// Create secondary window with given options
function createSecondaryWindow(options = {}) {
    // Check if window was closed externally (native close button)
    if (secondaryWindow && !secondaryWindow.isValid) {
        console.log('Window was closed via close button');
        secondaryWindow = null;
    }

    if (secondaryWindow) {
        console.log('Window already exists');
        return;
    }

    const defaultOptions = {
        title: 'Secondary Window (Type when focused!)',
        width: 300,
        height: 220,
        resizable: true
    };

    console.log('Creating window with options:', options);
    secondaryWindow = mgfx.createWindow({ ...defaultOptions, ...options });

    if (secondaryWindow) {
        secondaryFocused = false;
        lastKeyPressed = '';
        secondaryWindow.setRenderCallback(renderSecondaryWindow);
        secondaryWindow.onClick(handleSecondaryClick);
        secondaryWindow.onMouseMove(handleSecondaryMouseMove);
        secondaryWindow.onKeyDown(handleSecondaryKeyDown);
        secondaryWindow.onFocus(handleSecondaryFocus);
        secondaryWindow.onBlur(handleSecondaryBlur);
        console.log('Window created with ID:', secondaryWindow.id);
    }
}

// Toggle secondary window
function toggleWindow() {
    if (secondaryWindow && secondaryWindow.isValid) {
        console.log('Closing window');
        secondaryWindow.destroy();
        secondaryWindow = null;
        return;
    }
    createSecondaryWindow();
}

// Event handlers for main window
canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX;
    mouseY = e.clientY;
});

canvas.addEventListener('mousedown', (e) => {
    if (e.button === 0) {  // Left click
        addShape(e.clientX, e.clientY);
    }
});

// Main window keyboard handler - only works when main window has focus!
canvas.addEventListener('keydown', (e) => {
    const key = e.key.toLowerCase();
    console.log('Main window keydown:', key);

    if (key === 'w') {
        toggleWindow();
    } else if (key === 'c') {
        shapes = [];
        console.log('Shapes cleared');
    } else if (key === 'h') {
        if (secondaryWindow && secondaryWindow.isValid) {
            if (secondaryWindow.isVisible) {
                console.log('Hiding window');
                secondaryWindow.hide();
            } else {
                console.log('Showing window');
                secondaryWindow.show();
            }
        }
    } else if (key === 'm') {
        if (secondaryWindow && secondaryWindow.isValid) {
            console.log('Minimizing window');
            secondaryWindow.minimize();
        }
    } else if (key === 'x') {
        if (secondaryWindow && secondaryWindow.isValid) {
            console.log('Maximizing window');
            secondaryWindow.maximize();
        }
    } else if (key === 'r') {
        if (secondaryWindow && secondaryWindow.isValid) {
            console.log('Restoring window');
            secondaryWindow.restore();
        }
    } else if (key === 'f') {
        if (secondaryWindow && secondaryWindow.isValid) {
            const newState = !secondaryWindow.isFullscreen;
            console.log('Setting fullscreen:', newState);
            secondaryWindow.setFullscreen(newState);
        }
    } else if (key === '1') {
        if (!secondaryWindow || !secondaryWindow.isValid) {
            createSecondaryWindow({ centered: true, title: 'Centered Window' });
        }
    } else if (key === '2') {
        if (!secondaryWindow || !secondaryWindow.isValid) {
            createSecondaryWindow({ x: 100, y: 100, title: 'Positioned Window' });
        }
    }
});

// Track main window focus (this is synthetic since we can't get real focus events for main window yet)
// The main window's keyboard events will simply stop firing when it loses focus

// Start
console.log('Multi-Window Demo (Per-Window Keyboard Events)');
console.log('Press W to toggle secondary window');
console.log('Each window receives keyboard events ONLY when focused!');
console.log('Click the secondary window and type to see per-window keyboard events');

draw();
