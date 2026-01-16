// CRT Space Invaders - Classic game with authentic arcade CRT effects
// Demonstrates post-processing integration with gameplay

// Enable CRT arcade effects
postprocess.addEffect('crt', {
    scanlineIntensity: 0.3,
    curvature: 0.06,
    chromaticAberration: 0.003,
    vignetteIntensity: 0.25,
    flickerIntensity: 0.015,
    noiseIntensity: 0.04
});

postprocess.addEffect('bloom', {
    threshold: 0.65,
    intensity: 0.9,
    blurPasses: 3
});

// Game constants
const GAME_WIDTH = 800;
const GAME_HEIGHT = 600;
const PLAYER_WIDTH = 50;
const PLAYER_HEIGHT = 20;
const INVADER_ROWS = 5;
const INVADER_COLS = 11;
const INVADER_SIZE = 30;
const BULLET_SPEED = 8;
const INVADER_BULLET_SPEED = 4;

// Game state
let player = { x: GAME_WIDTH / 2, y: GAME_HEIGHT - 50 };
let playerBullets = [];
let invaderBullets = [];
let invaders = [];
let invaderDirection = 1;
let invaderSpeed = 1;
let score = 0;
let lives = 3;
let gameState = 'playing'; // 'playing', 'gameover', 'win'
let lastInvaderShot = 0;
let moveCounter = 0;

// Initialize invaders
function initInvaders() {
    invaders = [];
    for (let row = 0; row < INVADER_ROWS; row++) {
        for (let col = 0; col < INVADER_COLS; col++) {
            invaders.push({
                x: 100 + col * (INVADER_SIZE + 15),
                y: 80 + row * (INVADER_SIZE + 10),
                type: row < 1 ? 2 : (row < 3 ? 1 : 0),
                alive: true
            });
        }
    }
}

function resetGame() {
    player.x = GAME_WIDTH / 2;
    playerBullets = [];
    invaderBullets = [];
    invaderDirection = 1;
    invaderSpeed = 1;
    score = 0;
    lives = 3;
    gameState = 'playing';
    initInvaders();
}

// Input handling
const keys = {};
canvas.addEventListener('keydown', function(e) {
    keys[e.key] = true;
    if (e.key === ' ' && gameState === 'playing') {
        if (playerBullets.length < 3) {
            playerBullets.push({ x: player.x, y: player.y - PLAYER_HEIGHT/2 });
        }
    }
    if (e.key === 'Enter' && gameState !== 'playing') {
        resetGame();
    }
    // F1 toggles effects
    if (e.key === 'F1') {
        postprocess.enabled = !postprocess.enabled;
        console.log('Effects: ' + (postprocess.enabled ? 'ON' : 'OFF'));
    }
});
canvas.addEventListener('keyup', function(e) { keys[e.key] = false; });

// Draw invader sprite (pixelated alien)
function drawInvader(x, y, type, frame) {
    ctx.save();
    ctx.translate(x, y);

    const colors = ['#00ff00', '#ffff00', '#ff00ff'];
    ctx.fillStyle = colors[type];

    // Simple pixel art invader
    const size = 3;
    const patterns = [
        // Type 0: Squid
        [[0,1,0,0,0,0,0,1,0],
         [0,0,1,0,0,0,1,0,0],
         [0,1,1,1,1,1,1,1,0],
         [1,1,0,1,1,1,0,1,1],
         [1,1,1,1,1,1,1,1,1],
         [0,1,1,1,1,1,1,1,0],
         [0,1,0,0,0,0,0,1,0],
         [0,0,1,0,0,0,1,0,0]],
        // Type 1: Crab
        [[0,0,1,0,0,0,1,0,0],
         [0,0,0,1,0,1,0,0,0],
         [0,0,1,1,1,1,1,0,0],
         [0,1,1,0,1,0,1,1,0],
         [1,1,1,1,1,1,1,1,1],
         [1,0,1,1,1,1,1,0,1],
         [1,0,1,0,0,0,1,0,1],
         [0,0,0,1,1,1,0,0,0]],
        // Type 2: Octopus
        [[0,0,0,1,1,0,0,0],
         [0,0,1,1,1,1,0,0],
         [0,1,1,1,1,1,1,0],
         [1,1,0,1,1,0,1,1],
         [1,1,1,1,1,1,1,1],
         [0,0,1,0,0,1,0,0],
         [0,1,0,1,1,0,1,0],
         [1,0,1,0,0,1,0,1]]
    ];

    const pattern = patterns[type];
    const offsetX = -pattern[0].length * size / 2;
    const offsetY = -pattern.length * size / 2;

    for (let py = 0; py < pattern.length; py++) {
        for (let px = 0; px < pattern[py].length; px++) {
            if (pattern[py][px]) {
                ctx.fillRect(offsetX + px * size, offsetY + py * size, size, size);
            }
        }
    }

    ctx.restore();
}

