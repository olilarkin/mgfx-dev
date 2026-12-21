// N-Body Orbits — a star, its planets, and an asteroid belt under gravity.
//
// Physics: pairwise Newtonian gravitation integrated with velocity Verlet
// in fixed 1/240 s sub-steps. The star sits at the centre (held fixed by a
// huge mass); planets and asteroids feel only its pull plus soft pairwise
// nudges, so orbits stay stable and pretty. Click to drop a new planet with
// a circular-orbit velocity; everything else runs on its own.
//
// Controls:
//   click   drop a new planet at the cursor (circular orbit velocity)
//   c       clear extra planets
//   r       reset the whole system

console.log('nbody_orbits — Kepler, computed live');

// ---------------------------------------------------------------- palette ---

const PAL = {
    bg: '#05070f',
    star: '#ffd166',
    starGlow: 'rgba(255,180,60,0.25)',
    hud: '#8b96b8',
    planet: ['#4ecdc4', '#ff6b9d', '#c3a6ff', '#7ce8b2', '#ffa94d', '#5ad1ff'],
    trail: 'rgba(120,150,220,0.35)',
};

const G = 90000;                 // gravity constant in px units
const STAR_MASS = 2200;
const H = 1 / 240;               // fixed sub-step
const MAX_PLANETS = 24;

let planets = [];                // {x,y,vx,vy,m,r,color,trail:[]}
let starX = 0, starY = 0;
let time = 0;
let lastTs = null;
let acc = 0;

function makePlanet(x, y, vx, vy, m, color) {
    return { x, y, vx, vy, m, r: 2.5 + Math.sqrt(m) * 1.4, color, trail: [] };
}

function resetSystem() {
    const w = canvas.width, h = canvas.height;
    starX = w * 0.5;
    starY = h * 0.5;
    planets = [];
    const base = Math.min(w, h);
    // planets: circular orbits v = sqrt(G*M/r)
    const radii = [0.16, 0.24, 0.33, 0.44];
    for (let i = 0; i < radii.length; i++) {
        const r = radii[i] * base;
        const a = Math.random() * Math.PI * 2;
        const v = Math.sqrt(G * STAR_MASS / r);
        planets.push(makePlanet(
            starX + Math.cos(a) * r, starY + Math.sin(a) * r,
            -Math.sin(a) * v, Math.cos(a) * v,
            30 + i * 22, PAL.planet[i % PAL.planet.length]));
    }
    // asteroid belt: slightly eccentric orbits between two planets
    for (let i = 0; i < 26; i++) {
        const r = base * (0.285 + Math.random() * 0.03);
        const a = Math.random() * Math.PI * 2;
        const v = Math.sqrt(G * STAR_MASS / r) * (0.92 + Math.random() * 0.16);
        planets.push(makePlanet(
            starX + Math.cos(a) * r, starY + Math.sin(a) * r,
            -Math.sin(a) * v, Math.cos(a) * v,
            0.6, '#8b96b8'));
    }
}

function accel(p) {
    // star pull (dominant)
    let dx = starX - p.x, dy = starY - p.y;
    let d2 = dx * dx + dy * dy + 40;      // softening
    let d = Math.sqrt(d2);
    let ax = G * STAR_MASS * dx / (d2 * d);
    let ay = G * STAR_MASS * dy / (d2 * d);
    // soft pairwise pull between planets (keeps the system honest, cheap: n<=25)
    for (let i = 0; i < planets.length; i++) {
        const q = planets[i];
        if (q === p) continue;
        dx = q.x - p.x; dy = q.y - p.y;
        d2 = dx * dx + dy * dy + 900;
        d = Math.sqrt(d2);
        const f = G * q.m * 0.35 / (d2 * d);
        ax += dx * f;
        ay += dy * f;
    }
    return [ax, ay];
}

function substep(h) {
    const w = canvas.width, hgt = canvas.height;
    starX = w * 0.5;
    starY = hgt * 0.5;
    for (let i = 0; i < planets.length; i++) {
        const p = planets[i];
        const [ax1, ay1] = accel(p);
        // velocity Verlet
        p.vx += ax1 * h * 0.5;
        p.vy += ay1 * h * 0.5;
        p.x += p.vx * h;
        p.y += p.vy * h;
        const [ax2, ay2] = accel(p);
        p.vx += ax2 * h * 0.5;
        p.vy += ay2 * h * 0.5;
        // cull anything flung far off-screen
        if (p.x < -w || p.x > 2 * w || p.y < -hgt || p.y > 2 * hgt) {
            planets.splice(i, 1);
            i--;
        }
    }
}

