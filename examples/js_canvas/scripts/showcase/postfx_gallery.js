// Post-FX Gallery — every MGFX post-processing effect (bloom, crt, vignette,
// pixelate, chromatic, colorgrade, filmgrain) auto-cycled over an animated
// synthwave scene. The HUD lives on the overlay canvas, so it stays crisp
// while the scene underneath runs through the effect chain.
//
// Controls (all optional — the gallery auto-cycles with no input):
//   1-7        jump straight to an effect
//   SPACE      pause / resume the auto-cycle
//   A          toggle auto-cycle
//   LEFT/RIGHT nudge the featured effect's key parameter
//   H          hide / show the HUD

const TAU = Math.PI * 2;
const CYCLE_SECONDS = 3.5;

// The seven effects, in show order. `anim` returns per-frame param overrides
// so each effect visibly breathes instead of sitting static.
const EFFECTS = [
    {
        name: 'bloom',
        params: { threshold: 0.55, intensity: 1.4, blurPasses: 4 },
        blurb: 'HDR glow bleeds around bright pixels',
        anim: (t) => ({ intensity: 1.0 + 0.7 * Math.sin(t * 1.3) }),
        keyParam: 'intensity', keyRange: [0, 3],
    },
    {
        name: 'crt',
        params: {
            scanlineIntensity: 0.35, curvature: 0.04, chromaticAberration: 0.003,
            vignetteIntensity: 0.25, flickerIntensity: 0.02, noiseIntensity: 0.05,
        },
        blurb: 'Curved glass, scanlines, flicker and noise',
        anim: (t) => ({ curvature: 0.02 + 0.04 * (0.5 + 0.5 * Math.sin(t * 0.7)) }),
        keyParam: 'curvature', keyRange: [0, 0.12],
    },
    {
        name: 'vignette',
        params: { intensity: 0.55, radius: 0.5, softness: 0.5 },
        blurb: 'Darkened corners frame the scene',
        anim: (t) => ({ intensity: 0.35 + 0.35 * Math.sin(t * 0.9) }),
        keyParam: 'intensity', keyRange: [0, 1],
    },
    {
        name: 'pixelate',
        params: { pixelSize: 8 },
        blurb: 'Chunky mosaic downsample',
        anim: (t) => ({ pixelSize: 4 + 8 * (0.5 + 0.5 * Math.sin(t * 1.1)) }),
        keyParam: 'pixelSize', keyRange: [1, 24],
    },
    {
        name: 'chromatic',
        params: { amount: 0.008, angle: 0 },
        blurb: 'RGB channels split along an angle',
        anim: (t) => ({ amount: 0.004 + 0.008 * (0.5 + 0.5 * Math.sin(t * 1.7)), angle: t * 0.4 }),
        keyParam: 'amount', keyRange: [0, 0.03],
    },
    {
        name: 'colorgrade',
        params: { saturation: 1.2, contrast: 1.1, brightness: 0, gamma: 1, temperature: 0 },
        blurb: 'Saturation, contrast and temperature',
        anim: (t) => ({
            saturation: 1.0 + 0.6 * Math.sin(t * 0.8),
            temperature: 0.4 * Math.sin(t * 0.5),
        }),
        keyParam: 'saturation', keyRange: [0, 2],
    },
    {
        name: 'filmgrain',
        params: { intensity: 0.12, speed: 15, colored: 0 },
        blurb: 'Animated film grain, monochrome',
        anim: (t) => ({ intensity: 0.08 + 0.1 * (0.5 + 0.5 * Math.sin(t * 1.9)) }),
        keyParam: 'intensity', keyRange: [0, 0.5],
    },
];

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = performance.now() / 1000;
let current = 0;
let cycleClock = 0;
let autoCycle = true;
let paused = false;
let showHud = true;
let paramNudge = 0;   // manual left/right offset on the key parameter
let appliedEffect = -1;

