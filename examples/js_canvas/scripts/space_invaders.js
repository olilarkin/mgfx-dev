// BBC Micro Style Space Invaders
// Monochrome (white on black) with 8-bit pixel art aesthetics

// ============================================================================
// CONSTANTS & CONFIG
// ============================================================================
// Design resolution - game is authored for this size
const DESIGN_WIDTH = 800;
const DESIGN_HEIGHT = 600;

// Use design dimensions for game logic
const WIDTH = DESIGN_WIDTH;
const HEIGHT = DESIGN_HEIGHT;
const PIXEL_SIZE = 4;  // Each "pixel" is 4x4 real pixels for that chunky look
const COLOR = '#FFFFFF';
const BG_COLOR = '#000000';

// Game speeds
const PLAYER_SPEED = 6;
const BULLET_SPEED = 10;
const ALIEN_BULLET_SPEED = 2.5;
const ALIEN_MOVE_INTERVAL_START = 1200;  // ms between alien moves (slower start)
const ALIEN_MOVE_INTERVAL_MIN = 150;
const ALIEN_DROP_DISTANCE = PIXEL_SIZE * 3;
const ALIEN_FIRE_CHANCE = 0.001;  // per alien per frame (much lower)
const PLAYER_FIRE_COOLDOWN = 250;  // ms between player shots

// ============================================================================
// AUDIO (optional - game works without sound files)
// ============================================================================
const shootSound = Audio.load('sounds/shoot.wav');
const explosionSound = Audio.load('sounds/explosion.wav');
const playerDeathSound = Audio.load('sounds/player_death.wav');

// ============================================================================
// SPRITE DATA (1s are pixels to draw)
// ============================================================================

// Player cannon (11x8 pixels)
const PLAYER_SPRITE = [
    [0,0,0,0,0,1,0,0,0,0,0],
    [0,0,0,0,1,1,1,0,0,0,0],
    [0,0,0,0,1,1,1,0,0,0,0],
    [0,1,1,1,1,1,1,1,1,1,0],
    [1,1,1,1,1,1,1,1,1,1,1],
    [1,1,1,1,1,1,1,1,1,1,1],
    [1,1,1,1,1,1,1,1,1,1,1],
    [1,1,1,1,1,1,1,1,1,1,1],
];

// Alien type 1 - squid (top rows, 30 points) - 8x8
const ALIEN1_SPRITE_A = [
    [0,0,0,1,1,0,0,0],
    [0,0,1,1,1,1,0,0],
    [0,1,1,1,1,1,1,0],
    [1,1,0,1,1,0,1,1],
    [1,1,1,1,1,1,1,1],
    [0,0,1,0,0,1,0,0],
    [0,1,0,1,1,0,1,0],
    [1,0,1,0,0,1,0,1],
];

const ALIEN1_SPRITE_B = [
    [0,0,0,1,1,0,0,0],
    [0,0,1,1,1,1,0,0],
    [0,1,1,1,1,1,1,0],
    [1,1,0,1,1,0,1,1],
    [1,1,1,1,1,1,1,1],
    [0,1,0,1,1,0,1,0],
    [1,0,0,0,0,0,0,1],
    [0,1,0,0,0,0,1,0],
];

// Alien type 2 - crab (middle rows, 20 points) - 11x8
const ALIEN2_SPRITE_A = [
    [0,0,1,0,0,0,0,0,1,0,0],
    [0,0,0,1,0,0,0,1,0,0,0],
    [0,0,1,1,1,1,1,1,1,0,0],
    [0,1,1,0,1,1,1,0,1,1,0],
    [1,1,1,1,1,1,1,1,1,1,1],
    [1,0,1,1,1,1,1,1,1,0,1],
    [1,0,1,0,0,0,0,0,1,0,1],
    [0,0,0,1,1,0,1,1,0,0,0],
];

