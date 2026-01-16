// PD-84 Phase Distortion Synthesizer
// A vintage 1984-inspired synth UI mockup
// Styled after Casio CZ-101/CZ-1000 with membrane buttons and silver panel

// ============================================================================
// LayoutNode - Flexbox container/item
// ============================================================================

class LayoutNode {
    static _nextId = 1;

    constructor(options = {}) {
        this._id = options.id || `node_${LayoutNode._nextId++}`;
        this._children = [];
        this._parent = null;
        this._layout = { x: 0, y: 0, width: 0, height: 0 };

        this._flexDirection = options.flexDirection || 'row';
        this._justifyContent = options.justifyContent || 'flex-start';
        this._alignItems = options.alignItems || 'stretch';
        this._gap = options.gap || 0;
        this._flex = options.flex !== undefined ? options.flex : 0;
        this._flexGrow = options.flexGrow !== undefined ? options.flexGrow : (options.flex || 0);

        this._width = options.width;
        this._height = options.height;
        this._minHeight = options.minHeight;
        this._padding = this._parseEdges(options.padding);
        this._margin = this._parseEdges(options.margin);

        this._backgroundColor = options.backgroundColor;
        this._borderColor = options.borderColor;
        this._borderWidth = options.borderWidth || 0;
        this._borderRadius = options.borderRadius || 0;
    }

    _parseEdges(value) {
        if (value === undefined || value === null) return { top: 0, right: 0, bottom: 0, left: 0 };
        if (typeof value === 'number') return { top: value, right: value, bottom: value, left: value };
        if (Array.isArray(value)) {
            if (value.length === 2) return { top: value[0], right: value[1], bottom: value[0], left: value[1] };
            if (value.length === 4) return { top: value[0], right: value[1], bottom: value[2], left: value[3] };
        }
        return { top: value.top || 0, right: value.right || 0, bottom: value.bottom || 0, left: value.left || 0 };
    }

    get layout() { return this._layout; }
    get children() { return this._children; }
    get id() { return this._id; }

    appendChild(child) {
        if (child._parent) child._parent.removeChild(child);
        this._children.push(child);
        child._parent = this;
        return child;
    }

    removeChild(child) {
        const idx = this._children.indexOf(child);
        if (idx !== -1) { this._children.splice(idx, 1); child._parent = null; }
        return child;
    }

    findById(id) {
        if (this._id === id) return this;
        for (const child of this._children) {
            const found = child.findById(id);
            if (found) return found;
        }
        return null;
    }

    computeLayout(availableWidth, availableHeight) {
        this._computeNode(0, 0, availableWidth, availableHeight);
    }

    _computeNode(x, y, availableWidth, availableHeight) {
        let width = this._resolveDimension(this._width, availableWidth) || availableWidth;
        let height = this._resolveDimension(this._height, availableHeight) || availableHeight;
        if (this._minHeight !== undefined) height = Math.max(height, this._minHeight);

        this._layout = { x, y, width, height };

        const contentX = x + this._padding.left;
        const contentY = y + this._padding.top;
        const contentWidth = width - this._padding.left - this._padding.right;
        const contentHeight = height - this._padding.top - this._padding.bottom;

        if (this._children.length === 0) return;

        const isRow = this._flexDirection === 'row';
        const mainSize = isRow ? contentWidth : contentHeight;
        const crossSize = isRow ? contentHeight : contentWidth;

        let totalFixed = 0, totalFlex = 0;
        const childSizes = [];

        for (const child of this._children) {
            const dimValue = isRow ? child._width : child._height;
            if (child._flexGrow > 0 && dimValue === undefined) {
                totalFlex += child._flexGrow;
                childSizes.push({ child, size: 0, flex: child._flexGrow });
            } else {
                const size = this._resolveDimension(dimValue, mainSize) || 0;
                totalFixed += size;
                childSizes.push({ child, size, flex: 0 });
            }
        }

        const totalGap = this._gap * (this._children.length - 1);
        totalFixed += totalGap;
        const remainingSpace = Math.max(0, mainSize - totalFixed);

        if (totalFlex > 0) {
            for (const cs of childSizes) {
                if (cs.flex > 0) cs.size = (cs.flex / totalFlex) * remainingSpace;
            }
        }

        let mainPos = 0;
        for (let i = 0; i < childSizes.length; i++) {
            const { child, size } = childSizes[i];
            const childCrossSize = isRow
                ? (this._resolveDimension(child._height, crossSize) || crossSize)
                : (this._resolveDimension(child._width, crossSize) || crossSize);

            const childX = contentX + (isRow ? mainPos : 0);
            const childY = contentY + (isRow ? 0 : mainPos);
            child._computeNode(childX, childY, isRow ? size : childCrossSize, isRow ? childCrossSize : size);
            mainPos += size + this._gap;
        }
    }

    _resolveDimension(value, available) {
        if (value === undefined || value === 'auto') return undefined;
        if (typeof value === 'number') return value;
        if (typeof value === 'string' && value.endsWith('%')) return (parseFloat(value) / 100) * available;
        return parseFloat(value) || undefined;
    }

    render(ctx) {
        const { x, y, width, height } = this._layout;
        if (this._backgroundColor) {
            ctx.fillStyle = this._backgroundColor;
            if (this._borderRadius > 0) {
                ctx.beginPath();
                ctx.roundRect(x, y, width, height, this._borderRadius);
                ctx.fill();
            } else {
                ctx.fillRect(x, y, width, height);
            }
        }
        if (this._borderWidth > 0 && this._borderColor) {
            ctx.strokeStyle = this._borderColor;
            ctx.lineWidth = this._borderWidth;
            ctx.strokeRect(x, y, width, height);
        }
        for (const child of this._children) child.render(ctx);
    }
}

// ============================================================================
// CZ-STYLE COLOR PALETTE (based on CZ-1)
// ============================================================================
const colors = {
    // Panel colors - dark charcoal like CZ-1
    panelBg: '#1a1a1e',
    panelLight: '#252528',
    panelDark: '#101012',
    panelStripe: '#0a0a0c',

    // Section backgrounds
    sectionBg: '#141416',
    sectionBorder: '#0a0a0c',

    // CZ-style blue membrane buttons (navy/royal blue like CZ-1)
    buttonBlue: '#2848a0',
    buttonBlueLight: '#3858b8',
    buttonBlueDark: '#1830708',
    buttonBluePressed: '#5078e0',

    // Cyan accent color (for labels and highlights)
    accentCyan: '#00c8d0',
    accentCyanDim: '#008890',

    // Red button (like CZ WRITE button)
    buttonRed: '#c03030',
    buttonRedLight: '#e04040',

    // Grey buttons
    buttonGrey: '#383840',
    buttonGreyLight: '#484850',

    // LCD Display (green like CZ)
    lcdBg: '#0a1808',
    lcdText: '#30e830',
    lcdTextDim: '#186818',

    // Text
    textWhite: '#ffffff',
    textLight: '#a0a0a0',
    textDark: '#505050',
    textCyan: '#00c8d0',

    // Keyboard
    keyWhite: '#e8e8e0',
    keyWhitePressed: '#4080c0',
    keyBlack: '#181818',
    keyBlackPressed: '#2848a0',
};

