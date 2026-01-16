// Elite-style Wireframe Space Simulator
// Inspired by the BBC Micro classic

const FOV = 256; // Field of view for projection

// Monochrome color (classic green phosphor look)
const WIRE_COLOR = '#00ff00';
const DIM_COLOR = '#006600';
const BG_COLOR = '#000000';

// ============== Sound Effects ==============

const sounds = {
    engine: null,
    laser: null,
    explosion: null,
    blip: null,
    hyperspace: null,
    alert: null
};

// Load all sounds
function loadSounds() {
    sounds.engine = Audio.load('sounds/engine.wav');
    sounds.laser = Audio.load('sounds/laser.wav');
    sounds.explosion = Audio.load('sounds/explosion.wav');
    sounds.blip = Audio.load('sounds/blip.wav');
    sounds.hyperspace = Audio.load('sounds/hyperspace.wav');
    sounds.alert = Audio.load('sounds/alert.wav');

    if (sounds.laser.isValid) {
        console.log("Sound effects loaded successfully");
    } else {
        console.log("Sound effects failed to load - check MGFX_ENABLE_SFX");
    }
}

// Sound cooldowns to prevent spam
const soundCooldowns = {
    engine: 0,
    blip: 0
};

function playSound(name, volume = 1.0) {
    if (sounds[name] && sounds[name].isValid) {
        sounds[name].play(volume);
    }
}

// ============== 3D Math ==============

function vec3(x, y, z) {
    return { x, y, z };
}

function vec3Add(a, b) {
    return vec3(a.x + b.x, a.y + b.y, a.z + b.z);
}

function vec3Sub(a, b) {
    return vec3(a.x - b.x, a.y - b.y, a.z - b.z);
}

function vec3Scale(v, s) {
    return vec3(v.x * s, v.y * s, v.z * s);
}

