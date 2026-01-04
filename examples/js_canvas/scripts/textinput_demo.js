// TextInput Demo - MGFX JavaScript TextInput Widget Demo
// Demonstrates text editing capabilities using the TextInput API

// Demo pages
const demos = [
    { name: 'Single Line', render: renderSingleLine },
    { name: 'Multi Line', render: renderMultiLine },
    { name: 'Code Editor', render: renderCodeEditor },
    { name: 'Form Example', render: renderFormExample },
];

let currentDemo = 0;

// Color palette
const COLORS = {
    background: '#1a1a2e',
    panel: '#16213e',
    accent: '#4ECDC4',
    text: '#FFFFFF',
    textDim: '#888888',
    inputBg: '#0f0f1a',
};

// Global state for each demo page
let singleLineInput = null;
let multiLineInput = null;
let codeInput = null;
let formInputs = null;

let focusedInput = null;
let isDragging = false;

// Track input positions for hit testing
let inputBounds = [];

function initDemos() {
    // Single line demo
    singleLineInput = new TextInput({
        multiline: false,
        fontFamily: 'Helvetica',
        fontSize: 24,
        width: 500,
        placeholder: 'Type something here...'
    });

    // Multi line demo
    multiLineInput = new TextInput({
        multiline: true,
        fontFamily: 'Helvetica',
        fontSize: 18,
        width: 500,
        placeholder: 'Type multiple lines of text...\nPress Enter for new lines.'
    });

    // Code editor demo
    codeInput = new TextInput({
        multiline: true,
        fontFamily: 'Menlo',
        fontSize: 14,
        width: 550,
        placeholder: '// JavaScript code editor\nfunction hello() {\n    console.log("Hello, World!");\n}\n\nhello();'
    });

    // Form demo - multiple inputs
    formInputs = {
        name: new TextInput({
            multiline: false,
            fontFamily: 'Helvetica',
            fontSize: 16,
            width: 300,
            placeholder: 'Your name'
        }),
        email: new TextInput({
            multiline: false,
            fontFamily: 'Helvetica',
            fontSize: 16,
            width: 300,
            placeholder: 'your@email.com'
        }),
        message: new TextInput({
            multiline: true,
            fontFamily: 'Helvetica',
            fontSize: 16,
            width: 400,
            placeholder: 'Your message...'
        })
    };

    console.log('TextInput demos initialized');
}

function setFocus(input) {
    if (focusedInput && focusedInput !== input) {
        focusedInput.focused = false;
    }
    focusedInput = input;
    if (input) {
        input.focused = true;
    }
}

// ============================================================================
// Demo: Single Line Input
// ============================================================================
function renderSingleLine(x, y, width) {
    inputBounds = [];
    let currentY = y;

    // Title
    ctx.font = 'bold 28px Helvetica';
    ctx.fillStyle = COLORS.accent;
    ctx.textAlign = 'left';
    ctx.fillText('Single Line Input', x, currentY);
    currentY += 40;

    // Description
    ctx.font = '16px Helvetica';
    ctx.fillStyle = COLORS.textDim;
    ctx.fillText('A basic single-line text input. Press Enter does nothing (single line only).', x, currentY);
    currentY += 40;

    // Input label
    ctx.font = '14px Helvetica';
    ctx.fillStyle = singleLineInput.focused ? COLORS.accent : COLORS.text;
    ctx.fillText('Username:', x, currentY);
    currentY += 25;

    // Draw input background
    const inputHeight = Math.max(singleLineInput.height, 35);
    ctx.fillStyle = COLORS.inputBg;
    ctx.fillRect(x - 8, currentY - 8, singleLineInput.width + 16, inputHeight + 16);

    if (singleLineInput.focused) {
        ctx.strokeStyle = COLORS.accent;
        ctx.lineWidth = 2;
        ctx.strokeRect(x - 8, currentY - 8, singleLineInput.width + 16, inputHeight + 16);
    }

    // Store bounds for hit testing
    inputBounds.push({
        input: singleLineInput,
        x: x,
        y: currentY,
        width: singleLineInput.width,
        height: inputHeight
    });

    // Draw input
    singleLineInput.paint(x, currentY);
    currentY += inputHeight + 40;

    // Show current value
    ctx.font = '14px Helvetica';
    ctx.fillStyle = COLORS.textDim;
    const value = singleLineInput.text || '(empty)';
    ctx.fillText('Current value: ' + value, x, currentY);
    currentY += 30;

    // Instructions
    ctx.fillStyle = COLORS.textDim;
    ctx.fillText('Try: Type text, use arrow keys, Shift+arrows to select, Ctrl/Cmd+A to select all', x, currentY);

    return currentY - y;
}