// ============================================================================
// PRESET NAMES - 80 Sounds from 1984
// ============================================================================
const presetNames = [
    "BRASS 1", "BRASS 2", "STRINGS 1", "STRINGS 2",
    "ORGAN 1", "ORGAN 2", "PIANO 1", "PIANO 2",
    "CLAV 1", "CLAV 2", "GUITAR 1", "GUITAR 2",
    "BASS 1", "BASS 2", "SYNTH 1", "SYNTH 2",
    "BELL 1", "BELL 2", "MALLET 1", "MALLET 2",
    "LEAD 1", "LEAD 2", "PAD 1", "PAD 2",
    "VOICE 1", "VOICE 2", "WIND 1", "WIND 2",
    "PLUCK 1", "PLUCK 2", "PERC 1", "PERC 2",
    "BRASS 3", "BRASS 4", "STRINGS 3", "STRINGS 4",
    "ORGAN 3", "ORGAN 4", "PIANO 3", "PIANO 4",
    "SYNBASS 1", "SYNBASS 2", "SYNLEAD 1", "SYNLEAD 2",
    "ATMOSPHERE", "WARM PAD", "BRIGHT PAD", "DARK PAD",
    "E.PIANO 1", "E.PIANO 2", "VIBES", "MARIMBA",
    "HARP", "KOTO", "SHAMISEN", "SITAR",
    "HARPSICH", "CELESTA", "MUSIC BOX", "GLOCKEN",
    "TUBULAR", "CHIME", "BELL 3", "BELL 4",
    "NOISE 1", "NOISE 2", "EFFECT 1", "EFFECT 2",
    "SWEEP 1", "SWEEP 2", "RESO 1", "RESO 2",
    "DIGITAL 1", "DIGITAL 2", "ANALOG 1", "ANALOG 2",
    "SPACE 1", "SPACE 2", "COSMIC 1", "COSMIC 2"
];

// ============================================================================
// STATE
// ============================================================================
let currentPreset = 0;
let currentBank = 0;
const PRESETS_PER_BANK = 16;
const TOTAL_BANKS = 5;

// CZ-style parameters (displayed as 0-99 values)
const params = {
    // DCO
    waveform: 2,      // 1-8
    octave: 0,        // -2 to +2 (stored as 0-4)
    detune: 0,        // 0-99

    // DCW (phase distortion)
    dcwDepth: 50,     // 0-99
    dcwEnv: 50,       // 0-99

    // DCA
    dcaLevel: 99,     // 0-99
    dcaEnv: 50,       // 0-99

    // Envelope (8 stages: rate, level pairs)
    envRates: [99, 80, 60, 40, 30, 20, 10, 0],
    envLevels: [99, 80, 70, 60, 50, 30, 10, 0],
};

const waveforms = ['1:SAW', '2:SQR', '3:PULSE', '4:DPULSE', '5:SINE', '6:RESO1', '7:RESO2', '8:RESO3'];

let mouseX = 0, mouseY = 0;
let isDragging = false;
let dragTarget = null;

const pressedKeys = new Set();
const NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const NUM_OCTAVES = 2;
const KEYS_PER_OCTAVE = 12;
const WHITE_KEYS_PER_OCTAVE = 7;

const buttonHitAreas = [];
const keyHitAreas = [];
const envHitAreas = [];
let pitchBendArea = null;
let modWheelArea = null;

// Pitch bend state (0 = center, -1 to +1 range)
let pitchBend = 0;
let isPitchBendDragging = false;

// Modulation wheel state (0 to 1 range, doesn't spring back)
let modWheel = 0;
let isModWheelDragging = false;

// Currently selected parameter for editing
let selectedParam = 'waveform';
let editValue = params.waveform;

// ============================================================================
// LAYOUT
// ============================================================================
let layoutRoot;

function createLayout() {
    layoutRoot = new LayoutNode({
        id: 'root',
        flexDirection: 'column',
        padding: 0,
        gap: 0
    });

    // Top panel (silver area with logo and LCD)
    layoutRoot.appendChild(new LayoutNode({
        id: 'topPanel',
        height: 70,
        backgroundColor: colors.panelBg
    }));

    // Main control section (dark area with buttons)
    layoutRoot.appendChild(new LayoutNode({
        id: 'controls',
        height: 180,
        backgroundColor: colors.sectionBg
    }));

    // Bottom silver strip
    layoutRoot.appendChild(new LayoutNode({
        id: 'bottomStrip',
        height: 8,
        backgroundColor: colors.panelBg
    }));

    // Keyboard row (pitch bend + mod wheel + keyboard)
    const keyboardRow = new LayoutNode({
        id: 'keyboardRow',
        flexDirection: 'row',
        flex: 1,
        minHeight: 70,
        gap: 0
    });

    // Pitch bend wheel section
    keyboardRow.appendChild(new LayoutNode({
        id: 'pitchBend',
        width: 50,
        backgroundColor: colors.panelDark
    }));

    // Modulation wheel section
    keyboardRow.appendChild(new LayoutNode({
        id: 'modWheel',
        width: 50,
        backgroundColor: colors.panelDark
    }));

    // Keyboard
    keyboardRow.appendChild(new LayoutNode({
        id: 'keyboard',
        flex: 1,
        backgroundColor: colors.panelDark
    }));

    layoutRoot.appendChild(keyboardRow);
}

createLayout();

// ============================================================================
// DRAWING - CZ STYLE COMPONENTS
// ============================================================================

function drawMembraneButton(x, y, w, h, text, active, color = colors.buttonBlue, small = false) {
    // Button base (recessed look)
    ctx.fillStyle = colors.sectionBg;
    ctx.fillRect(x - 1, y - 1, w + 2, h + 2);

    // Button face
    const grad = ctx.createLinearGradient(x, y, x, y + h);
    if (active) {
        grad.addColorStop(0, colors.buttonBluePressed);
        grad.addColorStop(0.5, colors.buttonBlueLight);
        grad.addColorStop(1, colors.buttonBlue);
    } else if (color === colors.buttonRed) {
        grad.addColorStop(0, colors.buttonRedLight);
        grad.addColorStop(0.3, colors.buttonRed);
        grad.addColorStop(1, '#801818');
    } else {
        grad.addColorStop(0, colors.buttonBlueLight);
        grad.addColorStop(0.3, color);
        grad.addColorStop(1, '#182860');
    }

    ctx.fillStyle = grad;
    ctx.beginPath();
    ctx.roundRect(x, y, w, h, 2);
    ctx.fill();

    // Highlight edge
    ctx.strokeStyle = active ? '#ffffff' : 'rgba(255,255,255,0.2)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(x + 2, y + 1);
    ctx.lineTo(x + w - 2, y + 1);
    ctx.stroke();

    // Text
    ctx.font = small ? 'bold 8px sans-serif' : 'bold 9px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillStyle = active ? '#fff' : '#e0e0e0';
    ctx.fillText(text, x + w / 2, y + h / 2);
    ctx.textBaseline = 'alphabetic';

    return { x, y, w, h };
}

