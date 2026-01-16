// Post-Processing Effects Demo
// Interactive showcase of all available post-processing effects
// Use number keys 1-7 to toggle effects, arrow keys to adjust parameters

// Effect state
var effects = {
    vignette: { enabled: false, params: { intensity: 0.5, radius: 0.5, softness: 0.5 } },
    pixelate: { enabled: false, params: { pixelSize: 8 } },
    chromatic: { enabled: false, params: { amount: 0.01, angle: 0 } },
    colorgrade: { enabled: false, params: { saturation: 1.2, contrast: 1.1, brightness: 0, gamma: 1, temperature: 0 } },
    crt: { enabled: false, params: { scanlineIntensity: 0.3, curvature: 0.02, chromaticAberration: 0.003, vignetteIntensity: 0.2, flickerIntensity: 0.02, noiseIntensity: 0.05 } },
    filmgrain: { enabled: false, params: { intensity: 0.1, speed: 15, colored: 0 } },
    bloom: { enabled: false, params: { threshold: 0.6, intensity: 1.5, blurPasses: 4 } }
};

var effectOrder = ['vignette', 'pixelate', 'chromatic', 'colorgrade', 'crt', 'filmgrain', 'bloom'];
var selectedEffect = 0;
var selectedParam = 0;

// Helper to get object keys
function getKeys(obj) {
    var keys = [];
    for (var k in obj) {
        if (obj.hasOwnProperty(k)) keys.push(k);
    }
    return keys;
}

// Initialize effects
function initEffects() {
    for (var i = 0; i < effectOrder.length; i++) {
        var name = effectOrder[i];
        var effect = effects[name];
        if (effect.enabled) {
            postprocess.addEffect(name, effect.params);
        }
    }
}

function toggleEffect(index) {
    var name = effectOrder[index];
    var effect = effects[name];
    effect.enabled = !effect.enabled;

    if (effect.enabled) {
        postprocess.addEffect(name, effect.params);
    } else {
        postprocess.removeEffect(name);
    }
}

function adjustParam(delta) {
    var name = effectOrder[selectedEffect];
    var effect = effects[name];
    var paramNames = getKeys(effect.params);
    if (paramNames.length === 0) return;

    var paramName = paramNames[selectedParam % paramNames.length];
    var value = effect.params[paramName];

    // Adjust based on parameter type
    if (paramName === 'blurPasses') {
        value = Math.max(1, Math.min(8, value + delta));
    } else if (paramName === 'colored') {
        value = delta > 0 ? 1 : 0;
    } else if (paramName === 'pixelSize') {
        value = Math.max(1, Math.min(32, value + delta * 2));
    } else if (paramName === 'angle') {
        value += delta * 0.5;
    } else {
        value = Math.max(0, value + delta * 0.1);
    }

    effect.params[paramName] = value;

    if (effect.enabled) {
        postprocess.setEffectParam(name, paramName, value);
    }
}

// Input handling
canvas.addEventListener('keydown', function(e) {
    // Number keys 1-7 toggle effects
    if (e.key >= '1' && e.key <= '7') {
        var index = parseInt(e.key) - 1;
        toggleEffect(index);
        selectedEffect = index;
        selectedParam = 0;
    }
    // Arrow keys adjust parameters
    else if (e.key === 'ArrowLeft') {
        adjustParam(-1);
    }
    else if (e.key === 'ArrowRight') {
        adjustParam(1);
    }
    else if (e.key === 'ArrowUp') {
        selectedParam = Math.max(0, selectedParam - 1);
    }
    else if (e.key === 'ArrowDown') {
        var effect = effects[effectOrder[selectedEffect]];
        var paramKeys = getKeys(effect.params);
        selectedParam = Math.min(paramKeys.length - 1, selectedParam + 1);
    }
    // Space toggles entire post-processing
    else if (e.key === ' ') {
        postprocess.enabled = !postprocess.enabled;
    }
    // Tab cycles through effects
    else if (e.key === 'Tab') {
        selectedEffect = (selectedEffect + 1) % effectOrder.length;
        selectedParam = 0;
    }
});

// Animation variables
var time = 0;
var particles = [];
for (var i = 0; i < 50; i++) {
    particles.push({
        x: Math.random() * 800,
        y: Math.random() * 600,
        vx: (Math.random() - 0.5) * 2,
        vy: (Math.random() - 0.5) * 2,
        size: 5 + Math.random() * 20,
        hue: Math.random() * 360
    });
}

function hslToRgb(h, s, l) {
    h = h / 360;
    var r, g, b;
    if (s === 0) {
        r = g = b = l;
    } else {
        function hue2rgb(p, q, t) {
            if (t < 0) t += 1;
            if (t > 1) t -= 1;
            if (t < 1/6) return p + (q - p) * 6 * t;
            if (t < 1/2) return q;
            if (t < 2/3) return p + (q - p) * (2/3 - t) * 6;
            return p;
        }
        var q = l < 0.5 ? l * (1 + s) : l + s - l * s;
        var p = 2 * l - q;
        r = hue2rgb(p, q, h + 1/3);
        g = hue2rgb(p, q, h);
        b = hue2rgb(p, q, h - 1/3);
    }
    return [Math.round(r * 255), Math.round(g * 255), Math.round(b * 255)];
}