// Draw player ship
function drawPlayer(x, y) {
    ctx.fillStyle = '#00ffff';
    // Ship body
    ctx.fillRect(x - PLAYER_WIDTH/2, y - PLAYER_HEIGHT/2, PLAYER_WIDTH, PLAYER_HEIGHT);
    // Cannon
    ctx.fillRect(x - 4, y - PLAYER_HEIGHT/2 - 10, 8, 10);
}

// Update game logic
function update() {
    if (gameState !== 'playing') return;

    // Player movement
    if (keys['ArrowLeft'] || keys['a']) player.x -= 5;
    if (keys['ArrowRight'] || keys['d']) player.x += 5;
    player.x = Math.max(PLAYER_WIDTH/2, Math.min(GAME_WIDTH - PLAYER_WIDTH/2, player.x));

    // Update player bullets
    for (let i = playerBullets.length - 1; i >= 0; i--) {
        playerBullets[i].y -= BULLET_SPEED;
        if (playerBullets[i].y < 0) {
            playerBullets.splice(i, 1);
            continue;
        }

        // Check collision with invaders
        for (const inv of invaders) {
            if (inv.alive &&
                Math.abs(playerBullets[i].x - inv.x) < INVADER_SIZE/2 &&
                Math.abs(playerBullets[i].y - inv.y) < INVADER_SIZE/2) {
                inv.alive = false;
                playerBullets.splice(i, 1);
                score += (inv.type + 1) * 10;
                break;
            }
        }
    }

    // Update invader bullets
    for (let i = invaderBullets.length - 1; i >= 0; i--) {
        invaderBullets[i].y += INVADER_BULLET_SPEED;
        if (invaderBullets[i].y > GAME_HEIGHT) {
            invaderBullets.splice(i, 1);
            continue;
        }

        // Check collision with player
        if (Math.abs(invaderBullets[i].x - player.x) < PLAYER_WIDTH/2 &&
            Math.abs(invaderBullets[i].y - player.y) < PLAYER_HEIGHT/2) {
            invaderBullets.splice(i, 1);
            lives--;
            if (lives <= 0) {
                gameState = 'gameover';
            }
        }
    }

    // Move invaders
    moveCounter++;
    if (moveCounter >= 30 - Math.min(25, Math.floor(score / 100))) {
        moveCounter = 0;

        let hitEdge = false;
        let lowestY = 0;

        for (const inv of invaders) {
            if (!inv.alive) continue;
            inv.x += invaderDirection * invaderSpeed * 10;
            if (inv.x < 30 || inv.x > GAME_WIDTH - 30) hitEdge = true;
            lowestY = Math.max(lowestY, inv.y);
        }

        if (hitEdge) {
            invaderDirection *= -1;
            for (const inv of invaders) {
                if (inv.alive) inv.y += 20;
            }
        }

        // Check if invaders reached bottom
        if (lowestY > GAME_HEIGHT - 100) {
            gameState = 'gameover';
        }
    }

    // Invader shooting
    const now = Date.now();
    if (now - lastInvaderShot > 1000) {
        const aliveInvaders = invaders.filter(i => i.alive);
        if (aliveInvaders.length > 0) {
            const shooter = aliveInvaders[Math.floor(Math.random() * aliveInvaders.length)];
            invaderBullets.push({ x: shooter.x, y: shooter.y + INVADER_SIZE/2 });
            lastInvaderShot = now;
        }
    }

    // Check win condition
    if (invaders.every(i => !i.alive)) {
        gameState = 'win';
    }
}