// 7-segment display digit renderer
function draw7Segment(cx, cy, digit, size, color, dimColor) {
    const w = size * 0.6;  // width of digit
    const h = size;        // height of digit
    const t = size * 0.12; // segment thickness
    const g = size * 0.04; // gap between segments

    // Segment positions: [x, y, width, height, isHorizontal]
    // Segments: 0=top, 1=top-right, 2=bottom-right, 3=bottom, 4=bottom-left, 5=top-left, 6=middle
    const segments = [
        [cx - w/2 + t/2 + g, cy - h/2, w - t - g*2, t, true],           // 0: top
        [cx + w/2 - t, cy - h/2 + t/2 + g, t, h/2 - t - g*2, false],    // 1: top-right
        [cx + w/2 - t, cy + g, t, h/2 - t - g*2, false],                // 2: bottom-right
        [cx - w/2 + t/2 + g, cy + h/2 - t, w - t - g*2, t, true],       // 3: bottom
        [cx - w/2, cy + g, t, h/2 - t - g*2, false],                    // 4: bottom-left
        [cx - w/2, cy - h/2 + t/2 + g, t, h/2 - t - g*2, false],        // 5: top-left
        [cx - w/2 + t/2 + g, cy - t/2, w - t - g*2, t, true],           // 6: middle
    ];

    // Which segments are on for each digit (0-9)
    const digitMap = [
        [1,1,1,1,1,1,0], // 0
        [0,1,1,0,0,0,0], // 1
        [1,1,0,1,1,0,1], // 2
        [1,1,1,1,0,0,1], // 3
        [0,1,1,0,0,1,1], // 4
        [1,0,1,1,0,1,1], // 5
        [1,0,1,1,1,1,1], // 6
        [1,1,1,0,0,0,0], // 7
        [1,1,1,1,1,1,1], // 8
        [1,1,1,1,0,1,1], // 9
    ];

    const pattern = digitMap[digit] || digitMap[0];

    segments.forEach((seg, i) => {
        const [sx, sy, sw, sh, isHoriz] = seg;
        const isOn = pattern[i];

        // Draw dim segment (always visible for LCD effect)
        ctx.fillStyle = dimColor;
        if (isHoriz) {
            // Pointed ends for horizontal segments
            ctx.beginPath();
            ctx.moveTo(sx + t/2, sy);
            ctx.lineTo(sx + sw - t/2, sy);
            ctx.lineTo(sx + sw, sy + sh/2);
            ctx.lineTo(sx + sw - t/2, sy + sh);
            ctx.lineTo(sx + t/2, sy + sh);
            ctx.lineTo(sx, sy + sh/2);
            ctx.closePath();
            ctx.fill();
        } else {
            // Pointed ends for vertical segments
            ctx.beginPath();
            ctx.moveTo(sx + sw/2, sy);
            ctx.lineTo(sx + sw, sy + t/2);
            ctx.lineTo(sx + sw, sy + sh - t/2);
            ctx.lineTo(sx + sw/2, sy + sh);
            ctx.lineTo(sx, sy + sh - t/2);
            ctx.lineTo(sx, sy + t/2);
            ctx.closePath();
            ctx.fill();
        }

        // Draw lit segment on top
        if (isOn) {
            ctx.shadowColor = color;
            ctx.shadowBlur = 8;
            ctx.fillStyle = color;
            if (isHoriz) {
                ctx.beginPath();
                ctx.moveTo(sx + t/2, sy);
                ctx.lineTo(sx + sw - t/2, sy);
                ctx.lineTo(sx + sw, sy + sh/2);
                ctx.lineTo(sx + sw - t/2, sy + sh);
                ctx.lineTo(sx + t/2, sy + sh);
                ctx.lineTo(sx, sy + sh/2);
                ctx.closePath();
                ctx.fill();
            } else {
                ctx.beginPath();
                ctx.moveTo(sx + sw/2, sy);
                ctx.lineTo(sx + sw, sy + t/2);
                ctx.lineTo(sx + sw, sy + sh - t/2);
                ctx.lineTo(sx + sw/2, sy + sh);
                ctx.lineTo(sx, sy + sh - t/2);
                ctx.lineTo(sx, sy + t/2);
                ctx.closePath();
                ctx.fill();
            }
            ctx.shadowBlur = 0;
        }
    });
}