// ============================================================================
// Demo: Multi Line Input
// ============================================================================
function renderMultiLine(x, y, width) {
    inputBounds = [];
    let currentY = y;

    // Title
    ctx.font = 'bold 28px Helvetica';
    ctx.fillStyle = COLORS.accent;
    ctx.textAlign = 'left';
    ctx.fillText('Multi Line Input', x, currentY);
    currentY += 40;

    // Description
    ctx.font = '16px Helvetica';
    ctx.fillStyle = COLORS.textDim;
    ctx.fillText('A multi-line text area. Press Enter to create new lines.', x, currentY);
    currentY += 40;

    // Input label
    ctx.font = '14px Helvetica';
    ctx.fillStyle = multiLineInput.focused ? COLORS.accent : COLORS.text;
    ctx.fillText('Notes:', x, currentY);
    currentY += 25;

    // Draw input background
    const inputHeight = Math.max(multiLineInput.height, 150);
    ctx.fillStyle = COLORS.inputBg;
    ctx.fillRect(x - 8, currentY - 8, multiLineInput.width + 16, inputHeight + 16);

    if (multiLineInput.focused) {
        ctx.strokeStyle = COLORS.accent;
        ctx.lineWidth = 2;
        ctx.strokeRect(x - 8, currentY - 8, multiLineInput.width + 16, inputHeight + 16);
    }

    // Store bounds for hit testing
    inputBounds.push({
        input: multiLineInput,
        x: x,
        y: currentY,
        width: multiLineInput.width,
        height: inputHeight
    });

    // Draw input
    multiLineInput.paint(x, currentY);
    currentY += inputHeight + 40;

    // Show stats
    ctx.font = '14px Helvetica';
    ctx.fillStyle = COLORS.textDim;
    const text = multiLineInput.text;
    const lines = text ? text.split('\n').length : 0;
    const chars = text ? text.length : 0;
    ctx.fillText(`Lines: ${lines}  |  Characters: ${chars}`, x, currentY);

    return currentY - y;
}

// ============================================================================
// Demo: Code Editor
// ============================================================================
function renderCodeEditor(x, y, width) {
    inputBounds = [];
    let currentY = y;

    // Title
    ctx.font = 'bold 28px Helvetica';
    ctx.fillStyle = COLORS.accent;
    ctx.textAlign = 'left';
    ctx.fillText('Code Editor', x, currentY);
    currentY += 40;

    // Description
    ctx.font = '16px Helvetica';
    ctx.fillStyle = COLORS.textDim;
    ctx.fillText('Monospace font for code editing. Try Ctrl/Cmd+Arrow for word navigation.', x, currentY);
    currentY += 40;

    // Input label
    ctx.font = '14px Menlo';
    ctx.fillStyle = codeInput.focused ? COLORS.accent : COLORS.text;
    ctx.fillText('script.js', x, currentY);
    currentY += 25;

    // Draw input background (darker for code)
    const inputHeight = Math.max(codeInput.height, 200);
    ctx.fillStyle = '#0a0a12';
    ctx.fillRect(x - 8, currentY - 8, codeInput.width + 16, inputHeight + 16);

    if (codeInput.focused) {
        ctx.strokeStyle = COLORS.accent;
        ctx.lineWidth = 2;
        ctx.strokeRect(x - 8, currentY - 8, codeInput.width + 16, inputHeight + 16);
    }

    // Store bounds for hit testing
    inputBounds.push({
        input: codeInput,
        x: x,
        y: currentY,
        width: codeInput.width,
        height: inputHeight
    });

    // Draw input
    codeInput.paint(x, currentY);

    return currentY + inputHeight - y;
}

