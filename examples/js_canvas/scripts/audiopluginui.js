// Audio Plugin UI - MGFX JavaScript Canvas Demo
// Demonstrates PopupMenu API with typical audio plugin UI elements

// UI Constants
const HEADER_HEIGHT = 50;
const KNOB_SIZE = 80;
const KNOB_PADDING = 40;
const METER_WIDTH = 20;
const METER_HEIGHT = 200;

// Plugin state
let params = {
    gain: 0.75,
    pan: 0.5,
    mix: 1.0,
    filterType: 0,  // 0=lowpass, 1=highpass, 2=bandpass
    filterFreq: 0.5,
    filterRes: 0.3
};

const filterTypes = ['Low Pass', 'High Pass', 'Band Pass', 'Notch'];
let selectedPreset = 0;
const presets = ['Default', 'Warm', 'Bright', 'Deep Bass', 'Vocal Cut'];

// Metering
let meterL = 0;
let meterR = 0;

// UI state
let draggedKnob = null;
let dragStartY = 0;
let dragStartValue = 0;
let hoveredKnob = null;
let filterDropdown = null;  // Bounds of filter dropdown for hit testing

// Knob definitions
const knobs = [
    { id: 'gain', label: 'Gain', x: 0, y: 0, param: 'gain', color: '#4ECDC4' },
    { id: 'pan', label: 'Pan', x: 0, y: 0, param: 'pan', color: '#FF6B9D', bipolar: true },
    { id: 'mix', label: 'Mix', x: 0, y: 0, param: 'mix', color: '#FECA57' },
    { id: 'freq', label: 'Frequency', x: 0, y: 0, param: 'filterFreq', color: '#5F27CD' },
    { id: 'res', label: 'Resonance', x: 0, y: 0, param: 'filterRes', color: '#FF6B6B' },
];

// Initialize layout
function updateLayout() {
    const width = ctx.canvas.width;
    const startX = 80;
    const knobY = HEADER_HEIGHT + 100;

    knobs.forEach((knob, i) => {
        knob.x = startX + i * (KNOB_SIZE + KNOB_PADDING);
        knob.y = knobY;
    });
}

// Build context menus
function createKnobContextMenu(knob) {
    const menu = new PopupMenu()
        .addTitle(knob.label)
        .addItem('Reset to Default', 1)
        .addItem('Copy Value', 2)
        .addItem('Paste Value', 3, { disabled: true })
        .addSeparator()
        .addItem('Learn MIDI CC...', 4)
        .addItem('Assign to Macro...', 5);
    return menu;
}

function createSettingsMenu() {
    // Create presets submenu
    const presetsSubmenu = new PopupMenu('Presets');
    presets.forEach((preset, i) => {
        if (i === selectedPreset) {
            presetsSubmenu.addCheckedItem(preset, 100 + i);
        } else {
            presetsSubmenu.addItem(preset, 100 + i);
        }
    });

    const menu = new PopupMenu()
        .addTitle('Settings')
        .addSubmenu('Load Preset', presetsSubmenu, 10)
        .addItem('Save Preset...', 11)
        .addItem('Save Preset As...', 12)
        .addSeparator()
        .addItem('Initialize All Parameters', 20)
        .addItem('Randomize', 21)
        .addSeparator()
        .addItem('About...', 30);

    return menu;
}

function createFilterTypeMenu() {
    const menu = new PopupMenu('Filter Type');
    filterTypes.forEach((type, i) => {
        if (i === params.filterType) {
            menu.addCheckedItem(type, i);
        } else {
            menu.addItem(type, i);
        }
    });
    return menu;
}

// Handle menu selections
function handleSettingsMenuSelection(result) {
    if (result.tag >= 100 && result.tag < 100 + presets.length) {
        selectedPreset = result.tag - 100;
        console.log('Loaded preset:', presets[selectedPreset]);
        applyPreset(selectedPreset);
    } else if (result.tag === 20) {
        // Initialize all
        params.gain = 0.75;
        params.pan = 0.5;
        params.mix = 1.0;
        params.filterType = 0;
        params.filterFreq = 0.5;
        params.filterRes = 0.3;
        console.log('Parameters initialized');
    } else if (result.tag === 21) {
        // Randomize
        params.gain = Math.random();
        params.pan = Math.random();
        params.mix = Math.random();
        params.filterType = Math.floor(Math.random() * filterTypes.length);
        params.filterFreq = Math.random();
        params.filterRes = Math.random();
        console.log('Parameters randomized');
    } else if (result.tag === 30) {
        console.log('MGFX Audio Plugin UI Demo v1.0');
    }
}