function setEffect(index) {
    if (appliedEffect >= 0 && appliedEffect !== index) {
        postprocess.removeEffect(EFFECTS[appliedEffect].name);
    }
    const fx = EFFECTS[index];
    if (appliedEffect !== index) {
        postprocess.addEffect(fx.name, fx.params);
        appliedEffect = index;
    }
}

// ------------------------------------------------------------------ scene ---

function drawScene(w, h) {
    // Night-sky gradient.
    const sky = ctx.createLinearGradient(0, 0, 0, h);
    sky.addColorStop(0, '#0b0221');
    sky.addColorStop(0.55, '#2b1055');
    sky.addColorStop(1, '#12043a');
    ctx.fillStyle = sky;
    ctx.fillRect(0, 0, w, h);

    // Striped sun sitting on the horizon.
    const horizon = h * 0.56;
    const sunR = Math.min(w, h) * 0.17;
    const sunX = w * 0.5;
    const sunY = horizon - sunR * 0.25 + Math.sin(time * 0.5) * 6;
    const sun = ctx.createLinearGradient(0, sunY - sunR, 0, sunY + sunR);
    sun.addColorStop(0, '#ffd23c');
    sun.addColorStop(0.5, '#ff7a3c');
    sun.addColorStop(1, '#ff2e88');
    ctx.save();
    ctx.beginPath();
    ctx.arc(sunX, sunY, sunR, 0, TAU);
    ctx.clip();
    ctx.fillStyle = sun;
    ctx.fillRect(sunX - sunR, sunY - sunR, sunR * 2, sunR * 2);
    // Slats across the lower half of the sun.
    ctx.fillStyle = '#12043a';
    for (let i = 0; i < 7; i++) {
        const y = sunY + sunR * 0.1 + i * sunR * 0.14 + ((time * 12) % (sunR * 0.14));
        ctx.fillRect(sunX - sunR, y, sunR * 2, sunR * 0.05 + i * 0.8);
    }
    ctx.restore();

    // Perspective grid scrolling toward the viewer.
    ctx.strokeStyle = 'rgba(255, 46, 136, 0.75)';
    ctx.lineWidth = 1.5;
    const vx = w * 0.5;
    for (let i = -14; i <= 14; i++) {
        ctx.beginPath();
        ctx.moveTo(vx + i * w * 0.02, horizon);
        ctx.lineTo(vx + i * w * 0.22, h + 40);
        ctx.stroke();
    }
    ctx.strokeStyle = 'rgba(0, 229, 255, 0.6)';
    for (let i = 0; i < 16; i++) {
        const z = (i + (time * 0.9) % 1) / 16;
        const y = horizon + (h - horizon) * z * z;
        ctx.beginPath();
        ctx.moveTo(0, y);
        ctx.lineTo(w, y);
        ctx.stroke();
    }

    // Drifting glow orbs — bright enough for bloom to bite.
    for (let i = 0; i < 5; i++) {
        const ox = w * (0.15 + 0.18 * i) + Math.sin(time * 0.6 + i * 2.1) * 40;
        const oy = h * 0.22 + Math.cos(time * 0.8 + i * 1.7) * 50;
        const r = 10 + 5 * Math.sin(time * 2 + i);
        const g = ctx.createRadialGradient(ox, oy, 0, ox, oy, r * 3);
        g.addColorStop(0, i % 2 ? 'rgba(0,229,255,0.95)' : 'rgba(255,210,60,0.95)');
        g.addColorStop(1, 'rgba(0,0,0,0)');
        ctx.fillStyle = g;
        ctx.beginPath();
        ctx.arc(ox, oy, r * 3, 0, TAU);
        ctx.fill();
    }

    // Horizon line.
    ctx.fillStyle = 'rgba(255,255,255,0.85)';
    ctx.fillRect(0, horizon - 1, w, 2);
}

// -------------------------------------------------------------------- hud ---