function drawLCDDisplay(x, y, w, h) {
    // Outer bezel (dark, recessed look)
    ctx.fillStyle = '#0a0a0a';
    ctx.beginPath();
    ctx.roundRect(x - 5, y - 5, w + 10, h + 10, 3);
    ctx.fill();

    // Inner bezel highlight (3D effect)
    ctx.strokeStyle = '#252525';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(x - 4, y + h + 3);
    ctx.lineTo(x - 4, y - 3);
    ctx.lineTo(x + w + 3, y - 3);
    ctx.stroke();

    ctx.strokeStyle = '#000000';
    ctx.beginPath();
    ctx.moveTo(x + w + 3, y - 3);
    ctx.lineTo(x + w + 3, y + h + 3);
    ctx.lineTo(x - 4, y + h + 3);
    ctx.stroke();

    // LCD backlight glow (the key to the retro look)
    const glowGrad = ctx.createRadialGradient(
        x + w / 2, y + h / 2, 0,
        x + w / 2, y + h / 2, Math.max(w, h) * 0.7
    );
    glowGrad.addColorStop(0, '#0a2810');
    glowGrad.addColorStop(0.5, '#071a0a');
    glowGrad.addColorStop(1, '#030a04');
    ctx.fillStyle = glowGrad;
    ctx.beginPath();
    ctx.roundRect(x, y, w, h, 2);
    ctx.fill();

    // Backlight hotspot (brighter center)
    const hotspotGrad = ctx.createRadialGradient(
        x + w * 0.3, y + h * 0.4, 0,
        x + w * 0.3, y + h * 0.4, w * 0.6
    );
    hotspotGrad.addColorStop(0, 'rgba(20, 60, 20, 0.4)');
    hotspotGrad.addColorStop(1, 'rgba(0, 0, 0, 0)');
    ctx.fillStyle = hotspotGrad;
    ctx.fillRect(x, y, w, h);

    // Scanlines (more visible for retro effect)
    ctx.fillStyle = 'rgba(0, 0, 0, 0.15)';
    for (let i = 0; i < h; i += 2) {
        ctx.fillRect(x, y + i, w, 1);
    }

    // Vertical pixel columns (subtle)
    ctx.fillStyle = 'rgba(0, 0, 0, 0.03)';
    for (let i = 0; i < w; i += 3) {
        ctx.fillRect(x + i, y, 1, h);
    }

    // Preset number using 7-segment display
    const presetNumber = currentBank * PRESETS_PER_BANK + currentPreset + 1;
    const digit1 = Math.floor(presetNumber / 10);
    const digit2 = presetNumber % 10;
    const presetName = presetNames[currentBank * PRESETS_PER_BANK + currentPreset];

    // Draw 7-segment digits for preset number
    const segSize = 22;
    const segY = y + 18;
    draw7Segment(x + 14, segY, digit1, segSize, '#30ff30', '#0a200a');
    draw7Segment(x + 32, segY, digit2, segSize, '#30ff30', '#0a200a');

    // Preset name with LCD-style font and glow
    ctx.font = 'bold 14px "Menlo", "Monaco", "Consolas", monospace';
    ctx.textAlign = 'left';

    // Outer glow (bloom)
    ctx.shadowColor = '#20ff20';
    ctx.shadowBlur = 10;
    ctx.fillStyle = 'rgba(32, 255, 32, 0.3)';
    ctx.fillText(presetName, x + 50, y + 22);

    // Core text (bright)
    ctx.shadowBlur = 4;
    ctx.fillStyle = colors.lcdText;
    ctx.fillText(presetName, x + 50, y + 22);

    // Second line - current parameter (dimmer)
    ctx.font = '11px "Menlo", "Monaco", "Consolas", monospace';

    let paramDisplay = '';
    if (selectedParam === 'waveform') paramDisplay = `WAVE: ${waveforms[params.waveform - 1] || '1:SAW'}`;
    else if (selectedParam === 'octave') paramDisplay = `OCT: ${params.octave - 2}`;
    else if (selectedParam === 'detune') paramDisplay = `DETUNE: ${params.detune}`;
    else if (selectedParam === 'dcwDepth') paramDisplay = `DCW DEPTH: ${params.dcwDepth}`;
    else if (selectedParam === 'dcwEnv') paramDisplay = `DCW ENV: ${params.dcwEnv}`;
    else if (selectedParam === 'dcaLevel') paramDisplay = `DCA LEVEL: ${params.dcaLevel}`;
    else if (selectedParam === 'dcaEnv') paramDisplay = `DCA ENV: ${params.dcaEnv}`;

    // Dimmer text with subtle glow
    ctx.shadowColor = '#18a818';
    ctx.shadowBlur = 3;
    ctx.fillStyle = colors.lcdTextDim;
    ctx.fillText(paramDisplay, x + 8, y + 40);

    // Bank indicator (bright)
    ctx.textAlign = 'right';
    ctx.shadowColor = '#20ff20';
    ctx.shadowBlur = 5;
    ctx.fillStyle = colors.lcdText;
    ctx.font = 'bold 11px "Menlo", "Monaco", "Consolas", monospace';
    ctx.fillText('BANK ' + String.fromCharCode(65 + currentBank), x + w - 8, y + 40);

    ctx.shadowBlur = 0;

    // Edge vignette (darker corners)
    const vignetteGrad = ctx.createRadialGradient(
        x + w / 2, y + h / 2, Math.min(w, h) * 0.3,
        x + w / 2, y + h / 2, Math.max(w, h) * 0.7
    );
    vignetteGrad.addColorStop(0, 'rgba(0, 0, 0, 0)');
    vignetteGrad.addColorStop(1, 'rgba(0, 0, 0, 0.3)');
    ctx.fillStyle = vignetteGrad;
    ctx.beginPath();
    ctx.roundRect(x, y, w, h, 2);
    ctx.fill();

    // Glass reflection (subtle highlight)
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.05)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(x + 2, y + 1);
    ctx.lineTo(x + w - 2, y + 1);
    ctx.stroke();
}

function drawSectionLabel(x, y, text, color = colors.accentCyan) {
    ctx.font = 'bold 10px sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = color;
    ctx.fillText(text, x, y);

    // Cyan accent bar under label (like CZ-1)
    const textWidth = ctx.measureText(text).width;
    ctx.fillStyle = color;
    ctx.fillRect(x, y + 4, textWidth + 10, 2);
}

// ============================================================================
// SECTION RENDERERS
// ============================================================================

function renderTopPanel(bounds) {
    const { x, y, width, height } = bounds;

    // Dark charcoal background like CZ-1
    ctx.fillStyle = colors.panelBg;
    ctx.fillRect(x, y, width, height);

    // Subtle top edge highlight
    ctx.strokeStyle = colors.panelLight;
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(x, y + 1);
    ctx.lineTo(x + width, y + 1);
    ctx.stroke();

    // Bottom edge line
    ctx.strokeStyle = colors.panelDark;
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(x, y + height - 1);
    ctx.lineTo(x + width, y + height - 1);
    ctx.stroke();

    // Logo - CASIO in white, PD-84 in cyan (like CZ-1)
    ctx.font = 'bold 22px sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = colors.textWhite;
    ctx.fillText('CASIO', x + 15, y + 26);

    ctx.font = 'bold 16px sans-serif';
    ctx.fillStyle = colors.accentCyan;
    ctx.fillText('PD-84', x + 95, y + 26);

    ctx.font = '9px sans-serif';
    ctx.fillStyle = colors.textLight;
    ctx.fillText('PHASE DISTORTION SYNTHESIZER', x + 15, y + 42);

    // LCD Display (centered)
    const lcdW = Math.min(260, width * 0.4);
    const lcdH = 50;
    const lcdX = x + width / 2 - lcdW / 2 + 50;
    const lcdY = y + (height - lcdH) / 2;
    drawLCDDisplay(lcdX, lcdY, lcdW, lcdH);

    // Data entry buttons on right
    const btnY = y + 15;
    const btnW = 35;
    const btnH = 18;
    const rightX = x + width - 100;

    buttonHitAreas.push({ ...drawMembraneButton(rightX, btnY, btnW, btnH, '▼', false), action: 'decrement' });
    buttonHitAreas.push({ ...drawMembraneButton(rightX + 40, btnY, btnW, btnH, '▲', false), action: 'increment' });

    ctx.font = '8px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = colors.textCyan;
    ctx.fillText('VALUE', rightX + 37, btnY + btnH + 12);
}

