// Retro Arcade - CRT Post-Processing Wrapper
// Adds authentic CRT monitor effects to any game
//
// Usage: Run this script, then load your game script with Ctrl+O
// Or modify this file to include your game code at the bottom
//
// Press F1 to toggle effects on/off
// Press F2 to cycle through presets

// CRT presets for different arcade cabinet styles
var presets = {
    'Classic Arcade': {
        crt: { scanlineIntensity: 0.35, curvature: 0.03, chromaticAberration: 0.004, vignetteIntensity: 0.3, flickerIntensity: 0.02, noiseIntensity: 0.06 },
        bloom: { threshold: 0.7, intensity: 0.8, blurPasses: 3 }
    },
    'Bar Top Cabinet': {
        crt: { scanlineIntensity: 0.25, curvature: 0.02, chromaticAberration: 0.002, vignetteIntensity: 0.2, flickerIntensity: 0.01, noiseIntensity: 0.03 },
        bloom: { threshold: 0.8, intensity: 0.5, blurPasses: 2 }
    },
    'Worn CRT': {
        crt: { scanlineIntensity: 0.45, curvature: 0.04, chromaticAberration: 0.008, vignetteIntensity: 0.4, flickerIntensity: 0.04, noiseIntensity: 0.12 },
        bloom: { threshold: 0.5, intensity: 1.2, blurPasses: 4 },
        filmgrain: { intensity: 0.08, speed: 20, colored: 0 }
    },
    'VHS Look': {
        crt: { scanlineIntensity: 0.2, curvature: 0.01, chromaticAberration: 0.012, vignetteIntensity: 0.15, flickerIntensity: 0.03, noiseIntensity: 0.08 },
        filmgrain: { intensity: 0.15, speed: 25, colored: 1 },
        colorgrade: { saturation: 0.9, contrast: 1.15, brightness: -0.05, gamma: 1.1, temperature: 0.1 }
    },
    'Neon Glow': {
        bloom: { threshold: 0.4, intensity: 2.0, blurPasses: 5 },
        chromatic: { amount: 0.005, angle: 0 },
        vignette: { intensity: 0.4, radius: 0.6, softness: 0.4 }
    },
    'Clean': {}
};

var presetNames = ['Classic Arcade', 'Bar Top Cabinet', 'Worn CRT', 'VHS Look', 'Neon Glow', 'Clean'];
var currentPreset = 0;
var effectsEnabled = true;

// Apply a preset
function applyPreset(name) {
    // Remove all effects first
    var effectNames = ['crt', 'bloom', 'filmgrain', 'colorgrade', 'chromatic', 'vignette', 'pixelate'];
    for (var i = 0; i < effectNames.length; i++) {
        try { postprocess.removeEffect(effectNames[i]); } catch (e) {}
    }

    // Apply new preset
    var preset = presets[name];
    for (var effectName in preset) {
        if (preset.hasOwnProperty(effectName)) {
            postprocess.addEffect(effectName, preset[effectName]);
        }
    }

    console.log('Preset: ' + name);
}

// Initialize with first preset
applyPreset(presetNames[currentPreset]);

// Keyboard controls
canvas.addEventListener('keydown', function(e) {
    if (e.key === 'F1') {
        effectsEnabled = !effectsEnabled;
        postprocess.enabled = effectsEnabled;
        console.log('Effects: ' + (effectsEnabled ? 'ON' : 'OFF'));
    }
    else if (e.key === 'F2') {
        currentPreset = (currentPreset + 1) % presetNames.length;
        applyPreset(presetNames[currentPreset]);
    }
});

// Draw a test pattern if no game is loaded
var showTestPattern = true;
var t = 0;

function drawTestPattern(timestamp) {
    if (!showTestPattern) return;

    t = timestamp / 1000;
    var w = canvas.width;
    var h = canvas.height;

    // Black background
    ctx.fillStyle = '#000';
    ctx.fillRect(0, 0, w, h);

    // Color bars (classic TV test pattern)
    var colors = ['#fff', '#ff0', '#0ff', '#0f0', '#f0f', '#f00', '#00f', '#000'];
    var barWidth = w / colors.length;
    for (var i = 0; i < colors.length; i++) {
        ctx.fillStyle = colors[i];
        ctx.fillRect(i * barWidth, 50, barWidth, h - 200);
    }

    // Animated elements
    ctx.fillStyle = '#fff';
    ctx.font = '32px monospace';
    ctx.textAlign = 'center';
    ctx.fillText('RETRO ARCADE', w/2, 35);

    ctx.font = '16px monospace';
    ctx.fillStyle = '#0ff';
    ctx.fillText('Preset: ' + presetNames[currentPreset], w/2, h - 120);
    ctx.fillStyle = '#ff0';
    ctx.fillText('F1: Toggle Effects | F2: Next Preset', w/2, h - 95);
    ctx.fillStyle = '#888';
    ctx.fillText('Load a game with Ctrl+O', w/2, h - 70);

    // Moving scanline reference
    var scanY = (t * 50) % h;
    ctx.fillStyle = 'rgba(255, 255, 255, 0.1)';
    ctx.fillRect(0, scanY, w, 2);

    // Bright spots for bloom testing
    for (var i = 0; i < 5; i++) {
        var x = w * (0.15 + i * 0.175);
        var y = h - 45;
        var pulse = 0.7 + 0.3 * Math.sin(t * 3 + i);
        ctx.fillStyle = 'rgba(255, 255, 255, ' + pulse + ')';
        ctx.beginPath();
        ctx.arc(x, y, 8, 0, Math.PI * 2);
        ctx.fill();
    }

    ctx.textAlign = 'left';
    requestAnimationFrame(drawTestPattern);
}

requestAnimationFrame(drawTestPattern);

// Export function to disable test pattern when loading a game
globalThis.disableTestPattern = function() { showTestPattern = false; };

console.log('Retro Arcade loaded!');
console.log('F1: Toggle effects | F2: Cycle presets');
console.log('Current preset: ' + presetNames[currentPreset]);