function drawHud(w, h) {
    const fx = EFFECTS[current];
    const o = overlayCtx;
    // NOTE: the overlay canvas is cleared automatically each frame — calling
    // clearRect here would wipe the whole composited frame instead.

    // Top-left plate: current effect.
    o.fillStyle = 'rgba(5, 2, 20, 0.72)';
    o.fillRect(14, 14, 330, 118);
    o.strokeStyle = 'rgba(0, 229, 255, 0.5)';
    o.lineWidth = 1;
    o.strokeRect(14.5, 14.5, 330, 118);

    o.font = 'bold 12px monospace';
    o.fillStyle = '#7de3ff';
    o.fillText('POST-FX GALLERY', 26, 36);
    o.font = 'bold 26px monospace';
    o.fillStyle = '#ffffff';
    o.fillText(fx.name.toUpperCase(), 26, 66);
    o.font = '12px monospace';
    o.fillStyle = '#c9b8ff';
    o.fillText(fx.blurb, 26, 86);

    // Live key-parameter readout.
    const kv = fx.params[fx.keyParam] + paramNudge;
    o.fillStyle = '#ffd23c';
    o.fillText(fx.keyParam + ' = ' + kv.toFixed(3), 26, 106);
    o.fillStyle = '#8888aa';
    o.fillText('effect ' + (current + 1) + ' / ' + EFFECTS.length +
        (autoCycle && !paused ? '  ·  auto' : '  ·  manual'), 26, 122);

    // Cycle progress bar.
    if (autoCycle && !paused) {
        const p = Math.min(1, cycleClock / CYCLE_SECONDS);
        o.fillStyle = 'rgba(255,255,255,0.15)';
        o.fillRect(14, 136, 330, 4);
        o.fillStyle = '#ff2e88';
        o.fillRect(14, 136, 330 * p, 4);
    }

    // Bottom hint line.
    o.font = '12px monospace';
    o.fillStyle = 'rgba(255,255,255,0.75)';
    o.fillText('1-7 effects · SPACE pause · A auto · ←/→ tune · H hud — overlay stays crisp under the FX',
        20, h - 16);
}

setOverlayRender(function () {
    // The overlay canvas is cleared automatically each frame; drawing nothing
    // hides the HUD. (An explicit clearRect would wipe the whole frame.)
    if (showHud) drawHud(canvas.width, canvas.height);
});

// ------------------------------------------------------------------ frame ---

function draw() {
    const now = performance.now() / 1000;
    let dt = now - lastMs;
    lastMs = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    const w = canvas.width;
    const h = canvas.height;

    if (autoCycle && !paused) {
        cycleClock += dt;
        if (cycleClock >= CYCLE_SECONDS) {
            cycleClock = 0;
            current = (current + 1) % EFFECTS.length;
            paramNudge = 0;
            setEffect(current);
        }
    }

    // Animate the featured effect's parameters live.
    const fx = EFFECTS[current];
    setEffect(current);
    const overrides = fx.anim(time);
    for (const key in overrides) {
        postprocess.setEffectParam(fx.name, key, overrides[key]);
    }
    const lo = fx.keyRange[0];
    const hi = fx.keyRange[1];
    const nudged = Math.max(lo, Math.min(hi, fx.params[fx.keyParam] + paramNudge));
    postprocess.setEffectParam(fx.name, fx.keyParam, nudged);

    drawScene(w, h);
    requestAnimationFrame(draw);
}

// ----------------------------------------------------------------- events ---

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k >= '1' && k <= '7') {
        current = k.charCodeAt(0) - '1'.charCodeAt(0);
        cycleClock = 0;
        paramNudge = 0;
        setEffect(current);
    } else if (k === ' ') {
        paused = !paused;
    } else if (k === 'a') {
        autoCycle = !autoCycle;
        cycleClock = 0;
    } else if (k === 'h') {
        showHud = !showHud;
    } else if (k === 'arrowleft') {
        paramNudge -= 0.02;
    } else if (k === 'arrowright') {
        paramNudge += 0.02;
    }
});

// ------------------------------------------------------------------ start ---

console.log('postfx_gallery — Post-Processing Effects Gallery');
setEffect(0);
requestAnimationFrame(draw);