function renderControls(bounds) {
    const { x, y, width, height } = bounds;

    // Dark background
    ctx.fillStyle = colors.sectionBg;
    ctx.fillRect(x, y, width, height);

    // Grid pattern (subtle)
    ctx.strokeStyle = 'rgba(255,255,255,0.03)';
    ctx.lineWidth = 1;
    for (let gx = x; gx < x + width; gx += 20) {
        ctx.beginPath();
        ctx.moveTo(gx, y);
        ctx.lineTo(gx, y + height);
        ctx.stroke();
    }

    const sectionWidth = (width - 40) / 4;
    const startY = y + 25;
    const btnW = 42;
    const btnH = 22;
    const btnGap = 4;

    // === DCO SECTION ===
    let sx = x + 15;
    drawSectionLabel(sx, y + 15, 'DCO', colors.accentCyan);

    const dcoParams = [
        { label: 'WAVE', param: 'waveform' },
        { label: 'OCTAVE', param: 'octave' },
        { label: 'DETUNE', param: 'detune' },
    ];

    dcoParams.forEach((p, i) => {
        const bx = sx + (i % 3) * (btnW + btnGap);
        const by = startY + Math.floor(i / 3) * (btnH + btnGap + 15);
        const isSelected = selectedParam === p.param;
        buttonHitAreas.push({
            ...drawMembraneButton(bx, by, btnW, btnH, p.label, isSelected),
            action: 'selectParam',
            param: p.param
        });
    });

    // === DCW SECTION ===
    sx = x + 15 + sectionWidth;
    drawSectionLabel(sx, y + 15, 'DCW', colors.accentCyan);

    const dcwParams = [
        { label: 'DEPTH', param: 'dcwDepth' },
        { label: 'ENV', param: 'dcwEnv' },
    ];

    dcwParams.forEach((p, i) => {
        const bx = sx + i * (btnW + btnGap);
        const by = startY;
        const isSelected = selectedParam === p.param;
        buttonHitAreas.push({
            ...drawMembraneButton(bx, by, btnW, btnH, p.label, isSelected),
            action: 'selectParam',
            param: p.param
        });
    });

    // === DCA SECTION ===
    sx = x + 15 + sectionWidth * 2;
    drawSectionLabel(sx, y + 15, 'DCA', colors.accentCyan);

    const dcaParams = [
        { label: 'LEVEL', param: 'dcaLevel' },
        { label: 'ENV', param: 'dcaEnv' },
    ];

    dcaParams.forEach((p, i) => {
        const bx = sx + i * (btnW + btnGap);
        const by = startY;
        const isSelected = selectedParam === p.param;
        buttonHitAreas.push({
            ...drawMembraneButton(bx, by, btnW, btnH, p.label, isSelected),
            action: 'selectParam',
            param: p.param
        });
    });

    // === PRESET SECTION ===
    sx = x + 15 + sectionWidth * 3;
    drawSectionLabel(sx, y + 15, 'PRESET', colors.accentCyan);

    // Preset number buttons (1-8, 9-16)
    const presetBtnW = 28;
    const presetBtnH = 20;

    for (let row = 0; row < 2; row++) {
        for (let col = 0; col < 8; col++) {
            const presetIdx = row * 8 + col;
            const bx = sx + col * (presetBtnW + 2) - sectionWidth * 0.3;
            const by = startY + row * (presetBtnH + 4);
            const isActive = presetIdx === currentPreset;

            buttonHitAreas.push({
                ...drawMembraneButton(bx, by, presetBtnW, presetBtnH, String(presetIdx + 1), isActive, colors.buttonBlue, true),
                action: 'preset',
                index: presetIdx
            });
        }
    }

    // Bank buttons (red like CZ WRITE button)
    const bankY = startY + 55;
    buttonHitAreas.push({
        ...drawMembraneButton(sx - sectionWidth * 0.3, bankY, 35, 20, 'BANK-', false, colors.buttonRed, true),
        action: 'bankPrev'
    });
    buttonHitAreas.push({
        ...drawMembraneButton(sx - sectionWidth * 0.3 + 40, bankY, 35, 20, 'BANK+', false, colors.buttonRed, true),
        action: 'bankNext'
    });

    // === ENVELOPE DISPLAY ===
    const envX = x + 15;
    const envY = y + 80;
    const envW = sectionWidth * 2.5;
    const envH = 80;

    drawSectionLabel(envX, envY - 5, 'ENVELOPE', colors.accentCyan);

    // Envelope background
    ctx.fillStyle = '#0a0a0a';
    ctx.fillRect(envX, envY + 5, envW, envH);
    ctx.strokeStyle = '#333';
    ctx.lineWidth = 1;
    ctx.strokeRect(envX, envY + 5, envW, envH);

    // Grid lines
    ctx.strokeStyle = 'rgba(255,255,255,0.05)';
    ctx.lineWidth = 1;
    const stepW = envW / 8;
    for (let i = 1; i < 8; i++) {
        ctx.beginPath();
        ctx.moveTo(envX + stepW * i, envY + 5);
        ctx.lineTo(envX + stepW * i, envY + 5 + envH);
        ctx.stroke();
    }

    // Calculate envelope points
    const envPoints = [];
    for (let i = 0; i < 8; i++) {
        const px = envX + stepW * (i + 0.5);
        const level = params.envLevels[i] / 99;
        const py = envY + 5 + envH - level * (envH - 10);
        envPoints.push({ x: px, y: py, level });
    }

    // Draw envelope curve
    ctx.strokeStyle = colors.accentCyan;
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.moveTo(envX, envY + 5 + envH);
    for (const pt of envPoints) {
        ctx.lineTo(pt.x, pt.y);
    }
    ctx.lineTo(envX + envW, envY + 5 + envH);
    ctx.stroke();

    // Fill under curve
    ctx.fillStyle = 'rgba(0, 160, 160, 0.2)';
    ctx.beginPath();
    ctx.moveTo(envX, envY + 5 + envH);
    for (const pt of envPoints) {
        ctx.lineTo(pt.x, pt.y);
    }
    ctx.lineTo(envX + envW, envY + 5 + envH);
    ctx.closePath();
    ctx.fill();

    // Draw draggable handles and store hit areas
    const handleRadius = 8;
    for (let i = 0; i < 8; i++) {
        const pt = envPoints[i];
        const isHovered = dragTarget && dragTarget.type === 'envelope' && dragTarget.index === i;

        // Handle glow
        if (isHovered) {
            ctx.shadowColor = colors.accentCyan;
            ctx.shadowBlur = 10;
        }

        // Handle outer ring
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, handleRadius, 0, Math.PI * 2);
        ctx.fillStyle = isHovered ? colors.buttonBluePressed : colors.buttonBlue;
        ctx.fill();

        // Handle inner
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, handleRadius - 3, 0, Math.PI * 2);
        ctx.fillStyle = isHovered ? colors.accentCyan : '#1a1a1a';
        ctx.fill();

        ctx.shadowBlur = 0;

        // Store hit area
        envHitAreas.push({
            x: pt.x - handleRadius,
            y: pt.y - handleRadius,
            w: handleRadius * 2,
            h: handleRadius * 2,
            index: i,
            envY: envY + 5,
            envH: envH - 10
        });
    }

    // Stage labels
    ctx.font = '7px sans-serif';
    ctx.fillStyle = colors.textLight;
    ctx.textAlign = 'center';
    for (let i = 0; i < 8; i++) {
        ctx.fillText(String(i + 1), envX + stepW * (i + 0.5), envY + envH + 18);
    }
}