function applyPreset(index) {
    switch(index) {
        case 0: // Default
            params = { gain: 0.75, pan: 0.5, mix: 1.0, filterType: 0, filterFreq: 0.5, filterRes: 0.3 };
            break;
        case 1: // Warm
            params = { gain: 0.8, pan: 0.5, mix: 0.9, filterType: 0, filterFreq: 0.3, filterRes: 0.2 };
            break;
        case 2: // Bright
            params = { gain: 0.7, pan: 0.5, mix: 1.0, filterType: 1, filterFreq: 0.7, filterRes: 0.4 };
            break;
        case 3: // Deep Bass
            params = { gain: 0.9, pan: 0.5, mix: 1.0, filterType: 0, filterFreq: 0.15, filterRes: 0.6 };
            break;
        case 4: // Vocal Cut
            params = { gain: 0.75, pan: 0.5, mix: 0.8, filterType: 3, filterFreq: 0.4, filterRes: 0.5 };
            break;
    }
}

function handleKnobContextMenu(knob, result) {
    if (result.tag === 1) {
        // Reset to default
        if (knob.bipolar) {
            params[knob.param] = 0.5;
        } else {
            params[knob.param] = 0.75;
        }
        console.log(`Reset ${knob.label} to default`);
    } else if (result.tag === 2) {
        console.log(`Copied value: ${params[knob.param].toFixed(3)}`);
    } else if (result.tag === 4) {
        console.log(`MIDI Learn started for ${knob.label}`);
    }
}

// Drawing functions
function drawHeader() {
    const width = ctx.canvas.width;

    // Header background
    const headerGrad = ctx.createLinearGradient(0, 0, 0, HEADER_HEIGHT);
    headerGrad.addColorStop(0, '#2a2a4a');
    headerGrad.addColorStop(1, '#1a1a2e');
    ctx.fillStyle = headerGrad;
    ctx.fillRect(0, 0, width, HEADER_HEIGHT);

    // Plugin title
    ctx.font = 'bold 24px sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = '#4ECDC4';
    ctx.fillText('MGFX Plugin', 20, 32);

    // Preset name
    ctx.font = '14px sans-serif';
    ctx.fillStyle = '#888';
    ctx.fillText(presets[selectedPreset], 20, 46);

    // Settings button
    ctx.font = '20px sans-serif';
    ctx.textAlign = 'right';
    ctx.fillStyle = '#666';
    ctx.fillText('\u2699', width - 20, 32);  // Gear icon
}

function drawKnob(knob) {
    const value = params[knob.param];
    const x = knob.x;
    const y = knob.y;
    const radius = KNOB_SIZE / 2;
    const isHovered = hoveredKnob === knob;
    const isDragged = draggedKnob === knob;

    // Shadow
    ctx.beginPath();
    ctx.arc(x, y, radius + 2, 0, Math.PI * 2);
    ctx.fillStyle = 'rgba(0, 0, 0, 0.3)';
    ctx.fill();

    // Knob background
    const bgGrad = ctx.createRadialGradient(x - 10, y - 10, 0, x, y, radius);
    bgGrad.addColorStop(0, '#4a4a6a');
    bgGrad.addColorStop(1, '#2a2a3e');
    ctx.beginPath();
    ctx.arc(x, y, radius, 0, Math.PI * 2);
    ctx.fillStyle = bgGrad;
    ctx.fill();

    // Arc track
    const startAngle = 0.75 * Math.PI;
    const endAngle = 2.25 * Math.PI;
    const arcRadius = radius - 8;

    ctx.beginPath();
    ctx.arc(x, y, arcRadius, startAngle, endAngle);
    ctx.strokeStyle = '#333';
    ctx.lineWidth = 6;
    ctx.lineCap = 'round';
    ctx.stroke();

    // Value arc
    let valueAngle;
    if (knob.bipolar) {
        const centerAngle = (startAngle + endAngle) / 2;
        valueAngle = centerAngle + (value - 0.5) * (endAngle - startAngle);
        ctx.beginPath();
        ctx.arc(x, y, arcRadius, centerAngle, valueAngle, value < 0.5);
    } else {
        valueAngle = startAngle + value * (endAngle - startAngle);
        ctx.beginPath();
        ctx.arc(x, y, arcRadius, startAngle, valueAngle);
    }
    ctx.strokeStyle = knob.color;
    ctx.lineWidth = 6;
    ctx.stroke();

    // Indicator line
    const indicatorAngle = startAngle + value * (endAngle - startAngle);
    const innerRadius = radius - 20;
    const outerRadius = radius - 6;
    ctx.beginPath();
    ctx.moveTo(
        x + Math.cos(indicatorAngle) * innerRadius,
        y + Math.sin(indicatorAngle) * innerRadius
    );
    ctx.lineTo(
        x + Math.cos(indicatorAngle) * outerRadius,
        y + Math.sin(indicatorAngle) * outerRadius
    );
    ctx.strokeStyle = '#fff';
    ctx.lineWidth = 3;
    ctx.stroke();

    // Hover/drag highlight
    if (isHovered || isDragged) {
        ctx.beginPath();
        ctx.arc(x, y, radius + 4, 0, Math.PI * 2);
        ctx.strokeStyle = knob.color;
        ctx.lineWidth = 2;
        ctx.globalAlpha = isDragged ? 0.8 : 0.4;
        ctx.stroke();
        ctx.globalAlpha = 1;
    }

    // Label
    ctx.font = '12px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = '#888';
    ctx.fillText(knob.label, x, y + radius + 20);

    // Value display
    let displayValue;
    if (knob.bipolar) {
        displayValue = ((value - 0.5) * 200).toFixed(0);
        if (Number(displayValue) > 0) displayValue = '+' + displayValue;
    } else {
        displayValue = (value * 100).toFixed(0) + '%';
    }
    ctx.font = '11px sans-serif';
    ctx.fillStyle = '#666';
    ctx.fillText(displayValue, x, y + radius + 34);
}