function draw(t) {
    time = t / 1000;
    var w = canvas.width;
    var h = canvas.height;

    // Dark gradient background
    var gradient = ctx.createLinearGradient(0, 0, 0, h);
    gradient.addColorStop(0, '#0a0a1a');
    gradient.addColorStop(1, '#1a1a3a');
    ctx.fillStyle = gradient;
    ctx.fillRect(0, 0, w, h);

    // Animated grid (good for CRT/scanline testing)
    ctx.strokeStyle = 'rgba(100, 100, 150, 0.2)';
    ctx.lineWidth = 1;
    for (var x = 0; x < w; x += 50) {
        ctx.beginPath();
        ctx.moveTo(x, 0);
        ctx.lineTo(x, h);
        ctx.stroke();
    }
    for (var y = 0; y < h; y += 50) {
        ctx.beginPath();
        ctx.moveTo(0, y);
        ctx.lineTo(w, y);
        ctx.stroke();
    }

    // Animated particles (good for bloom testing)
    for (var i = 0; i < particles.length; i++) {
        var p = particles[i];
        p.x += p.vx;
        p.y += p.vy;
        if (p.x < 0 || p.x > w) p.vx *= -1;
        if (p.y < 0 || p.y > h) p.vy *= -1;

        var brightness = 0.5 + 0.5 * Math.sin(time * 2 + p.hue);
        var rgb = hslToRgb(p.hue, 1.0, 0.5 + brightness * 0.3);
        var alpha = 0.5 + brightness * 0.5;
        ctx.fillStyle = 'rgba(' + rgb[0] + ',' + rgb[1] + ',' + rgb[2] + ',' + alpha + ')';
        ctx.beginPath();
        ctx.arc(p.x, p.y, p.size * (0.8 + 0.2 * brightness), 0, Math.PI * 2);
        ctx.fill();
    }

    // Central pulsing bright element (bloom test)
    var pulse = 0.5 + 0.5 * Math.sin(time * 3);
    ctx.fillStyle = 'rgba(255, 255, 255, ' + (0.8 + pulse * 0.2) + ')';
    ctx.beginPath();
    ctx.arc(w/2, h/2, 30 + pulse * 10, 0, Math.PI * 2);
    ctx.fill();

    // Orbiting bright dots
    for (var i = 0; i < 6; i++) {
        var angle = time * 0.8 + i * Math.PI / 3;
        var radius = 80 + 20 * Math.sin(time * 2);
        var px = w/2 + Math.cos(angle) * radius;
        var py = h/2 + Math.sin(angle) * radius;

        var rgb = hslToRgb(i * 60, 1.0, 0.7);
        ctx.fillStyle = 'rgb(' + rgb[0] + ',' + rgb[1] + ',' + rgb[2] + ')';
        ctx.beginPath();
        ctx.arc(px, py, 12, 0, Math.PI * 2);
        ctx.fill();
    }

    // Draw UI
    drawUI(w, h);

    requestAnimationFrame(draw);
}

function drawUI(w, h) {
    // Semi-transparent panel
    ctx.fillStyle = 'rgba(0, 0, 0, 0.7)';
    ctx.fillRect(10, 10, 300, 400);
    ctx.strokeStyle = '#444';
    ctx.lineWidth = 1;
    ctx.strokeRect(10, 10, 300, 400);

    ctx.font = '16px monospace';
    ctx.fillStyle = '#fff';
    ctx.fillText('Post-Processing Demo', 20, 35);

    ctx.font = '12px monospace';
    ctx.fillStyle = '#888';
    ctx.fillText('1-7: Toggle effects | Arrows: Adjust', 20, 55);
    ctx.fillText('Tab: Next effect | Space: Toggle all', 20, 70);

    var y = 95;
    for (var i = 0; i < effectOrder.length; i++) {
        var name = effectOrder[i];
        var effect = effects[name];
        var isSelected = i === selectedEffect;

        // Effect name
        ctx.fillStyle = effect.enabled ? '#0f0' : '#666';
        var marker = isSelected ? '>' : ' ';
        ctx.fillText(marker + ' ' + (i + 1) + '. ' + name + (effect.enabled ? ' [ON]' : ''), 20, y);
        y += 18;

        // Parameters (only show for selected effect)
        if (isSelected) {
            var paramNames = getKeys(effect.params);
            for (var j = 0; j < paramNames.length; j++) {
                var pname = paramNames[j];
                var value = effect.params[pname];
                var isParamSelected = j === selectedParam;

                ctx.fillStyle = isParamSelected ? '#ff0' : '#888';
                var pmarker = isParamSelected ? '>' : ' ';
                var valueStr = typeof value === 'number' ? value.toFixed(2) : value;
                ctx.fillText('   ' + pmarker + ' ' + pname + ': ' + valueStr, 20, y);
                y += 16;
            }
            y += 5;
        }
    }

    // Post-process status
    y = 380;
    ctx.fillStyle = postprocess.enabled ? '#0f0' : '#f00';
    ctx.fillText('Post-processing: ' + (postprocess.enabled ? 'ENABLED' : 'DISABLED'), 20, y);
}

// Start
initEffects();
requestAnimationFrame(draw);