// ============================================================================
// Demo: Form Example
// ============================================================================
function renderFormExample(x, y, width) {
    inputBounds = [];
    let currentY = y;

    // Title
    ctx.font = 'bold 28px Helvetica';
    ctx.fillStyle = COLORS.accent;
    ctx.textAlign = 'left';
    ctx.fillText('Form Example', x, currentY);
    currentY += 40;

    // Description
    ctx.font = '16px Helvetica';
    ctx.fillStyle = COLORS.textDim;
    ctx.fillText('Multiple inputs. Click to focus, Tab to switch between fields.', x, currentY);
    currentY += 40;

    // Name field
    ctx.font = '14px Helvetica';
    ctx.fillStyle = formInputs.name.focused ? COLORS.accent : COLORS.text;
    ctx.fillText('Name:', x, currentY);
    currentY += 20;

    let inputHeight = Math.max(formInputs.name.height, 30);
    ctx.fillStyle = COLORS.inputBg;
    ctx.fillRect(x - 5, currentY - 5, formInputs.name.width + 10, inputHeight + 10);
    if (formInputs.name.focused) {
        ctx.strokeStyle = COLORS.accent;
        ctx.lineWidth = 2;
        ctx.strokeRect(x - 5, currentY - 5, formInputs.name.width + 10, inputHeight + 10);
    }
    inputBounds.push({ input: formInputs.name, x, y: currentY, width: formInputs.name.width, height: inputHeight });
    formInputs.name.paint(x, currentY);
    currentY += inputHeight + 25;

    // Email field
    ctx.font = '14px Helvetica';
    ctx.fillStyle = formInputs.email.focused ? COLORS.accent : COLORS.text;
    ctx.fillText('Email:', x, currentY);
    currentY += 20;

    inputHeight = Math.max(formInputs.email.height, 30);
    ctx.fillStyle = COLORS.inputBg;
    ctx.fillRect(x - 5, currentY - 5, formInputs.email.width + 10, inputHeight + 10);
    if (formInputs.email.focused) {
        ctx.strokeStyle = COLORS.accent;
        ctx.lineWidth = 2;
        ctx.strokeRect(x - 5, currentY - 5, formInputs.email.width + 10, inputHeight + 10);
    }
    inputBounds.push({ input: formInputs.email, x, y: currentY, width: formInputs.email.width, height: inputHeight });
    formInputs.email.paint(x, currentY);
    currentY += inputHeight + 25;

    // Message field
    ctx.font = '14px Helvetica';
    ctx.fillStyle = formInputs.message.focused ? COLORS.accent : COLORS.text;
    ctx.fillText('Message:', x, currentY);
    currentY += 20;

    inputHeight = Math.max(formInputs.message.height, 100);
    ctx.fillStyle = COLORS.inputBg;
    ctx.fillRect(x - 5, currentY - 5, formInputs.message.width + 10, inputHeight + 10);
    if (formInputs.message.focused) {
        ctx.strokeStyle = COLORS.accent;
        ctx.lineWidth = 2;
        ctx.strokeRect(x - 5, currentY - 5, formInputs.message.width + 10, inputHeight + 10);
    }
    inputBounds.push({ input: formInputs.message, x, y: currentY, width: formInputs.message.width, height: inputHeight });
    formInputs.message.paint(x, currentY);

    return currentY + inputHeight - y;
}

// ============================================================================
// Main rendering
// ============================================================================
function draw() {
    const gameWidth = ctx.canvas.width;
    const gameHeight = ctx.canvas.height;

    // Clear background
    ctx.fillStyle = COLORS.background;
    ctx.fillRect(0, 0, gameWidth, gameHeight);

    // Draw header
    ctx.fillStyle = COLORS.panel;
    ctx.fillRect(0, 0, gameWidth, 60);

    ctx.font = 'bold 24px Helvetica';
    ctx.textAlign = 'left';
    ctx.fillStyle = COLORS.accent;
    ctx.fillText('TextInput Demo', 20, 40);

    ctx.font = '16px Helvetica';
    ctx.textAlign = 'right';
    ctx.fillStyle = COLORS.textDim;
    ctx.fillText(`Page ${currentDemo + 1}/${demos.length}: ${demos[currentDemo].name}`, gameWidth - 20, 40);

    // Navigation hint
    ctx.font = '14px Helvetica';
    ctx.textAlign = 'center';
    ctx.fillStyle = COLORS.textDim;
    ctx.fillText('LEFT/RIGHT arrows to change pages  |  Click input to focus  |  Tab to cycle inputs', gameWidth / 2, gameHeight - 20);

    // Draw current demo
    const padding = 50;
    const contentWidth = Math.min(gameWidth - padding * 2, 600);
    const contentX = (gameWidth - contentWidth) / 2;

    demos[currentDemo].render(contentX, 100, contentWidth);
}