function drawFilterSection() {
    const width = ctx.canvas.width;
    const height = ctx.canvas.height;
    const sectionY = HEADER_HEIGHT + 220;

    // Section title
    ctx.font = 'bold 14px sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = '#666';
    ctx.fillText('FILTER', 80, sectionY);

    // Filter type dropdown button
    const dropdownX = 80;
    const dropdownY = sectionY + 10;
    const dropdownW = 120;
    const dropdownH = 28;

    ctx.fillStyle = '#2a2a3e';
    ctx.beginPath();
    ctx.roundRect(dropdownX, dropdownY, dropdownW, dropdownH, 4);
    ctx.fill();

    ctx.strokeStyle = '#444';
    ctx.lineWidth = 1;
    ctx.stroke();

    ctx.font = '13px sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = '#ccc';
    ctx.fillText(filterTypes[params.filterType], dropdownX + 10, dropdownY + 18);

    // Dropdown arrow
    ctx.textAlign = 'right';
    ctx.fillStyle = '#666';
    ctx.fillText('\u25BC', dropdownX + dropdownW - 10, dropdownY + 18);

    // Store dropdown bounds for click detection
    filterDropdown = { x: dropdownX, y: dropdownY, w: dropdownW, h: dropdownH };
}

function drawMeters() {
    const width = ctx.canvas.width;
    const meterX = width - 60;
    const meterY = HEADER_HEIGHT + 30;

    // Simulate meter movement
    meterL = meterL * 0.9 + (Math.random() * 0.3 + params.gain * 0.7) * 0.1;
    meterR = meterR * 0.9 + (Math.random() * 0.3 + params.gain * 0.7) * 0.1;

    // Apply pan
    const panL = Math.min(1, (1 - params.pan) * 2);
    const panR = Math.min(1, params.pan * 2);

    drawMeter(meterX - 15, meterY, meterL * panL, 'L');
    drawMeter(meterX + 5, meterY, meterR * panR, 'R');
}

function drawMeter(x, y, value, label) {
    // Background
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(x, y, METER_WIDTH, METER_HEIGHT);

    // Meter segments
    const segments = 20;
    const segmentHeight = (METER_HEIGHT - 2) / segments;

    for (let i = 0; i < segments; i++) {
        const segmentY = y + METER_HEIGHT - (i + 1) * segmentHeight;
        const threshold = i / segments;

        let color;
        if (i >= segments - 2) {
            color = value > threshold ? '#FF6B6B' : '#4a2020';
        } else if (i >= segments - 5) {
            color = value > threshold ? '#FECA57' : '#4a4020';
        } else {
            color = value > threshold ? '#4ECDC4' : '#1a3030';
        }

        ctx.fillStyle = color;
        ctx.fillRect(x + 2, segmentY + 1, METER_WIDTH - 4, segmentHeight - 2);
    }

    // Label
    ctx.font = '10px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = '#666';
    ctx.fillText(label, x + METER_WIDTH / 2, y + METER_HEIGHT + 14);
}