function renderPitchBend(bounds) {
    const { x, y, width, height } = bounds;

    // Background
    ctx.fillStyle = colors.panelDark;
    ctx.fillRect(x, y, width, height);

    // Label
    ctx.font = 'bold 8px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = colors.textLight;
    ctx.fillText('BEND', x + width / 2, y + 12);

    // Wheel track area
    const trackX = x + 10;
    const trackY = y + 20;
    const trackW = width - 20;
    const trackH = height - 30;

    // Track background (recessed)
    ctx.fillStyle = '#0a0a0a';
    ctx.beginPath();
    ctx.roundRect(trackX, trackY, trackW, trackH, 4);
    ctx.fill();

    // Track border
    ctx.strokeStyle = '#333';
    ctx.lineWidth = 1;
    ctx.stroke();

    // Center line
    const centerY = trackY + trackH / 2;
    ctx.strokeStyle = colors.buttonBlueDark;
    ctx.lineWidth = 1;
    ctx.setLineDash([2, 2]);
    ctx.beginPath();
    ctx.moveTo(trackX + 4, centerY);
    ctx.lineTo(trackX + trackW - 4, centerY);
    ctx.stroke();
    ctx.setLineDash([]);

    // Wheel position (pitchBend: -1 to +1, map to track)
    const wheelH = 24;
    const wheelTravel = trackH - wheelH - 8;
    const wheelY = centerY - (pitchBend * wheelTravel / 2) - wheelH / 2;

    // Wheel shadow
    ctx.shadowColor = 'rgba(0,0,0,0.5)';
    ctx.shadowBlur = 4;
    ctx.shadowOffsetY = 2;

    // Wheel body
    const wheelGrad = ctx.createLinearGradient(trackX + 2, wheelY, trackX + trackW - 2, wheelY);
    wheelGrad.addColorStop(0, '#4a4a4a');
    wheelGrad.addColorStop(0.3, '#606060');
    wheelGrad.addColorStop(0.5, '#707070');
    wheelGrad.addColorStop(0.7, '#606060');
    wheelGrad.addColorStop(1, '#4a4a4a');

    ctx.fillStyle = wheelGrad;
    ctx.beginPath();
    ctx.roundRect(trackX + 3, wheelY, trackW - 6, wheelH, 3);
    ctx.fill();

    ctx.shadowBlur = 0;
    ctx.shadowOffsetY = 0;

    // Wheel grooves (texture)
    ctx.strokeStyle = 'rgba(0,0,0,0.3)';
    ctx.lineWidth = 1;
    for (let i = 0; i < 5; i++) {
        const gy = wheelY + 4 + i * 4;
        ctx.beginPath();
        ctx.moveTo(trackX + 6, gy);
        ctx.lineTo(trackX + trackW - 6, gy);
        ctx.stroke();
    }

    // Wheel highlight
    ctx.strokeStyle = 'rgba(255,255,255,0.2)';
    ctx.beginPath();
    ctx.moveTo(trackX + 5, wheelY + 2);
    ctx.lineTo(trackX + trackW - 5, wheelY + 2);
    ctx.stroke();

    // Center indicator on wheel
    if (Math.abs(pitchBend) < 0.05) {
        ctx.fillStyle = colors.accentCyan;
        ctx.beginPath();
        ctx.arc(trackX + trackW / 2, wheelY + wheelH / 2, 3, 0, Math.PI * 2);
        ctx.fill();
    }

    // Store hit area for interaction
    pitchBendArea = {
        x: trackX,
        y: trackY,
        w: trackW,
        h: trackH,
        centerY: centerY,
        wheelTravel: wheelTravel
    };

    // Value display
    ctx.font = '8px monospace';
    ctx.textAlign = 'center';
    ctx.fillStyle = pitchBend !== 0 ? colors.accentCyan : colors.textDark;
    const bendDisplay = pitchBend >= 0 ? '+' + (pitchBend * 100).toFixed(0) : (pitchBend * 100).toFixed(0);
    ctx.fillText(bendDisplay, x + width / 2, y + height - 4);
}

function renderModWheel(bounds) {
    const { x, y, width, height } = bounds;

    // Background
    ctx.fillStyle = colors.panelDark;
    ctx.fillRect(x, y, width, height);

    // Divider line on left
    ctx.strokeStyle = '#404040';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(x, y);
    ctx.lineTo(x, y + height);
    ctx.stroke();

    // Label
    ctx.font = 'bold 8px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = colors.textLight;
    ctx.fillText('MOD', x + width / 2, y + 12);

    // Wheel track area
    const trackX = x + 10;
    const trackY = y + 20;
    const trackW = width - 20;
    const trackH = height - 30;

    // Track background (recessed)
    ctx.fillStyle = '#0a0a0a';
    ctx.beginPath();
    ctx.roundRect(trackX, trackY, trackW, trackH, 4);
    ctx.fill();

    // Track border
    ctx.strokeStyle = '#333';
    ctx.lineWidth = 1;
    ctx.stroke();

    // Bottom marker (zero position)
    const bottomY = trackY + trackH - 8;
    ctx.strokeStyle = colors.buttonRed;
    ctx.lineWidth = 1;
    ctx.setLineDash([2, 2]);
    ctx.beginPath();
    ctx.moveTo(trackX + 4, bottomY);
    ctx.lineTo(trackX + trackW - 4, bottomY);
    ctx.stroke();
    ctx.setLineDash([]);

    // Wheel position (modWheel: 0 to 1, map to track - 0 at bottom, 1 at top)
    const wheelH = 24;
    const wheelTravel = trackH - wheelH - 8;
    const wheelY = bottomY - wheelH / 2 - (modWheel * wheelTravel);

    // Wheel shadow
    ctx.shadowColor = 'rgba(0,0,0,0.5)';
    ctx.shadowBlur = 4;
    ctx.shadowOffsetY = 2;

    // Wheel body - orange tint for mod wheel
    const wheelGrad = ctx.createLinearGradient(trackX + 2, wheelY, trackX + trackW - 2, wheelY);
    wheelGrad.addColorStop(0, '#5a4a3a');
    wheelGrad.addColorStop(0.3, '#6a5a4a');
    wheelGrad.addColorStop(0.5, '#7a6a5a');
    wheelGrad.addColorStop(0.7, '#6a5a4a');
    wheelGrad.addColorStop(1, '#5a4a3a');

    ctx.fillStyle = wheelGrad;
    ctx.beginPath();
    ctx.roundRect(trackX + 3, wheelY, trackW - 6, wheelH, 3);
    ctx.fill();

    ctx.shadowBlur = 0;
    ctx.shadowOffsetY = 0;

    // Wheel grooves (texture)
    ctx.strokeStyle = 'rgba(0,0,0,0.3)';
    ctx.lineWidth = 1;
    for (let i = 0; i < 5; i++) {
        const gy = wheelY + 4 + i * 4;
        ctx.beginPath();
        ctx.moveTo(trackX + 6, gy);
        ctx.lineTo(trackX + trackW - 6, gy);
        ctx.stroke();
    }

    // Wheel highlight
    ctx.strokeStyle = 'rgba(255,255,255,0.2)';
    ctx.beginPath();
    ctx.moveTo(trackX + 5, wheelY + 2);
    ctx.lineTo(trackX + trackW - 5, wheelY + 2);
    ctx.stroke();

    // Store hit area for interaction
    modWheelArea = {
        x: trackX,
        y: trackY,
        w: trackW,
        h: trackH,
        bottomY: bottomY,
        wheelTravel: wheelTravel
    };

    // Value display
    ctx.font = '8px monospace';
    ctx.textAlign = 'center';
    ctx.fillStyle = modWheel > 0 ? colors.buttonRedLight : colors.textDark;
    ctx.fillText((modWheel * 100).toFixed(0), x + width / 2, y + height - 4);
}

