// ORBIT DATA — a data-visualisation of a synthetic satellite network:
// orbital rings seen at an angle, each carrying nodes at different
// speeds and phases. A central "hub" pulses, and glowing links connect
// nodes that come close to each other across orbits — a living graph
// drawn in synthwave neon.
// Controls: none needed; the network animates on its own.

// ---------------------------------------------------------------- palette ---
const PAL = {
    bg: '#0d0221',
    ring: 'rgba(1, 205, 254, 0.22)',
    hub: '#ffd319',
    hubGlow: 'rgba(255, 211, 25, 0.25)',
    node: '#01cdfe',
    nodeAlt: '#ff2a6d',
    link: '#b967ff',
    text: 'rgba(209, 247, 255, 0.6)',
};

// ------------------------------------------------------------------ setup ---
let time = 0;
let last = performance.now() / 1000;

const ORBITS = [
    { r: 0.30, n: 8,  sp: 0.55, tilt: 0.55 },
    { r: 0.52, n: 12, sp: -0.38, tilt: 0.42 },
    { r: 0.74, n: 16, sp: 0.27, tilt: 0.62 },
    { r: 0.96, n: 20, sp: -0.19, tilt: 0.35 },
];

const nodes = [];   // {orbit, phase, sp, r, tilt, x, y, z, alt}
ORBITS.forEach((o, oi) => {
    for (let i = 0; i < o.n; i++) {
        nodes.push({
            oi,
            phase: (i / o.n) * Math.PI * 2,
            r: o.r,
            sp: o.sp,
            tilt: o.tilt,
            alt: (oi % 2) === 1,     // alternate colour per orbit
        });
    }
});

const LINK_DIST = 0.16;   // normalised distance under which two nodes link

// ------------------------------------------------------------------ frame ---
function draw() {
    const w = canvas.width;
    const h = canvas.height;
    const now = performance.now() / 1000;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    const cx = w / 2;
    const cy = h / 2;
    const R = Math.min(w, h) * 0.44;

    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // Orbit rings (ellipses foreshortened by the tilt).
    ctx.lineWidth = 1;
    for (const o of ORBITS) {
        ctx.strokeStyle = PAL.ring;
        ctx.beginPath();
        ctx.ellipse(cx, cy, o.r * R, o.r * R * o.tilt, 0, 0, Math.PI * 2);
        ctx.stroke();
    }

    // Node positions: angle advances with time; y is squashed by tilt.
    for (const nd of nodes) {
        const a = nd.phase + time * nd.sp;
        nd.x = cx + Math.cos(a) * nd.r * R;
        nd.y = cy + Math.sin(a) * nd.r * R * nd.tilt;
        nd.z = Math.sin(a);   // depth proxy for size/alpha
    }

    // Links between nearby nodes (drawn under the nodes).
    ctx.strokeStyle = PAL.link;
    ctx.lineWidth = 1;
    const linkMax = LINK_DIST * R;
    for (let i = 0; i < nodes.length; i++) {
        const a = nodes[i];
        for (let j = i + 1; j < nodes.length; j++) {
            const b = nodes[j];
            const dx = a.x - b.x;
            const dy = a.y - b.y;
            const d2 = dx * dx + dy * dy;
            if (d2 > linkMax * linkMax) continue;
            const d = Math.sqrt(d2);
            ctx.globalAlpha = 0.5 * (1 - d / linkMax);
            ctx.beginPath();
            ctx.moveTo(a.x, a.y);
            ctx.lineTo(b.x, b.y);
            ctx.stroke();
        }
    }
    ctx.globalAlpha = 1;

    // Hub: pulsing core with glow.
    const pulse = 0.5 + 0.5 * Math.sin(time * 2.2);
    const hubR = R * 0.05 * (1 + 0.3 * pulse);
    const hg = ctx.createRadialGradient(cx, cy, 0, cx, cy, hubR * 5);
    hg.addColorStop(0, PAL.hubGlow);
    hg.addColorStop(1, 'rgba(13, 2, 33, 0)');
    ctx.fillStyle = hg;
    ctx.beginPath();
    ctx.arc(cx, cy, hubR * 5, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = PAL.hub;
    ctx.beginPath();
    ctx.arc(cx, cy, hubR, 0, Math.PI * 2);
    ctx.fill();

    // Nodes: size and alpha follow depth (front = big and bright).
    for (const nd of nodes) {
        const depth = 0.5 + 0.5 * nd.z;
        ctx.globalAlpha = 0.35 + 0.65 * depth;
        ctx.fillStyle = nd.alt ? PAL.nodeAlt : PAL.node;
        ctx.beginPath();
        ctx.arc(nd.x, nd.y, 1.6 + 2.2 * depth, 0, Math.PI * 2);
        ctx.fill();
    }
    ctx.globalAlpha = 1;

    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.text;
    ctx.fillText('ORBIT DATA — ' + nodes.length + ' nodes, proximity links', 14, 22);

    requestAnimationFrame(draw);
}

console.log('orbit_data — Orbit Data');
requestAnimationFrame(draw);