function stepPhysics(dt) {
    acc += dt;
    let guard = 0;
    while (acc >= H && guard < 40) {
        substep(H);
        acc -= H;
        guard++;
    }
    if (guard >= 40) acc = 0;
    // record trails once per frame
    for (let i = 0; i < planets.length; i++) {
        const p = planets[i];
        p.trail.push(p.x, p.y);
        const max = p.m > 5 ? 240 : 120;
        if (p.trail.length > max * 2) p.trail.splice(0, p.trail.length - max * 2);
    }
}

// ---------------------------------------------------------------- frame ---

function frame(ts) {
    if (lastTs === null) lastTs = ts;
    let dt = (ts - lastTs) / 1000;
    lastTs = ts;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    const w = canvas.width, h = canvas.height;
    if (planets.length === 0) resetSystem();
    stepPhysics(dt);

    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // static starfield (deterministic, computed from index)
    ctx.fillStyle = 'rgba(200,215,255,0.5)';
    for (let i = 0; i < 90; i++) {
        const sx = ((i * 733) % 1000) / 1000 * w;
        const sy = ((i * 397) % 1000) / 1000 * h;
        const tw = 0.5 + 0.5 * Math.sin(time * 1.3 + i);
        ctx.globalAlpha = 0.15 + 0.4 * tw;
        ctx.fillRect(sx, sy, 1.6, 1.6);
    }
    ctx.globalAlpha = 1;

    // trails
    ctx.lineWidth = 1;
    for (let i = 0; i < planets.length; i++) {
        const p = planets[i];
        if (p.trail.length < 4) continue;
        ctx.strokeStyle = PAL.trail;
        ctx.beginPath();
        ctx.moveTo(p.trail[0], p.trail[1]);
        for (let k = 2; k < p.trail.length; k += 2) ctx.lineTo(p.trail[k], p.trail[k + 1]);
        ctx.stroke();
    }

    // star with glow
    const pulse = 1 + 0.06 * Math.sin(time * 2.2);
    const glow = ctx.createRadialGradient(starX, starY, 2, starX, starY, 60 * pulse);
    glow.addColorStop(0, PAL.starGlow);
    glow.addColorStop(1, 'rgba(255,180,60,0)');
    ctx.fillStyle = glow;
    ctx.beginPath();
    ctx.arc(starX, starY, 60 * pulse, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = PAL.star;
    ctx.beginPath();
    ctx.arc(starX, starY, 13 * pulse, 0, Math.PI * 2);
    ctx.fill();

    // planets
    for (let i = 0; i < planets.length; i++) {
        const p = planets[i];
        ctx.fillStyle = p.color;
        ctx.beginPath();
        ctx.arc(p.x, p.y, p.r, 0, Math.PI * 2);
        ctx.fill();
    }

    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.hud;
    ctx.globalAlpha = 0.85;
    ctx.fillText(planets.length + ' bodies · click adds a planet · C clear extras · R reset', 14, h - 14);
    ctx.restore();

    requestAnimationFrame(frame);
}

// --------------------------------------------------------------- events ---

canvas.addEventListener('mousedown', (e) => {
    if (planets.length >= MAX_PLANETS) return;
    const w = canvas.width, h = canvas.height;
    starX = w * 0.5;
    starY = h * 0.5;
    const dx = e.clientX - starX, dy = e.clientY - starY;
    const r = Math.sqrt(dx * dx + dy * dy);
    if (r < 30) return;
    const v = Math.sqrt(G * STAR_MASS / r);
    const color = PAL.planet[planets.length % PAL.planet.length];
    planets.push(makePlanet(e.clientX, e.clientY,
        -dy / r * v, dx / r * v,
        25 + Math.random() * 40, color));
});

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === 'c') {
        planets = planets.filter((p) => p.m > 5);
    } else if (k === 'r') {
        resetSystem();
    }
});

// ---------------------------------------------------------------- start ---

resetSystem();
requestAnimationFrame(frame);