function renderKeyboard(bounds) {
    const { x, y, width, height } = bounds;

    // Keyboard background
    ctx.fillStyle = colors.panelDark;
    ctx.fillRect(x, y, width, height);

    const totalWhiteKeys = NUM_OCTAVES * WHITE_KEYS_PER_OCTAVE;
    const keyboardPadding = 10;
    const keyboardWidth = width - keyboardPadding * 2;
    const whiteKeyWidth = keyboardWidth / totalWhiteKeys;
    const whiteKeyHeight = height - 10;
    const blackKeyWidth = whiteKeyWidth * 0.55;
    const blackKeyHeight = whiteKeyHeight * 0.6;

    const keyboardX = x + keyboardPadding;
    const keyboardY = y + 5;

    const blackKeyPattern = [1, 1, 0, 1, 1, 1, 0];

    // White keys
    let whiteKeyIndex = 0;
    for (let octave = 0; octave < NUM_OCTAVES; octave++) {
        for (let i = 0; i < WHITE_KEYS_PER_OCTAVE; i++) {
            const kx = keyboardX + whiteKeyIndex * whiteKeyWidth;
            const noteIndex = octave * KEYS_PER_OCTAVE + [0, 2, 4, 5, 7, 9, 11][i];
            const isPressed = pressedKeys.has(noteIndex);

            // Key gradient
            const grad = ctx.createLinearGradient(kx, keyboardY, kx, keyboardY + whiteKeyHeight);
            if (isPressed) {
                grad.addColorStop(0, colors.keyWhitePressed);
                grad.addColorStop(1, colors.buttonBlueDark);
            } else {
                grad.addColorStop(0, colors.keyWhite);
                grad.addColorStop(0.85, '#e0e0d8');
                grad.addColorStop(1, '#c0c0b8');
            }

            ctx.fillStyle = grad;
            ctx.fillRect(kx, keyboardY, whiteKeyWidth - 1, whiteKeyHeight);

            // Key border
            ctx.strokeStyle = '#404040';
            ctx.lineWidth = 1;
            ctx.strokeRect(kx, keyboardY, whiteKeyWidth - 1, whiteKeyHeight);

            keyHitAreas.push({ x: kx, y: keyboardY, w: whiteKeyWidth - 1, h: whiteKeyHeight, noteIndex, isBlack: false });
            whiteKeyIndex++;
        }
    }

    // Black keys
    whiteKeyIndex = 0;
    for (let octave = 0; octave < NUM_OCTAVES; octave++) {
        for (let i = 0; i < WHITE_KEYS_PER_OCTAVE; i++) {
            if (blackKeyPattern[i]) {
                const kx = keyboardX + whiteKeyIndex * whiteKeyWidth + whiteKeyWidth - blackKeyWidth / 2;
                const noteIndex = octave * KEYS_PER_OCTAVE + [1, 3, -1, 6, 8, 10, -1][i];
                const isPressed = pressedKeys.has(noteIndex);

                const grad = ctx.createLinearGradient(kx, keyboardY, kx, keyboardY + blackKeyHeight);
                if (isPressed) {
                    grad.addColorStop(0, colors.keyBlackPressed);
                    grad.addColorStop(1, colors.buttonBlueDark);
                } else {
                    grad.addColorStop(0, '#3a3a3a');
                    grad.addColorStop(0.7, colors.keyBlack);
                    grad.addColorStop(1, '#0a0a0a');
                }

                ctx.shadowColor = 'rgba(0,0,0,0.6)';
                ctx.shadowBlur = 4;
                ctx.shadowOffsetY = 2;
                ctx.fillStyle = grad;
                ctx.fillRect(kx, keyboardY, blackKeyWidth, blackKeyHeight);
                ctx.shadowBlur = 0;
                ctx.shadowOffsetY = 0;

                keyHitAreas.unshift({ x: kx, y: keyboardY, w: blackKeyWidth, h: blackKeyHeight, noteIndex, isBlack: true });
            }
            whiteKeyIndex++;
        }
    }
}

// ============================================================================
// MAIN DRAW
// ============================================================================

function draw(timestamp) {
    const width = ctx.canvas.width;
    const height = ctx.canvas.height;

    buttonHitAreas.length = 0;
    keyHitAreas.length = 0;
    envHitAreas.length = 0;

    layoutRoot.computeLayout(width, height);

    // Clear
    ctx.fillStyle = colors.sectionBg;
    ctx.fillRect(0, 0, width, height);

    // Render sections
    renderTopPanel(layoutRoot.findById('topPanel').layout);
    renderControls(layoutRoot.findById('controls').layout);

    // Bottom strip
    const stripBounds = layoutRoot.findById('bottomStrip').layout;
    const stripGrad = ctx.createLinearGradient(0, stripBounds.y, 0, stripBounds.y + stripBounds.height);
    stripGrad.addColorStop(0, colors.panelDark);
    stripGrad.addColorStop(0.5, colors.panelBg);
    stripGrad.addColorStop(1, colors.panelLight);
    ctx.fillStyle = stripGrad;
    ctx.fillRect(stripBounds.x, stripBounds.y, stripBounds.width, stripBounds.height);

    renderPitchBend(layoutRoot.findById('pitchBend').layout);
    renderModWheel(layoutRoot.findById('modWheel').layout);
    renderKeyboard(layoutRoot.findById('keyboard').layout);

    requestAnimationFrame(draw);
}