const ALIEN2_SPRITE_B = [
    [0,0,1,0,0,0,0,0,1,0,0],
    [1,0,0,1,0,0,0,1,0,0,1],
    [1,0,1,1,1,1,1,1,1,0,1],
    [1,1,1,0,1,1,1,0,1,1,1],
    [1,1,1,1,1,1,1,1,1,1,1],
    [0,1,1,1,1,1,1,1,1,1,0],
    [0,0,1,0,0,0,0,0,1,0,0],
    [0,1,0,0,0,0,0,0,0,1,0],
];

// Alien type 3 - octopus (bottom rows, 10 points) - 12x8
const ALIEN3_SPRITE_A = [
    [0,0,0,0,1,1,1,1,0,0,0,0],
    [0,1,1,1,1,1,1,1,1,1,1,0],
    [1,1,1,1,1,1,1,1,1,1,1,1],
    [1,1,1,0,0,1,1,0,0,1,1,1],
    [1,1,1,1,1,1,1,1,1,1,1,1],
    [0,0,0,1,1,0,0,1,1,0,0,0],
    [0,0,1,1,0,1,1,0,1,1,0,0],
    [1,1,0,0,0,0,0,0,0,0,1,1],
];

const ALIEN3_SPRITE_B = [
    [0,0,0,0,1,1,1,1,0,0,0,0],
    [0,1,1,1,1,1,1,1,1,1,1,0],
    [1,1,1,1,1,1,1,1,1,1,1,1],
    [1,1,1,0,0,1,1,0,0,1,1,1],
    [1,1,1,1,1,1,1,1,1,1,1,1],
    [0,0,1,1,1,0,0,1,1,1,0,0],
    [0,1,1,0,0,1,1,0,0,1,1,0],
    [0,0,1,1,0,0,0,0,1,1,0,0],
];

// Explosion sprite
const EXPLOSION_SPRITE = [
    [0,0,0,1,0,0,0,1,0,0,0],
    [1,0,0,0,1,0,1,0,0,0,1],
    [0,1,0,0,0,0,0,0,0,1,0],
    [0,0,1,0,0,0,0,0,1,0,0],
    [1,0,0,0,0,0,0,0,0,0,1],
    [0,0,1,0,0,0,0,0,1,0,0],
    [0,1,0,0,0,0,0,0,0,1,0],
    [1,0,0,0,1,0,1,0,0,0,1],
    [0,0,0,1,0,0,0,1,0,0,0],
];

// Shield shape (22x16 pixels)
const SHIELD_SPRITE = [
    [0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0,0],
    [0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0],
    [0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0],
    [0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0],
    [1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1],
    [1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1],
    [1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1],
    [1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1],
    [1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1],
    [1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1],
    [1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1],
    [1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1],
    [1,1,1,1,1,1,1,0,0,0,0,0,0,0,0,1,1,1,1,1,1,1],
    [1,1,1,1,1,1,0,0,0,0,0,0,0,0,0,0,1,1,1,1,1,1],
    [1,1,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,1],
    [1,1,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,1],
];

// ============================================================================
// GAME STATE
// ============================================================================
let gameState = 'start';  // 'start', 'playing', 'gameover'
let score = 0;
let highScore = 0;
let lives = 5;
let lastTime = 0;

// Player
let player = {
    x: WIDTH / 2 - (11 * PIXEL_SIZE) / 2,
    y: HEIGHT - 80,
    width: 11 * PIXEL_SIZE,
    height: 8 * PIXEL_SIZE,
    alive: true,
    respawnTime: 0,
};

// Bullets
let playerBullet = null;
let alienBullets = [];
let playerFireCooldown = 0;

// Invaders
let invaders = [];
let alienDirection = 1;  // 1 = right, -1 = left
let alienMoveTimer = 0;
let alienMoveInterval = ALIEN_MOVE_INTERVAL_START;
let alienAnimFrame = 0;

// Shields
let shields = [];

// Particles for explosions
let particles = [];

// Screen flash
let screenFlash = 0;

// Input
const keys = {};

// ============================================================================
// HELPER FUNCTIONS
// ============================================================================

function drawSprite(sprite, x, y, color = COLOR) {
    ctx.fillStyle = color;
    for (let row = 0; row < sprite.length; row++) {
        for (let col = 0; col < sprite[row].length; col++) {
            if (sprite[row][col]) {
                ctx.fillRect(
                    x + col * PIXEL_SIZE,
                    y + row * PIXEL_SIZE,
                    PIXEL_SIZE,
                    PIXEL_SIZE
                );
            }
        }
    }
}

