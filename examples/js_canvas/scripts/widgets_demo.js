// MGFX Widget System Demo
// Demonstrates knobs, sliders, buttons, and switches with styling and callbacks

const WIDTH = ctx.canvas.width;
const HEIGHT = ctx.canvas.height;

// Store widget references and values
const widgets = {
    gainKnob: null,
    panKnob: null,
    filterSlider: null,
    mixSlider: null,
    bypassSwitch: null,
    resetButton: null
};

const values = {
    gain: 0.75,
    pan: 0.5,
    filter: 0.6,
    mix: 1.0,
    bypass: false
};

// Color palette (ARGB format)
const colors = {
    green: 0xFF2ECC71,
    blue: 0xFF3498DB,
    red: 0xFFE74C3C,
    purple: 0xFF9B59B6,
    teal: 0xFF1ABC9C,
    orange: 0xFFF39C12,
    dark: 0xFF2C3E50,
    darkBg: 0xFF1A1A2E
};

function createWidgets() {
    const root = mgfx.root;

    // Create knobs
    widgets.gainKnob = root.createKnob({
        x: 80, y: 100,
        width: 70, height: 70
    });
    widgets.gainKnob.name = 'gain-knob';
    widgets.gainKnob.tag = 1;
    widgets.gainKnob.value = values.gain;
    widgets.gainKnob.style = {
        fgColor: colors.green,
        bgColor: colors.dark,
        roundness: 1.0
    };
    widgets.gainKnob.onValueChange = (value, widget) => {
        values.gain = value;
        console.log(`Gain: ${(value * 100).toFixed(0)}%`);
    };

    widgets.panKnob = root.createKnob({
        x: 180, y: 100,
        width: 70, height: 70
    });
    widgets.panKnob.name = 'pan-knob';
    widgets.panKnob.tag = 2;
    widgets.panKnob.value = values.pan;
    widgets.panKnob.style = {
        fgColor: colors.blue,
        bgColor: colors.dark,
        roundness: 1.0
    };
    widgets.panKnob.onValueChange = (value, widget) => {
        values.pan = value;
        const panDisplay = ((value - 0.5) * 200).toFixed(0);
        console.log(`Pan: ${Number(panDisplay) > 0 ? '+' : ''}${panDisplay}`);
    };

    // Create sliders
    widgets.filterSlider = root.createSlider({
        x: 320, y: 80,
        width: 24, height: 120
    });
    widgets.filterSlider.name = 'filter-slider';
    widgets.filterSlider.tag = 3;
    widgets.filterSlider.value = values.filter;
    widgets.filterSlider.style = {
        fgColor: colors.red,
        bgColor: colors.dark,
        roundness: 0.5
    };
    widgets.filterSlider.onValueChange = (value, widget) => {
        values.filter = value;
        console.log(`Filter: ${(value * 100).toFixed(0)}%`);
    };

    widgets.mixSlider = root.createSlider({
        x: 380, y: 80,
        width: 24, height: 120
    });
    widgets.mixSlider.name = 'mix-slider';
    widgets.mixSlider.tag = 4;
    widgets.mixSlider.value = values.mix;
    widgets.mixSlider.style = {
        fgColor: colors.purple,
        bgColor: colors.dark,
        roundness: 0.5
    };
    widgets.mixSlider.onValueChange = (value, widget) => {
        values.mix = value;
        console.log(`Mix: ${(value * 100).toFixed(0)}%`);
    };

    // Create switch
    widgets.bypassSwitch = root.createSwitch({
        x: 480, y: 120,
        width: 60, height: 30,
        numStates: 2
    });
    widgets.bypassSwitch.name = 'bypass-switch';
    widgets.bypassSwitch.tag = 5;
    widgets.bypassSwitch.value = values.bypass ? 1 : 0;
    widgets.bypassSwitch.style = {
        fgColor: colors.teal,
        bgColor: colors.dark,
        roundness: 0.3
    };
    widgets.bypassSwitch.onValueChange = (value, widget) => {
        values.bypass = value > 0.5;
        console.log(`Bypass: ${values.bypass ? 'ON' : 'OFF'}`);
    };

    // Create button
    widgets.resetButton = root.createButton({
        x: 580, y: 120,
        width: 80, height: 30,
        label: 'Reset'
    });
    widgets.resetButton.name = 'reset-button';
    widgets.resetButton.tag = 6;
    widgets.resetButton.style = {
        fgColor: colors.orange,
        bgColor: colors.dark,
        roundness: 0.2
    };
    widgets.resetButton.onValueChange = (value, widget) => {
        // Reset all values
        values.gain = 0.75;
        values.pan = 0.5;
        values.filter = 0.6;
        values.mix = 1.0;
        values.bypass = false;

        widgets.gainKnob.value = values.gain;
        widgets.panKnob.value = values.pan;
        widgets.filterSlider.value = values.filter;
        widgets.mixSlider.value = values.mix;
        widgets.bypassSwitch.value = values.bypass ? 1 : 0;
        console.log('All parameters reset');
    };
}

function drawBackground() {
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(0, 0, WIDTH, HEIGHT);

    // Title
    ctx.font = 'bold 24px sans-serif';
    ctx.fillStyle = '#4ECDC4';
    ctx.textAlign = 'left';
    ctx.fillText('MGFX Widget Demo', 30, 40);

    // Subtitle
    ctx.font = '14px sans-serif';
    ctx.fillStyle = '#666';
    ctx.fillText('Drag knobs and sliders, click buttons and switches', 30, 60);
}

function drawLabels() {
    ctx.font = '12px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = '#666';

    // Knob labels
    ctx.fillText('GAIN', 115, 190);
    ctx.fillText('PAN', 215, 190);

    // Slider labels
    ctx.fillText('FILTER', 332, 220);
    ctx.fillText('MIX', 392, 220);

    // Switch/Button labels
    ctx.fillText('BYPASS', 510, 170);

    // Value displays
    ctx.font = '11px monospace';
    ctx.fillStyle = '#aaa';
    ctx.fillText(`${(values.gain * 100).toFixed(0)}%`, 115, 205);

    const panDisplay = ((values.pan - 0.5) * 200).toFixed(0);
    ctx.fillText(`${Number(panDisplay) > 0 ? '+' : ''}${panDisplay}`, 215, 205);

    ctx.fillText(`${(values.filter * 100).toFixed(0)}%`, 332, 235);
    ctx.fillText(`${(values.mix * 100).toFixed(0)}%`, 392, 235);
    ctx.fillText(values.bypass ? 'ON' : 'OFF', 510, 185);
}

function draw() {
    drawBackground();
    drawLabels();
}

// Initialize
createWidgets();

// Animation loop
function loop(timestamp) {
    draw();
    requestAnimationFrame(loop);
}

console.log('Widget Demo - Use mouse to interact with controls');
console.log('Press Ctrl+R (Cmd+R on Mac) to reload');
requestAnimationFrame(loop);