// ============================================================================
// INTERACTION
// ============================================================================

function hitTestButton(x, y) {
    for (const b of buttonHitAreas) {
        if (x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h) return b;
    }
    return null;
}

function hitTestKey(x, y) {
    for (const k of keyHitAreas) {
        if (x >= k.x && x <= k.x + k.w && y >= k.y && y <= k.y + k.h) return k;
    }
    return null;
}

function hitTestEnvelope(x, y) {
    for (const e of envHitAreas) {
        if (x >= e.x && x <= e.x + e.w && y >= e.y && y <= e.y + e.h) return e;
    }
    return null;
}

function adjustParam(delta) {
    if (selectedParam === 'waveform') {
        params.waveform = Math.max(1, Math.min(8, params.waveform + delta));
    } else if (selectedParam === 'octave') {
        params.octave = Math.max(0, Math.min(4, params.octave + delta));
    } else if (params[selectedParam] !== undefined) {
        params[selectedParam] = Math.max(0, Math.min(99, params[selectedParam] + delta * 5));
    }
}

canvas.addEventListener('mousedown', (e) => {
    mouseX = e.clientX;
    mouseY = e.clientY;

    // Check pitch bend first
    if (pitchBendArea &&
        mouseX >= pitchBendArea.x && mouseX <= pitchBendArea.x + pitchBendArea.w &&
        mouseY >= pitchBendArea.y && mouseY <= pitchBendArea.y + pitchBendArea.h) {
        isDragging = true;
        isPitchBendDragging = true;
        dragTarget = { type: 'pitchBend' };
        // Calculate pitch bend from mouse position
        const relY = pitchBendArea.centerY - mouseY;
        pitchBend = Math.max(-1, Math.min(1, relY / (pitchBendArea.wheelTravel / 2)));
        console.log('Pitch Bend:', (pitchBend * 100).toFixed(0) + '%');
        return;
    }

    // Check mod wheel
    if (modWheelArea &&
        mouseX >= modWheelArea.x && mouseX <= modWheelArea.x + modWheelArea.w &&
        mouseY >= modWheelArea.y && mouseY <= modWheelArea.y + modWheelArea.h) {
        isDragging = true;
        isModWheelDragging = true;
        dragTarget = { type: 'modWheel' };
        // Calculate mod wheel from mouse position (0 at bottom, 1 at top)
        const relY = modWheelArea.bottomY - mouseY;
        modWheel = Math.max(0, Math.min(1, relY / modWheelArea.wheelTravel));
        console.log('Mod Wheel:', (modWheel * 100).toFixed(0) + '%');
        return;
    }

    // Check envelope handles
    const envHandle = hitTestEnvelope(mouseX, mouseY);
    if (envHandle) {
        isDragging = true;
        dragTarget = { type: 'envelope', index: envHandle.index, envY: envHandle.envY, envH: envHandle.envH };
        // Update level from mouse position
        const relY = envHandle.envY + envHandle.envH - mouseY;
        const newLevel = Math.max(0, Math.min(99, Math.round((relY / envHandle.envH) * 99)));
        params.envLevels[envHandle.index] = newLevel;
        console.log('Envelope', envHandle.index + 1 + ':', newLevel);
        return;
    }

    const key = hitTestKey(mouseX, mouseY);
    if (key) {
        isDragging = true;
        dragTarget = { type: 'keyboard' };
        pressedKeys.add(key.noteIndex);
        console.log('Note ON:', NOTE_NAMES[key.noteIndex % 12] + Math.floor(key.noteIndex / 12 + 3));
        return;
    }

    const button = hitTestButton(mouseX, mouseY);
    if (button) {
        if (button.action === 'preset') {
            currentPreset = button.index;
        } else if (button.action === 'bankPrev') {
            currentBank = (currentBank - 1 + TOTAL_BANKS) % TOTAL_BANKS;
        } else if (button.action === 'bankNext') {
            currentBank = (currentBank + 1) % TOTAL_BANKS;
        } else if (button.action === 'selectParam') {
            selectedParam = button.param;
        } else if (button.action === 'increment') {
            adjustParam(1);
        } else if (button.action === 'decrement') {
            adjustParam(-1);
        }
    }
});

canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX;
    mouseY = e.clientY;

    if (isDragging && dragTarget) {
        if (dragTarget.type === 'pitchBend' && pitchBendArea) {
            // Update pitch bend from mouse position
            const relY = pitchBendArea.centerY - mouseY;
            pitchBend = Math.max(-1, Math.min(1, relY / (pitchBendArea.wheelTravel / 2)));
        } else if (dragTarget.type === 'modWheel' && modWheelArea) {
            // Update mod wheel from mouse position
            const relY = modWheelArea.bottomY - mouseY;
            modWheel = Math.max(0, Math.min(1, relY / modWheelArea.wheelTravel));
        } else if (dragTarget.type === 'envelope') {
            // Update envelope level from mouse position
            const relY = dragTarget.envY + dragTarget.envH - mouseY;
            const newLevel = Math.max(0, Math.min(99, Math.round((relY / dragTarget.envH) * 99)));
            params.envLevels[dragTarget.index] = newLevel;
        } else if (dragTarget.type === 'keyboard') {
            const key = hitTestKey(mouseX, mouseY);
            if (key && !pressedKeys.has(key.noteIndex)) {
                pressedKeys.clear();
                pressedKeys.add(key.noteIndex);
                console.log('Note ON:', NOTE_NAMES[key.noteIndex % 12] + Math.floor(key.noteIndex / 12 + 3));
            }
        }
    }
});

canvas.addEventListener('mouseup', (e) => {
    if (dragTarget) {
        if (dragTarget.type === 'pitchBend') {
            // Spring back to center
            pitchBend = 0;
            isPitchBendDragging = false;
            console.log('Pitch Bend: 0% (center)');
        } else if (dragTarget.type === 'modWheel') {
            // Mod wheel stays where it is
            isModWheelDragging = false;
            console.log('Mod Wheel set:', (modWheel * 100).toFixed(0) + '%');
        } else if (dragTarget.type === 'envelope') {
            // Log final envelope value
            console.log('Envelope', dragTarget.index + 1, 'set:', params.envLevels[dragTarget.index]);
        } else if (dragTarget.type === 'keyboard') {
            for (const noteIndex of pressedKeys) {
                console.log('Note OFF:', NOTE_NAMES[noteIndex % 12] + Math.floor(noteIndex / 12 + 3));
            }
            pressedKeys.clear();
        }
    }
    isDragging = false;
    dragTarget = null;
});

// ============================================================================
// START
// ============================================================================

console.log('PD-84 Phase Distortion Synthesizer');
console.log('CZ-101 style interface - click buttons to select, use ▲▼ to adjust');
requestAnimationFrame(draw);