function drawBackground() {
    const width = ctx.canvas.width;
    const height = ctx.canvas.height;

    // Main background
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(0, 0, width, height);

    // Subtle pattern
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.02)';
    ctx.lineWidth = 1;
    for (let i = 0; i < width + height; i += 20) {
        ctx.beginPath();
        ctx.moveTo(i, 0);
        ctx.lineTo(0, i);
        ctx.stroke();
    }
}

function drawInstructions() {
    const width = ctx.canvas.width;
    const height = ctx.canvas.height;

    ctx.font = '12px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = '#444';
    ctx.fillText('Drag knobs to adjust \u2022 Right-click for options \u2022 Click gear for settings', width / 2, height - 15);
}

// Hit testing
function getKnobAt(x, y) {
    for (const knob of knobs) {
        const dx = x - knob.x;
        const dy = y - knob.y;
        if (dx * dx + dy * dy < (KNOB_SIZE / 2) * (KNOB_SIZE / 2)) {
            return knob;
        }
    }
    return null;
}

function isInSettingsButton(x, y) {
    const width = ctx.canvas.width;
    return x > width - 40 && x < width && y > 10 && y < 45;
}

function isInFilterDropdown(x, y) {
    if (!filterDropdown) return false;
    const d = filterDropdown;
    return x >= d.x && x <= d.x + d.w && y >= d.y && y <= d.y + d.h;
}

// Main draw function
function draw() {
    updateLayout();
    drawBackground();
    drawHeader();

    for (const knob of knobs) {
        drawKnob(knob);
    }

    drawFilterSection();
    drawMeters();
    drawInstructions();
}

// Animation loop
function loop(timestamp) {
    draw();
    requestAnimationFrame(loop);
}

// Event handlers
canvas.addEventListener('mousedown', (event) => {
    const x = event.clientX;
    const y = event.clientY;

    // Right-click handling (SDL button 3 = right)
    if (event.button === 3) {
        const knob = getKnobAt(x, y);
        if (knob) {
            const menu = createKnobContextMenu(knob);
            const result = menu.show(x, y);
            if (result.index >= 0) {
                handleKnobContextMenu(knob, result);
            }
        }
        return;
    }

    // Left-click handling (SDL button 1 = left)
    if (event.button === 1) {
        // Check settings button
        if (isInSettingsButton(x, y)) {
            const menu = createSettingsMenu();
            const result = menu.showAnchored(
                { x: ctx.canvas.width - 150, y: HEADER_HEIGHT, width: 130, height: 0 },
                true
            );
            if (result.index >= 0) {
                handleSettingsMenuSelection(result);
            }
            return;
        }

        // Check filter dropdown
        if (isInFilterDropdown(x, y)) {
            const d = filterDropdown;
            const menu = createFilterTypeMenu();
            const result = menu.showAnchored(
                { x: d.x, y: d.y, width: d.w, height: d.h },
                true
            );
            if (result.index >= 0) {
                params.filterType = result.tag;
                console.log('Filter type:', filterTypes[params.filterType]);
            }
            return;
        }

        // Check knobs for dragging
        const knob = getKnobAt(x, y);
        if (knob) {
            draggedKnob = knob;
            dragStartY = y;
            dragStartValue = params[knob.param];
        }
    }
});

canvas.addEventListener('mousemove', (event) => {
    const x = event.clientX;
    const y = event.clientY;

    if (draggedKnob) {
        // Dragging a knob
        const deltaY = dragStartY - y;
        const sensitivity = 0.005;
        let newValue = dragStartValue + deltaY * sensitivity;
        newValue = Math.max(0, Math.min(1, newValue));
        params[draggedKnob.param] = newValue;
    } else {
        // Hover detection
        hoveredKnob = getKnobAt(x, y);
    }
});

canvas.addEventListener('mouseup', (event) => {
    draggedKnob = null;
});

// Note: Double-click to reset is not yet implemented (dblclick event not available)
// Use right-click menu "Reset to Default" instead

// Start
console.log('Audio Plugin UI Demo');
console.log('- Drag knobs to adjust parameters');
console.log('- Right-click knobs for context menu');
console.log('- Click the gear icon for settings/presets');
console.log('- Click the filter type dropdown to change filter');

requestAnimationFrame(loop);