function hitTest(x, y) {
    for (const bounds of inputBounds) {
        if (x >= bounds.x - 10 && x <= bounds.x + bounds.width + 10 &&
            y >= bounds.y - 10 && y <= bounds.y + bounds.height + 10) {
            return bounds;
        }
    }
    return null;
}

function getAllInputsOnPage() {
    const inputs = [];
    for (const bounds of inputBounds) {
        inputs.push(bounds.input);
    }
    return inputs;
}

function focusNextInput() {
    const inputs = getAllInputsOnPage();
    if (inputs.length === 0) return;

    if (!focusedInput) {
        setFocus(inputs[0]);
        return;
    }

    const idx = inputs.indexOf(focusedInput);
    if (idx >= 0) {
        const nextIdx = (idx + 1) % inputs.length;
        setFocus(inputs[nextIdx]);
    } else {
        setFocus(inputs[0]);
    }
}

// Event handlers
canvas.addEventListener('mousedown', (event) => {
    const rect = canvas.getBoundingClientRect ? canvas.getBoundingClientRect() : { left: 0, top: 0 };
    const x = event.clientX - rect.left;
    const y = event.clientY - rect.top;

    const hit = hitTest(x, y);
    if (hit) {
        setFocus(hit.input);
        const localX = x - hit.x;
        const localY = y - hit.y;
        hit.input.onMouseDown(localX, localY);
        isDragging = true;
    } else {
        setFocus(null);
    }
});

canvas.addEventListener('mousemove', (event) => {
    if (!isDragging || !focusedInput) return;

    const rect = canvas.getBoundingClientRect ? canvas.getBoundingClientRect() : { left: 0, top: 0 };
    const x = event.clientX - rect.left;
    const y = event.clientY - rect.top;

    // Find the bounds for focused input
    for (const bounds of inputBounds) {
        if (bounds.input === focusedInput) {
            const localX = x - bounds.x;
            const localY = y - bounds.y;
            focusedInput.onMouseDrag(localX, localY);
            break;
        }
    }
});

canvas.addEventListener('mouseup', () => {
    isDragging = false;
});

canvas.addEventListener('keydown', (event) => {
    // Page navigation (only when no input focused or with specific keys)
    if (!focusedInput) {
        if (event.key === 'ArrowRight' || event.key === ' ') {
            currentDemo = (currentDemo + 1) % demos.length;
            inputBounds = [];
            return;
        } else if (event.key === 'ArrowLeft') {
            currentDemo = (currentDemo - 1 + demos.length) % demos.length;
            inputBounds = [];
            return;
        }
    }

    // Tab to cycle through inputs on page
    if (event.key === 'Tab') {
        focusNextInput();
        return;
    }

    // Escape to unfocus and allow page navigation
    if (event.key === 'Escape') {
        setFocus(null);
        return;
    }

    // Pass to focused input
    if (focusedInput) {
        const shift = event.shiftKey || false;
        const ctrl = event.ctrlKey || false;
        const alt = event.altKey || false;
        const meta = event.metaKey || false;

        // Special keys that need to be handled via onKeyDown
        const specialKeys = [
            'Backspace', 'Delete', 'Enter',
            'ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown',
            'Home', 'End', 'PageUp', 'PageDown'
        ];

        if (specialKeys.includes(event.key) || ctrl || meta) {
            focusedInput.onKeyDown(event.key, shift, ctrl, alt, meta);
        }

        // Printable characters - apply shift for uppercase
        // (textinput event is preferred but may not always be available)
        if (event.key.length === 1 && !ctrl && !meta) {
            const char = shift ? event.key.toUpperCase() : event.key;
            focusedInput.onTextInput(char);
        }
    }
});

// Animation loop
function gameLoop() {
    draw();
    requestAnimationFrame(gameLoop);
}

// Initialize
console.log('TextInput Demo starting...');
console.log('TextInput class available:', typeof TextInput !== 'undefined');

initDemos();

// Focus the first input on the first page
setFocus(singleLineInput);

requestAnimationFrame(gameLoop);