function vec3Length(v) {
    return Math.sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

function vec3Normalize(v) {
    const len = vec3Length(v);
    if (len === 0) return vec3(0, 0, 0);
    return vec3(v.x / len, v.y / len, v.z / len);
}

function vec3Dot(a, b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

function vec3Cross(a, b) {
    return vec3(
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    );
}

// Rotate point around origin
function rotateX(p, angle) {
    const c = Math.cos(angle), s = Math.sin(angle);
    return vec3(p.x, p.y * c - p.z * s, p.y * s + p.z * c);
}

function rotateY(p, angle) {
    const c = Math.cos(angle), s = Math.sin(angle);
    return vec3(p.x * c + p.z * s, p.y, -p.x * s + p.z * c);
}

function rotateZ(p, angle) {
    const c = Math.cos(angle), s = Math.sin(angle);
    return vec3(p.x * c - p.y * s, p.x * s + p.y * c, p.z);
}

// Project 3D point to 2D screen (uses current canvas dimensions)
function project(p, centerX, centerY) {
    if (p.z <= 1) return null; // Behind camera
    const scale = FOV / p.z;
    return {
        x: centerX + p.x * scale,
        y: centerY - p.y * scale, // Flip Y for screen coords
        z: p.z,
        scale: scale
    };
}

// ============== Ship Models ==============

// Cobra Mk III style player ship (for other ships)
const COBRA_MODEL = {
    vertices: [
        vec3(0, 0, 30),      // 0: nose
        vec3(-20, 0, -20),   // 1: left wing tip
        vec3(20, 0, -20),    // 2: right wing tip
        vec3(0, 8, -15),     // 3: top
        vec3(0, -5, -15),    // 4: bottom
        vec3(-10, 0, -25),   // 5: left engine
        vec3(10, 0, -25),    // 6: right engine
    ],
    edges: [
        [0, 1], [0, 2], [0, 3], [0, 4], // nose to corners
        [1, 3], [2, 3], [1, 4], [2, 4], // sides
        [1, 5], [5, 6], [6, 2],         // rear
        [3, 5], [3, 6], [4, 5], [4, 6]  // rear connections
    ]
};

// Viper-style police ship
const VIPER_MODEL = {
    vertices: [
        vec3(0, 0, 25),      // 0: nose
        vec3(-15, 0, -15),   // 1: left
        vec3(15, 0, -15),    // 2: right
        vec3(0, 6, -10),     // 3: top
        vec3(0, -4, -10),    // 4: bottom
        vec3(-8, 0, -20),    // 5: left rear
        vec3(8, 0, -20),     // 6: right rear
    ],
    edges: [
        [0, 1], [0, 2], [0, 3], [0, 4],
        [1, 3], [2, 3], [1, 4], [2, 4],
        [1, 5], [2, 6], [5, 6],
        [3, 5], [3, 6], [4, 5], [4, 6]
    ]
};

// Thargoid-style octagonal ship
const THARGOID_MODEL = {
    vertices: (() => {
        const verts = [vec3(0, 0, 0)]; // center
        for (let i = 0; i < 8; i++) {
            const angle = (i / 8) * Math.PI * 2;
            verts.push(vec3(Math.cos(angle) * 25, Math.sin(angle) * 25, 0));
        }
        verts.push(vec3(0, 0, 10));  // top
        verts.push(vec3(0, 0, -10)); // bottom
        return verts;
    })(),
    edges: (() => {
        const edges = [];
        for (let i = 0; i < 8; i++) {
            edges.push([i + 1, ((i + 1) % 8) + 1]); // ring
            edges.push([9, i + 1]);  // top to ring
            edges.push([10, i + 1]); // bottom to ring
        }
        return edges;
    })()
};

// Asteroid
const ASTEROID_MODEL = {
    vertices: [
        vec3(0, 15, 0),
        vec3(12, 8, 8),
        vec3(15, 0, 5),
        vec3(10, -10, 10),
        vec3(-5, -12, 8),
        vec3(-14, -5, 3),
        vec3(-12, 8, 5),
        vec3(-5, 10, -8),
        vec3(8, 5, -12),
        vec3(5, -8, -10),
        vec3(-8, -6, -8),
    ],
    edges: [
        [0, 1], [1, 2], [2, 3], [3, 4], [4, 5], [5, 6], [6, 0],
        [0, 7], [7, 8], [8, 1], [8, 2], [8, 9], [9, 3], [9, 10],
        [10, 4], [10, 5], [10, 7], [7, 6]
    ]
};

// Coriolis space station
const STATION_MODEL = (() => {
    const verts = [];
    const edges = [];
    const size = 80;
    // Create octahedron-like station
    verts.push(vec3(0, size, 0));  // top
    verts.push(vec3(0, -size, 0)); // bottom
    for (let i = 0; i < 8; i++) {
        const angle = (i / 8) * Math.PI * 2;
        verts.push(vec3(Math.cos(angle) * size, 0, Math.sin(angle) * size));
    }
    // Connect top and bottom to ring
    for (let i = 0; i < 8; i++) {
        edges.push([0, i + 2]);
        edges.push([1, i + 2]);
        edges.push([i + 2, ((i + 1) % 8) + 2]);
    }
    return { vertices: verts, edges: edges };
})();

// ============== Game State ==============

const player = {
    pos: vec3(0, 0, 0),
    rot: vec3(0, 0, 0), // pitch, yaw, roll
    speed: 0,
    maxSpeed: 15,
    roll: 0,
    pitch: 0,
    firing: false,
    laserCooldown: 0
};

const stars = [];
const NUM_STARS = 200;

// Initialize stars
for (let i = 0; i < NUM_STARS; i++) {
    stars.push({
        x: (Math.random() - 0.5) * 4000,
        y: (Math.random() - 0.5) * 4000,
        z: (Math.random() - 0.5) * 4000
    });
}

// Space objects
const objects = [];

// Lasers
const lasers = [];

function spawnObject(type, pos, model) {
    objects.push({
        type: type,
        pos: pos,
        rot: vec3(Math.random() * Math.PI * 2, Math.random() * Math.PI * 2, 0),
        rotSpeed: vec3((Math.random() - 0.5) * 0.02, (Math.random() - 0.5) * 0.02, (Math.random() - 0.5) * 0.01),
        model: model,
        vel: vec3((Math.random() - 0.5) * 0.5, (Math.random() - 0.5) * 0.5, (Math.random() - 0.5) * 0.5),
        scale: type === 'station' ? 1 : (0.5 + Math.random() * 1.5),
        hostile: type === 'thargoid'
    });
}

// Spawn initial objects
spawnObject('station', vec3(0, 0, 800), STATION_MODEL);
spawnObject('ship', vec3(-200, 50, 400), COBRA_MODEL);
spawnObject('ship', vec3(150, -30, 350), VIPER_MODEL);
spawnObject('thargoid', vec3(-100, 100, 600), THARGOID_MODEL);
spawnObject('asteroid', vec3(100, 80, 500), ASTEROID_MODEL);
spawnObject('asteroid', vec3(-150, -60, 600), ASTEROID_MODEL);
spawnObject('asteroid', vec3(250, 20, 450), ASTEROID_MODEL);

// ============== Input Handling ==============

const keys = {};

canvas.addEventListener('keydown', (e) => {
    const key = e.key.toLowerCase();
    keys[key] = true;
    // Fire laser on space
    if ((e.key === ' ' || key === ' ') && player.laserCooldown <= 0) {
        fireLaser();
    }
});

// Also support mouse click to fire
canvas.addEventListener('click', (e) => {
    if (player.laserCooldown <= 0) {
        fireLaser();
    }
});

canvas.addEventListener('keyup', (e) => {
    keys[e.key.toLowerCase()] = false;
});

function fireLaser() {
    playSound('laser', 0.5);
    player.laserCooldown = 10;

    // Create laser beam in front of player
    const forward = vec3(0, 0, 1);
    const dir = rotateY(rotateX(forward, player.rot.x), player.rot.y);

    lasers.push({
        pos: vec3Add(player.pos, vec3Scale(dir, 50)),
        dir: dir,
        life: 60
    });
}

// ============== Rendering ==============

function transformPoint(p, obj) {
    // Scale
    let pt = vec3Scale(p, obj.scale);
    // Rotate
    pt = rotateX(pt, obj.rot.x);
    pt = rotateY(pt, obj.rot.y);
    pt = rotateZ(pt, obj.rot.z);
    // Translate to world position
    pt = vec3Add(pt, obj.pos);
    return pt;
}

function worldToCamera(p) {
    // Translate relative to player
    let pt = vec3Sub(p, player.pos);
    // Rotate by inverse of player rotation
    pt = rotateY(pt, -player.rot.y);
    pt = rotateX(pt, -player.rot.x);
    pt = rotateZ(pt, -player.rot.z);
    return pt;
}

function drawLine(p1, p2, width, height, centerX, centerY) {
    const sp1 = project(p1, centerX, centerY);
    const sp2 = project(p2, centerX, centerY);
    if (!sp1 || !sp2) return;

    // Clip to screen bounds roughly
    if (sp1.x < -100 || sp1.x > width + 100 || sp1.y < -100 || sp1.y > height + 100) return;
    if (sp2.x < -100 || sp2.x > width + 100 || sp2.y < -100 || sp2.y > height + 100) return;

    ctx.beginPath();
    ctx.moveTo(sp1.x, sp1.y);
    ctx.lineTo(sp2.x, sp2.y);
    ctx.stroke();
}

function drawModel(obj, width, height, centerX, centerY) {
    const model = obj.model;
    const transformedVerts = model.vertices.map(v => {
        const world = transformPoint(v, obj);
        return worldToCamera(world);
    });

    // Check if object is behind us
    const centerCam = worldToCamera(obj.pos);
    if (centerCam.z < 1) return;

    // Distance-based brightness
    const dist = vec3Length(centerCam);
    if (dist > 2000) return;

    const brightness = Math.max(0.3, 1 - dist / 2000);
    const r = obj.hostile ? Math.floor(255 * brightness) : 0;
    const g = Math.floor(255 * brightness);
    const b = 0;
    ctx.strokeStyle = `rgb(${r},${g},${b})`;
    ctx.lineWidth = dist < 200 ? 2 : 1;

    for (const edge of model.edges) {
        const p1 = transformedVerts[edge[0]];
        const p2 = transformedVerts[edge[1]];
        drawLine(p1, p2, width, height, centerX, centerY);
    }
}

function drawStars(width, height, centerX, centerY) {
    ctx.fillStyle = WIRE_COLOR;
    for (const star of stars) {
        const camPos = worldToCamera(star);
        if (camPos.z < 1) continue;

        const sp = project(camPos, centerX, centerY);
        if (!sp) continue;
        if (sp.x < 0 || sp.x > width || sp.y < 0 || sp.y > height) continue;

        const size = Math.max(1, 3 - camPos.z / 500);
        ctx.fillRect(sp.x, sp.y, size, size);
    }
}

function drawLasers(width, height, centerX, centerY) {
    ctx.strokeStyle = '#ff0000';
    ctx.lineWidth = 3;

    for (const laser of lasers) {
        const p1 = worldToCamera(laser.pos);
        const p2 = worldToCamera(vec3Add(laser.pos, vec3Scale(laser.dir, 100)));

        // Draw laser if at least partially in front
        if (p1.z > 0.1 || p2.z > 0.1) {
            // Clamp points that are behind camera
            const clampedP1 = p1.z < 1 ? vec3(p1.x, p1.y, 1) : p1;
            const clampedP2 = p2.z < 1 ? vec3(p2.x, p2.y, 1) : p2;

            const sp1 = project(clampedP1, centerX, centerY);
            const sp2 = project(clampedP2, centerX, centerY);
            if (sp1 && sp2) {
                ctx.beginPath();
                ctx.moveTo(sp1.x, sp1.y);
                ctx.lineTo(sp2.x, sp2.y);
                ctx.stroke();
            }
        }
    }

    // Also draw laser from crosshair when firing (immediate visual feedback)
    if (player.laserCooldown > 8) {
        ctx.strokeStyle = '#ff0000';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.moveTo(centerX, centerY);
        ctx.lineTo(centerX, centerY - height * 0.3);
        ctx.stroke();
    }
}

function drawHUD(width, height, centerX, centerY) {
    ctx.strokeStyle = WIRE_COLOR;
    ctx.fillStyle = WIRE_COLOR;
    ctx.lineWidth = 1;

    // Scale font with window
    const fontSize = Math.max(12, Math.floor(height / 40));
    ctx.font = fontSize + 'px monospace';

    // Crosshair
    const crossSize = Math.floor(height / 30);
    const crossGap = Math.floor(crossSize / 2.5);
    ctx.beginPath();
    ctx.moveTo(centerX - crossSize, centerY);
    ctx.lineTo(centerX - crossGap, centerY);
    ctx.moveTo(centerX + crossGap, centerY);
    ctx.lineTo(centerX + crossSize, centerY);
    ctx.moveTo(centerX, centerY - crossSize);
    ctx.lineTo(centerX, centerY - crossGap);
    ctx.moveTo(centerX, centerY + crossGap);
    ctx.lineTo(centerX, centerY + crossSize);
    ctx.stroke();

    // Scanner box (bottom center) - scales with window
    const scanW = Math.floor(width * 0.25);
    const scanH = Math.floor(height * 0.12);
    const scanX = centerX - scanW / 2;
    const scanY = height - scanH - 20;

    ctx.strokeStyle = DIM_COLOR;
    ctx.strokeRect(scanX, scanY, scanW, scanH);

    // Scanner center line
    ctx.beginPath();
    ctx.moveTo(scanX, scanY + scanH / 2);
    ctx.lineTo(scanX + scanW, scanY + scanH / 2);
    ctx.stroke();

    // Draw objects on scanner
    ctx.fillStyle = WIRE_COLOR;
    for (const obj of objects) {
        const rel = worldToCamera(obj.pos);
        const dist = vec3Length(rel);
        if (dist > 1500) continue;

        const sx = scanX + scanW / 2 + (rel.x / 1500) * (scanW / 2);
        const sy = scanY + scanH / 2 - (rel.z / 1500) * (scanH / 2);

        if (sx >= scanX && sx <= scanX + scanW && sy >= scanY && sy <= scanY + scanH) {
            // Vertical line showing height
            const heightLine = (rel.y / 500) * (scanH / 4);
            ctx.strokeStyle = obj.hostile ? '#ff0000' : WIRE_COLOR;
            ctx.beginPath();
            ctx.moveTo(sx, sy);
            ctx.lineTo(sx, sy - heightLine);
            ctx.stroke();
            ctx.fillStyle = obj.hostile ? '#ff0000' : WIRE_COLOR;
            ctx.fillRect(sx - 2, sy - 2, 4, 4);
        }
    }

    // Speed indicator (left side) - scales with window
    ctx.strokeStyle = WIRE_COLOR;
    const speedX = Math.floor(width * 0.05);
    const speedH = Math.floor(height * 0.25);
    const speedY = centerY - speedH / 2;
    const speedW = Math.floor(width * 0.02);

    ctx.strokeRect(speedX, speedY, speedW, speedH);

    const speedFill = (player.speed / player.maxSpeed) * speedH;
    ctx.fillStyle = WIRE_COLOR;
    ctx.fillRect(speedX + 2, speedY + speedH - speedFill, speedW - 4, speedFill);

    ctx.fillText('S', speedX, speedY - 10);

    // Roll indicator (top) - scales with window
    const rollWidth = Math.floor(width * 0.15);
    const rollX = centerX;
    const rollY = Math.floor(height * 0.06);
    ctx.beginPath();
    ctx.moveTo(rollX - rollWidth, rollY);
    ctx.lineTo(rollX + rollWidth, rollY);
    ctx.stroke();

    // Roll marker
    const rollMarker = rollX + Math.sin(player.rot.z) * (rollWidth * 0.8);
    ctx.beginPath();
    ctx.moveTo(rollMarker, rollY - 8);
    ctx.lineTo(rollMarker, rollY + 8);
    ctx.stroke();

    // Compass (heading)
    ctx.fillStyle = WIRE_COLOR;
    ctx.fillText('HDG: ' + Math.floor((player.rot.y * 180 / Math.PI + 360) % 360) + '\u00B0', 20, 30);

    // Speed readout
    ctx.fillText('SPD: ' + player.speed.toFixed(1), 20, 30 + fontSize + 5);

    // Laser indicator
    if (player.laserCooldown > 0) {
        ctx.fillStyle = '#ff0000';
    }
    ctx.fillText('LASER: ' + (player.laserCooldown > 0 ? 'CHARGING' : 'READY'), 20, 30 + (fontSize + 5) * 2);

    // Instructions
    ctx.fillStyle = DIM_COLOR;
    const instrY = height - 10;
    ctx.fillText('W/S: Speed  A/D: Roll  Arrows: Pitch/Yaw  SPACE: Fire', 20, instrY);
}

function drawCockpit(width, height, centerX, centerY) {
    ctx.strokeStyle = DIM_COLOR;
    ctx.lineWidth = 2;

    // Cockpit frame lines - scale with window
    const strutInset = Math.floor(width * 0.15);
    const strutTop = Math.floor(height * 0.08);

    // Left strut
    ctx.beginPath();
    ctx.moveTo(0, height);
    ctx.lineTo(centerX - strutInset, centerY + 50);
    ctx.lineTo(centerX - strutInset - 50, 0);
    ctx.stroke();

    // Right strut
    ctx.beginPath();
    ctx.moveTo(width, height);
    ctx.lineTo(centerX + strutInset, centerY + 50);
    ctx.lineTo(centerX + strutInset + 50, 0);
    ctx.stroke();

    // Top frame
    ctx.beginPath();
    ctx.moveTo(0, strutTop);
    ctx.lineTo(centerX - strutInset - 50, strutTop);
    ctx.lineTo(centerX, strutTop - 20);
    ctx.lineTo(centerX + strutInset + 50, strutTop);
    ctx.lineTo(width, strutTop);
    ctx.stroke();
}

// ============== Game Loop ==============

let lastTime = 0;
let engineSoundTime = 0;

function update(timestamp) {
    const dt = Math.min(32, timestamp - lastTime) / 16; // Normalize to ~60fps
    lastTime = timestamp;

    // Speed control
    if (keys['w']) {
        player.speed = Math.min(player.maxSpeed, player.speed + 0.2 * dt);
        // Engine sound
        if (timestamp - engineSoundTime > 300) {
            playSound('engine', 0.3);
            engineSoundTime = timestamp;
        }
    }
    if (keys['s']) player.speed = Math.max(0, player.speed - 0.2 * dt);

    // Roll
    if (keys['a']) player.rot.z += 0.03 * dt;
    if (keys['d']) player.rot.z -= 0.03 * dt;

    // Pitch and yaw
    if (keys['arrowup']) player.rot.x += 0.02 * dt;
    if (keys['arrowdown']) player.rot.x -= 0.02 * dt;
    if (keys['arrowleft']) player.rot.y += 0.02 * dt;
    if (keys['arrowright']) player.rot.y -= 0.02 * dt;

    // Laser cooldown
    if (player.laserCooldown > 0) player.laserCooldown -= dt;

    // Move player forward based on rotation
    const forward = vec3(0, 0, player.speed * dt);
    const rotatedForward = rotateY(rotateX(forward, player.rot.x), player.rot.y);
    player.pos = vec3Add(player.pos, rotatedForward);

    // Update objects
    for (const obj of objects) {
        // Rotate
        obj.rot.x += obj.rotSpeed.x * dt;
        obj.rot.y += obj.rotSpeed.y * dt;
        obj.rot.z += obj.rotSpeed.z * dt;

        // Move (slight drift)
        obj.pos = vec3Add(obj.pos, vec3Scale(obj.vel, dt));
    }

    // Update lasers
    for (let i = lasers.length - 1; i >= 0; i--) {
        const laser = lasers[i];
        laser.pos = vec3Add(laser.pos, vec3Scale(laser.dir, 20 * dt));
        laser.life -= dt;

        // Check collision with objects
        for (let j = objects.length - 1; j >= 0; j--) {
            const obj = objects[j];
            if (obj.type === 'station') continue; // Don't destroy station
            const dist = vec3Length(vec3Sub(laser.pos, obj.pos));
            if (dist < 30 * obj.scale) {
                // Hit!
                playSound('explosion', 0.7);
                objects.splice(j, 1);
                laser.life = 0;
                break;
            }
        }

        if (laser.life <= 0) {
            lasers.splice(i, 1);
        }
    }

    // Wrap stars around player
    for (const star of stars) {
        const rel = vec3Sub(star, player.pos);
        if (rel.x > 2000) star.x -= 4000;
        if (rel.x < -2000) star.x += 4000;
        if (rel.y > 2000) star.y -= 4000;
        if (rel.y < -2000) star.y += 4000;
        if (rel.z > 2000) star.z -= 4000;
        if (rel.z < -2000) star.z += 4000;
    }

    // Spawn new objects occasionally
    if (objects.length < 10 && Math.random() < 0.005) {
        const angle = Math.random() * Math.PI * 2;
        const dist = 800 + Math.random() * 400;
        const pos = vec3Add(player.pos, vec3(
            Math.sin(angle) * dist,
            (Math.random() - 0.5) * 200,
            Math.cos(angle) * dist
        ));
        const types = [COBRA_MODEL, VIPER_MODEL, ASTEROID_MODEL, THARGOID_MODEL];
        const typeNames = ['ship', 'ship', 'asteroid', 'thargoid'];
        const idx = Math.floor(Math.random() * types.length);
        spawnObject(typeNames[idx], pos, types[idx]);
        playSound('blip', 0.3);
    }
}

function draw(timestamp) {
    // Get current canvas dimensions (responsive)
    const width = ctx.canvas.width;
    const height = ctx.canvas.height;
    const centerX = width / 2;
    const centerY = height / 2;

    // Clear screen
    ctx.fillStyle = BG_COLOR;
    ctx.fillRect(0, 0, width, height);

    // Update game state
    update(timestamp);

    // Draw starfield
    drawStars(width, height, centerX, centerY);

    // Sort objects by distance for proper draw order
    const sortedObjects = [...objects].sort((a, b) => {
        const distA = vec3Length(vec3Sub(a.pos, player.pos));
        const distB = vec3Length(vec3Sub(b.pos, player.pos));
        return distB - distA;
    });

    // Draw space objects
    for (const obj of sortedObjects) {
        drawModel(obj, width, height, centerX, centerY);
    }

    // Draw lasers
    drawLasers(width, height, centerX, centerY);

    // Draw cockpit overlay
    drawCockpit(width, height, centerX, centerY);

    // Draw HUD
    drawHUD(width, height, centerX, centerY);

    requestAnimationFrame(draw);
}

// Initialize and start
console.log("ELITE-STYLE SPACE SIMULATOR");
console.log("Controls: W/S = Speed, A/D = Roll, Arrows = Pitch/Yaw, SPACE = Fire");
loadSounds();
requestAnimationFrame(draw);