// Main draw function
function draw(t) {
    const w = canvas.width;
    const h = canvas.height;

    // Starfield background
    ctx.fillStyle = '#000008';
    ctx.fillRect(0, 0, w, h);

    // Stars
    ctx.fillStyle = '#ffffff';
    for (let i = 0; i < 50; i++) {
        const sx = (i * 137 + t * 0.01) % w;
        const sy = (i * 97) % h;
        const brightness = 0.3 + 0.7 * Math.sin(t * 0.003 + i);
        ctx.globalAlpha = brightness;
        ctx.fillRect(sx, sy, 2, 2);
    }
    ctx.globalAlpha = 1;

    update();

    // Draw invaders
    for (const inv of invaders) {
        if (inv.alive) {
            drawInvader(inv.x, inv.y, inv.type, Math.floor(t / 500) % 2);
        }
    }

    // Draw player
    drawPlayer(player.x, player.y);

    // Draw bullets
    ctx.fillStyle = '#ffffff';
    for (const b of playerBullets) {
        ctx.fillRect(b.x - 2, b.y - 8, 4, 16);
    }

    ctx.fillStyle = '#ff0000';
    for (const b of invaderBullets) {
        ctx.fillRect(b.x - 2, b.y - 4, 4, 8);
    }

    // Note: HUD is now rendered via setOverlayRender() to bypass CRT effects

    requestAnimationFrame(draw);
}

// HUD rendering - uses overlay canvas which renders AFTER post-processing
// This keeps score/lives/game-over text crisp and unaffected by CRT distortion
setOverlayRender(function() {
    const w = overlay.width;
    const h = overlay.height;

    // Score and lives (crisp, not affected by CRT)
    overlayCtx.font = '20px monospace';
    overlayCtx.fillStyle = '#ffffff';
    overlayCtx.textAlign = 'left';
    overlayCtx.fillText(`SCORE: ${score}`, 20, 30);
    overlayCtx.textAlign = 'right';
    overlayCtx.fillText(`LIVES: ${'♥'.repeat(lives)}`, w - 20, 30);

    // Game over / win screen
    if (gameState !== 'playing') {
        overlayCtx.fillStyle = 'rgba(0, 0, 0, 0.7)';
        overlayCtx.fillRect(0, 0, w, h);

        overlayCtx.textAlign = 'center';
        overlayCtx.font = '48px monospace';
        overlayCtx.fillStyle = gameState === 'win' ? '#00ff00' : '#ff0000';
        overlayCtx.fillText(gameState === 'win' ? 'YOU WIN!' : 'GAME OVER', w/2, h/2 - 20);

        overlayCtx.font = '24px monospace';
        overlayCtx.fillStyle = '#ffffff';
        overlayCtx.fillText(`Final Score: ${score}`, w/2, h/2 + 30);
        overlayCtx.fillText('Press ENTER to play again', w/2, h/2 + 70);
    }

    // Effect status
    overlayCtx.textAlign = 'left';
    overlayCtx.font = '12px monospace';
    overlayCtx.fillStyle = '#888';
    overlayCtx.fillText('F1: Toggle CRT Effects (' + (postprocess.enabled ? 'ON' : 'OFF') + ')', 20, h - 15);
});

// Start
initInvaders();
requestAnimationFrame(draw);

console.log('CRT Space Invaders loaded!');
console.log('Controls: Arrow keys to move, Space to shoot, F1 to toggle CRT effects');