function drawText(text, x, y, size = 16) {
    // BBC Micro style blocky text
    ctx.font = `bold ${size}px monospace`;
    ctx.textAlign = 'center';
    ctx.fillStyle = COLOR;
    ctx.fillText(text, x, y);
}

function collides(ax, ay, aw, ah, bx, by, bw, bh) {
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

function spawnExplosionParticles(x, y, count = 10) {
    for (let i = 0; i < count; i++) {
        const angle = (Math.PI * 2 * i) / count + Math.random() * 0.5;
        const speed = 2 + Math.random() * 3;
        particles.push({
            x: x,
            y: y,
            vx: Math.cos(angle) * speed,
            vy: Math.sin(angle) * speed,
            size: PIXEL_SIZE * (1 + Math.random()),
            life: 1.0,
            decay: 0.02 + Math.random() * 0.02,
        });
    }
}

// ============================================================================
// GAME INITIALIZATION
// ============================================================================

function initGame() {
    score = 0;
    lives = 5;

    // Reset player
    player.x = WIDTH / 2 - (11 * PIXEL_SIZE) / 2;
    player.alive = true;
    player.respawnTime = 0;

    // Clear bullets
    playerBullet = null;
    alienBullets = [];
    playerFireCooldown = 0;

    // Clear particles
    particles = [];
    screenFlash = 0;

    // Create invaders (5 rows x 11 columns)
    invaders = [];
    const startX = 80;
    const startY = 100;
    const spacingX = 50;
    const spacingY = 40;

    for (let row = 0; row < 5; row++) {
        for (let col = 0; col < 11; col++) {
            let type, points, sprite_a, sprite_b, width;
            if (row === 0) {
                type = 1;
                points = 30;
                sprite_a = ALIEN1_SPRITE_A;
                sprite_b = ALIEN1_SPRITE_B;
                width = 8;
            } else if (row < 3) {
                type = 2;
                points = 20;
                sprite_a = ALIEN2_SPRITE_A;
                sprite_b = ALIEN2_SPRITE_B;
                width = 11;
            } else {
                type = 3;
                points = 10;
                sprite_a = ALIEN3_SPRITE_A;
                sprite_b = ALIEN3_SPRITE_B;
                width = 12;
            }

            invaders.push({
                x: startX + col * spacingX,
                y: startY + row * spacingY,
                type: type,
                points: points,
                sprite_a: sprite_a,
                sprite_b: sprite_b,
                width: width * PIXEL_SIZE,
                height: 8 * PIXEL_SIZE,
                alive: true,
                exploding: false,
                explodeTime: 0,
            });
        }
    }

    // Reset alien movement
    alienDirection = 1;
    alienMoveTimer = 0;
    alienMoveInterval = ALIEN_MOVE_INTERVAL_START;
    alienAnimFrame = 0;

    // Create shields
    shields = [];
    const shieldY = HEIGHT - 150;
    const shieldSpacing = WIDTH / 5;
    for (let i = 0; i < 4; i++) {
        // Create a copy of shield pixels that can be destroyed
        const shieldPixels = SHIELD_SPRITE.map(row => [...row]);
        shields.push({
            x: shieldSpacing * (i + 0.5) - (22 * PIXEL_SIZE) / 2,
            y: shieldY,
            pixels: shieldPixels,
            width: 22 * PIXEL_SIZE,
            height: 16 * PIXEL_SIZE,
        });
    }
}

// ============================================================================
// INPUT HANDLING
// ============================================================================

canvas.addEventListener('keydown', (e) => {
    keys[e.key] = true;

    // Start game or restart
    if (e.key === ' ') {
        if (gameState === 'start' || gameState === 'gameover') {
            gameState = 'playing';
            initGame();
        }
    }
});

canvas.addEventListener('keyup', (e) => {
    keys[e.key] = false;
});

// ============================================================================
// UPDATE FUNCTIONS
// ============================================================================

function update(timestamp) {
    const dt = timestamp - lastTime;
    lastTime = timestamp;

    if (gameState !== 'playing') return;

    // Update screen flash
    if (screenFlash > 0) {
        screenFlash -= 0.05;
    }

    // Update particles
    for (let i = particles.length - 1; i >= 0; i--) {
        const p = particles[i];
        p.x += p.vx;
        p.y += p.vy;
        p.vy += 0.1;  // gravity
        p.life -= p.decay;
        if (p.life <= 0) {
            particles.splice(i, 1);
        }
    }

    // Player movement
    if (player.alive) {
        if (keys['ArrowLeft'] || keys['a']) {
            player.x -= PLAYER_SPEED;
        }
        if (keys['ArrowRight'] || keys['d']) {
            player.x += PLAYER_SPEED;
        }
        // Bounds checking
        player.x = Math.max(10, Math.min(WIDTH - player.width - 10, player.x));

        // Fire bullet (with cooldown to prevent rapid sound spam)
        if (playerFireCooldown > 0) {
            playerFireCooldown -= dt;
        }
        if (keys[' '] && !playerBullet && playerFireCooldown <= 0) {
            shootSound.play(0.5);
            playerBullet = {
                x: player.x + player.width / 2 - PIXEL_SIZE / 2,
                y: player.y - PIXEL_SIZE * 2,
                width: PIXEL_SIZE,
                height: PIXEL_SIZE * 4,
            };
            playerFireCooldown = PLAYER_FIRE_COOLDOWN;
        }
    } else {
        // Respawn timer
        player.respawnTime -= dt;
        if (player.respawnTime <= 0 && lives > 0) {
            player.alive = true;
            player.x = WIDTH / 2 - player.width / 2;
        }
    }

    // Update player bullet
    if (playerBullet) {
        playerBullet.y -= BULLET_SPEED;
        if (playerBullet.y < 0) {
            playerBullet = null;
        }
    }

    // Update alien bullets
    for (let i = alienBullets.length - 1; i >= 0; i--) {
        alienBullets[i].y += ALIEN_BULLET_SPEED;
        if (alienBullets[i].y > HEIGHT) {
            alienBullets.splice(i, 1);
        }
    }

    // Alien movement (step-based like original)
    alienMoveTimer += dt;
    if (alienMoveTimer >= alienMoveInterval) {
        alienMoveTimer = 0;
        alienAnimFrame = 1 - alienAnimFrame;  // Toggle animation

        // Check if any alien hit edge
        let hitEdge = false;
        for (const inv of invaders) {
            if (!inv.alive) continue;
            if (alienDirection === 1 && inv.x + inv.width > WIDTH - 20) {
                hitEdge = true;
                break;
            }
            if (alienDirection === -1 && inv.x < 20) {
                hitEdge = true;
                break;
            }
        }

        if (hitEdge) {
            // Move down and reverse direction
            alienDirection *= -1;
            for (const inv of invaders) {
                inv.y += ALIEN_DROP_DISTANCE;
            }
        } else {
            // Move sideways
            for (const inv of invaders) {
                inv.x += alienDirection * PIXEL_SIZE * 2;
            }
        }

        // Speed up as fewer aliens remain
        const aliveCount = invaders.filter(i => i.alive).length;
        alienMoveInterval = Math.max(
            ALIEN_MOVE_INTERVAL_MIN,
            ALIEN_MOVE_INTERVAL_START * (aliveCount / 55)
        );
    }

    // Update exploding invaders
    for (const inv of invaders) {
        if (inv.exploding) {
            inv.explodeTime -= dt;
            if (inv.explodeTime <= 0) {
                inv.alive = false;
                inv.exploding = false;
            }
        }
    }

    // Alien firing
    const aliveInvaders = invaders.filter(i => i.alive && !i.exploding);
    for (const inv of aliveInvaders) {
        if (Math.random() < ALIEN_FIRE_CHANCE) {
            alienBullets.push({
                x: inv.x + inv.width / 2 - PIXEL_SIZE / 2,
                y: inv.y + inv.height,
                width: PIXEL_SIZE,
                height: PIXEL_SIZE * 3,
            });
        }
    }

    // Check collisions
    checkCollisions();

    // Check win/lose conditions
    if (aliveInvaders.length === 0) {
        // Win - restart with higher score
        if (score > highScore) highScore = score;
        initGame();
    }

    // Check if aliens reached bottom
    for (const inv of invaders) {
        if (inv.alive && inv.y + inv.height > player.y) {
            gameState = 'gameover';
            if (score > highScore) highScore = score;
        }
    }
}

function checkCollisions() {
    // Player bullet vs invaders
    if (playerBullet) {
        for (const inv of invaders) {
            if (!inv.alive || inv.exploding) continue;
            if (collides(
                playerBullet.x, playerBullet.y,
                playerBullet.width, playerBullet.height,
                inv.x, inv.y, inv.width, inv.height
            )) {
                // Hit!
                score += inv.points;
                inv.exploding = true;
                inv.explodeTime = 200;  // Show explosion for 200ms
                explosionSound.play(0.6);
                spawnExplosionParticles(
                    inv.x + inv.width / 2,
                    inv.y + inv.height / 2,
                    12
                );
                playerBullet = null;
                break;
            }
        }
    }

    // Player bullet vs shields
    if (playerBullet) {
        for (const shield of shields) {
            if (collides(
                playerBullet.x, playerBullet.y,
                playerBullet.width, playerBullet.height,
                shield.x, shield.y, shield.width, shield.height
            )) {
                // Check pixel-level collision
                const localX = Math.floor((playerBullet.x - shield.x) / PIXEL_SIZE);
                const localY = Math.floor((playerBullet.y - shield.y) / PIXEL_SIZE);

                // Damage shield in area
                let hit = false;
                for (let dy = -1; dy <= 1; dy++) {
                    for (let dx = -1; dx <= 1; dx++) {
                        const py = localY + dy;
                        const px = localX + dx;
                        if (py >= 0 && py < shield.pixels.length &&
                            px >= 0 && px < shield.pixels[0].length) {
                            if (shield.pixels[py][px]) {
                                shield.pixels[py][px] = 0;
                                hit = true;
                            }
                        }
                    }
                }

                if (hit) {
                    spawnExplosionParticles(playerBullet.x, playerBullet.y, 5);
                    playerBullet = null;
                    break;
                }
            }
        }
    }

    // Alien bullets vs player
    if (player.alive) {
        for (let i = alienBullets.length - 1; i >= 0; i--) {
            const bullet = alienBullets[i];
            if (collides(
                bullet.x, bullet.y, bullet.width, bullet.height,
                player.x, player.y, player.width, player.height
            )) {
                // Player hit!
                alienBullets.splice(i, 1);
                lives--;
                player.alive = false;
                player.respawnTime = 2000;  // 2 second respawn
                screenFlash = 1.0;
                playerDeathSound.play(0.8);
                spawnExplosionParticles(
                    player.x + player.width / 2,
                    player.y + player.height / 2,
                    20
                );

                if (lives <= 0) {
                    gameState = 'gameover';
                    if (score > highScore) highScore = score;
                }
                break;
            }
        }
    }

    // Alien bullets vs shields
    for (let i = alienBullets.length - 1; i >= 0; i--) {
        const bullet = alienBullets[i];
        for (const shield of shields) {
            if (collides(
                bullet.x, bullet.y, bullet.width, bullet.height,
                shield.x, shield.y, shield.width, shield.height
            )) {
                const localX = Math.floor((bullet.x - shield.x) / PIXEL_SIZE);
                const localY = Math.floor((bullet.y - shield.y) / PIXEL_SIZE);

                let hit = false;
                for (let dy = -1; dy <= 1; dy++) {
                    for (let dx = -1; dx <= 1; dx++) {
                        const py = localY + dy;
                        const px = localX + dx;
                        if (py >= 0 && py < shield.pixels.length &&
                            px >= 0 && px < shield.pixels[0].length) {
                            if (shield.pixels[py][px]) {
                                shield.pixels[py][px] = 0;
                                hit = true;
                            }
                        }
                    }
                }

                if (hit) {
                    spawnExplosionParticles(bullet.x, bullet.y, 4);
                    alienBullets.splice(i, 1);
                    break;
                }
            }
        }
    }

    // Invaders vs shields (they destroy shields when moving through)
    for (const inv of invaders) {
        if (!inv.alive) continue;
        for (const shield of shields) {
            if (collides(
                inv.x, inv.y, inv.width, inv.height,
                shield.x, shield.y, shield.width, shield.height
            )) {
                // Destroy overlapping shield pixels
                const startX = Math.max(0, Math.floor((inv.x - shield.x) / PIXEL_SIZE));
                const endX = Math.min(shield.pixels[0].length, Math.ceil((inv.x + inv.width - shield.x) / PIXEL_SIZE));
                const startY = Math.max(0, Math.floor((inv.y - shield.y) / PIXEL_SIZE));
                const endY = Math.min(shield.pixels.length, Math.ceil((inv.y + inv.height - shield.y) / PIXEL_SIZE));

                for (let py = startY; py < endY; py++) {
                    for (let px = startX; px < endX; px++) {
                        shield.pixels[py][px] = 0;
                    }
                }
            }
        }
    }
}

// ============================================================================
// DRAW FUNCTIONS
// ============================================================================

function draw() {
    // Calculate scale to fill canvas while maintaining aspect ratio
    const canvasWidth = ctx.canvas.width;
    const canvasHeight = ctx.canvas.height;
    const scaleX = canvasWidth / DESIGN_WIDTH;
    const scaleY = canvasHeight / DESIGN_HEIGHT;
    const scale = Math.min(scaleX, scaleY);

    // Center the game if aspect ratios don't match
    const offsetX = (canvasWidth - DESIGN_WIDTH * scale) / 2;
    const offsetY = (canvasHeight - DESIGN_HEIGHT * scale) / 2;

    // Clear entire canvas first
    ctx.fillStyle = BG_COLOR;
    ctx.fillRect(0, 0, canvasWidth, canvasHeight);

    // Apply scaling transform
    ctx.save();
    ctx.translate(offsetX, offsetY);
    ctx.scale(scale, scale);

    if (gameState === 'start') {
        drawStartScreen();
        ctx.restore();
        return;
    }

    if (gameState === 'gameover') {
        drawGameOverScreen();
        ctx.restore();
        return;
    }

    // Draw shields
    for (const shield of shields) {
        ctx.fillStyle = COLOR;
        for (let row = 0; row < shield.pixels.length; row++) {
            for (let col = 0; col < shield.pixels[row].length; col++) {
                if (shield.pixels[row][col]) {
                    ctx.fillRect(
                        shield.x + col * PIXEL_SIZE,
                        shield.y + row * PIXEL_SIZE,
                        PIXEL_SIZE,
                        PIXEL_SIZE
                    );
                }
            }
        }
    }

    // Draw invaders
    for (const inv of invaders) {
        if (!inv.alive) continue;

        if (inv.exploding) {
            // Draw explosion
            drawSprite(EXPLOSION_SPRITE, inv.x, inv.y);
        } else {
            // Draw animated alien
            const sprite = alienAnimFrame === 0 ? inv.sprite_a : inv.sprite_b;
            drawSprite(sprite, inv.x, inv.y);
        }
    }

    // Draw player
    if (player.alive) {
        drawSprite(PLAYER_SPRITE, player.x, player.y);
    }

    // Draw player bullet
    if (playerBullet) {
        ctx.fillStyle = COLOR;
        ctx.fillRect(playerBullet.x, playerBullet.y, playerBullet.width, playerBullet.height);
    }

    // Draw alien bullets
    ctx.fillStyle = COLOR;
    for (const bullet of alienBullets) {
        ctx.fillRect(bullet.x, bullet.y, bullet.width, bullet.height);
    }

    // Draw particles
    for (const p of particles) {
        ctx.fillStyle = `rgba(255, 255, 255, ${p.life})`;
        ctx.fillRect(p.x - p.size / 2, p.y - p.size / 2, p.size, p.size);
    }

    // Draw screen flash
    if (screenFlash > 0) {
        ctx.fillStyle = `rgba(255, 255, 255, ${screenFlash * 0.5})`;
        ctx.fillRect(0, 0, WIDTH, HEIGHT);
    }

    // Draw UI
    drawUI();

    // Restore transform
    ctx.restore();
}

function drawUI() {
    // Score
    drawText(`SCORE: ${score.toString().padStart(5, '0')}`, 100, 30, 20);

    // High score
    drawText(`HI-SCORE: ${highScore.toString().padStart(5, '0')}`, WIDTH / 2, 30, 20);

    // Lives
    drawText(`LIVES: ${lives}`, WIDTH - 80, 30, 20);

    // Draw small player icons for lives
    for (let i = 0; i < lives - 1; i++) {
        const miniX = WIDTH - 150 - i * 40;
        ctx.fillStyle = COLOR;
        for (let row = 0; row < PLAYER_SPRITE.length; row++) {
            for (let col = 0; col < PLAYER_SPRITE[row].length; col++) {
                if (PLAYER_SPRITE[row][col]) {
                    ctx.fillRect(
                        miniX + col * 2,
                        15 + row * 2,
                        2,
                        2
                    );
                }
            }
        }
    }
}

function drawStartScreen() {
    drawText('SPACE INVADERS', WIDTH / 2, HEIGHT / 3, 36);
    drawText('BBC MICRO EDITION', WIDTH / 2, HEIGHT / 3 + 40, 20);

    // Draw sample aliens with point values
    const centerX = WIDTH / 2;
    const startY = HEIGHT / 2 - 30;

    drawSprite(ALIEN1_SPRITE_A, centerX - 60, startY);
    drawText('= 30 PTS', centerX + 30, startY + 20, 16);

    drawSprite(ALIEN2_SPRITE_A, centerX - 60, startY + 50);
    drawText('= 20 PTS', centerX + 30, startY + 70, 16);

    drawSprite(ALIEN3_SPRITE_A, centerX - 60, startY + 100);
    drawText('= 10 PTS', centerX + 30, startY + 120, 16);

    drawText('PRESS SPACE TO START', WIDTH / 2, HEIGHT - 100, 24);
    drawText('ARROWS TO MOVE  -  SPACE TO FIRE', WIDTH / 2, HEIGHT - 60, 16);
}

function drawGameOverScreen() {
    // Draw the frozen game state behind
    for (const shield of shields) {
        ctx.fillStyle = COLOR;
        for (let row = 0; row < shield.pixels.length; row++) {
            for (let col = 0; col < shield.pixels[row].length; col++) {
                if (shield.pixels[row][col]) {
                    ctx.fillRect(
                        shield.x + col * PIXEL_SIZE,
                        shield.y + row * PIXEL_SIZE,
                        PIXEL_SIZE,
                        PIXEL_SIZE
                    );
                }
            }
        }
    }

    for (const inv of invaders) {
        if (!inv.alive) continue;
        const sprite = alienAnimFrame === 0 ? inv.sprite_a : inv.sprite_b;
        drawSprite(sprite, inv.x, inv.y);
    }

    // Dark overlay
    ctx.fillStyle = 'rgba(0, 0, 0, 0.7)';
    ctx.fillRect(0, 0, WIDTH, HEIGHT);

    drawText('GAME OVER', WIDTH / 2, HEIGHT / 2 - 40, 48);
    drawText(`FINAL SCORE: ${score}`, WIDTH / 2, HEIGHT / 2 + 20, 24);
    drawText(`HIGH SCORE: ${highScore}`, WIDTH / 2, HEIGHT / 2 + 60, 20);
    drawText('PRESS SPACE TO PLAY AGAIN', WIDTH / 2, HEIGHT - 80, 20);
}

// ============================================================================
// MAIN LOOP
// ============================================================================

function gameLoop(timestamp) {
    update(timestamp);
    draw();
    requestAnimationFrame(gameLoop);
}

// Start!
console.log('BBC Micro Space Invaders loaded!');
console.log('Press SPACE to start');
requestAnimationFrame(gameLoop);
